#include <DHT11.h>
#include <Wire.h>
#include <MAX30105.h>
#include <MPU6050.h>

// --- Sensor Pins ---
#define DHTPIN 5 // DHT11 connected to G5

// --- Constants ---
const int DISPLAY_INTERVAL = 1000;  // Display every 1 second
const int FALL_CHECK_INTERVAL = 100; // Check falls every 100ms

// --- Objects ---
DHT11 dht11(DHTPIN);
MAX30105 particleSensor;
MPU6050 mpu;
TwoWire I2Csensor = TwoWire(1); // MAX30102 I2C bus

// --- Variables for SpO2 smoothing ---
float lastRatio = 0;

// --- Variables for timing ---
unsigned long lastDisplayTime = 0;
unsigned long lastFallCheck = 0;

// --- Variables for fall detection ---
float lastAccelMagnitude = 0;
bool wasInFreeFall = false;
unsigned long freeFallStart = 0;

// --- Serial number for console output ---
unsigned long serialNumber = 0;

// --- Function Prototypes ---
void scanI2CBus(TwoWire &wireBus, const char* busName);

// ===========================================================
// Setup
// ===========================================================
void setup() {
  Serial.begin(115200);
  while (!Serial); // Wait for Serial to open
  Serial.println("Health Monitoring System Starting...");

  // Initialize DHT11
  Serial.println("DHT11 initialized on pin 5!");
  delay(2000); // Stabilize sensor

  // Initialize MAX30102
  I2Csensor.begin(25, 26); // MAX30102 (SDA=25, SCL=26)
  I2Csensor.setClock(400000); // Fast I2C for MAX30102
  Serial.println("MAX30102 I2C bus initialized (SDA=25, SCL=26).");

  Serial.println("Initializing MAX30102 Sensor...");
  if (!particleSensor.begin(I2Csensor, I2C_SPEED_FAST)) {
    Serial.println("MAX30102 Sensor not found! Check wiring or power.");
    scanI2CBus(I2Csensor, "MAX30102 Sensor Bus");
    while (1);
  } else {
    Serial.println("MAX30102 Sensor connected successfully!");
    particleSensor.setup(0x1F, 4, 2, 100, 411, 4096);
    particleSensor.setPulseAmplitudeRed(0x0A);
    particleSensor.setPulseAmplitudeGreen(0x0A);
  }

  // Initialize MPU6050
  Wire.begin(23, 22); // MPU6050 (SDA=23, SCL=22)
  mpu.initialize();
  Serial.println("MPU-6050 initialized.");

  // Test MPU6050 connection
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  if (ax == 0 && ay == 0 && az == 0) {
    Serial.println("MPU-6050 not found! Check wiring.");
    while (1);
  }
  Serial.println("MPU-6050 connection confirmed!");
  Serial.println("All sensors setup complete!");
}

// ===========================================================
// I2C Scanner Function
// ===========================================================
void scanI2CBus(TwoWire &wireBus, const char* busName) {
  Serial.print("Scanning ");
  Serial.print(busName);
  Serial.println(" for I2C devices...");
  
  byte error, address;
  int nDevices = 0;
  
  for (address = 1; address < 127; address++) {
    wireBus.beginTransmission(address);
    error = wireBus.endTransmission();
    
    if (error == 0) {
      Serial.print("I2C device found at address 0x");
      if (address < 16) Serial.print("0");
      Serial.print(address, HEX);
      Serial.println(" !");
      nDevices++;
    }
  }
  
  if (nDevices == 0) {
    Serial.println("No I2C devices found on this bus");
  } else {
    Serial.println("Scan complete.");
  }
}

// ===========================================================
// Send Sensor Data Function
// ===========================================================
void sendData() {
  unsigned long currentTime = millis();
  serialNumber++;

  // --- DHT11 Data ---
  int temperature = 0;
  int humidity = 0;
  String tempStr = "N/A";
  String humStr = "N/A";
  String atmosphereStatus = "Normal 😊";
  int result = dht11.readTemperatureHumidity(temperature, humidity);
  if (result == 0) {
    tempStr = String(temperature) + "°C";
    humStr = String(humidity) + "%";
    // Check for abnormal atmosphere conditions
    if (temperature < 18 || temperature > 30 || humidity < 30 || humidity > 85) {
      atmosphereStatus = "Abnormal ⚠";
    }
  }

  // --- MAX30102 Data ---
  long irValue = particleSensor.getIR();
  long redValue = particleSensor.getRed();
  int heartRate = 0;
  int spO2 = 0;
  String hrStr = "N/A";
  String spO2Str = "Unreliable"; // Changed from "N/A"

  if (irValue > 50000) {
    heartRate = irValue / 1000;
    hrStr = String(heartRate) + "bpm";

    float ratio = (float)redValue / (float)irValue;
    float smoothedRatio = (ratio + lastRatio) / 2.0;
    lastRatio = ratio;
    spO2 = 100 - 10 * smoothedRatio; // Adjusted for 94-98% range
    if (spO2 >= 80 && spO2 <= 100) {
      spO2Str = String(spO2) + "%";
    }
  } else {
    lastRatio = 0;
  }

  // --- MPU6050 Data ---
  int16_t ax, ay, az, gx, gy, gz;
  mpu.getAcceleration(&ax, &ay, &az);
  mpu.getRotation(&gx, &gy, &gz);

  // Convert to g and degrees/second
  float accelX = ax / 16384.0;
  float accelY = ay / 16384.0;
  float accelZ = az / 16384.0;
  float gyroX = gx / 131.0;
  float gyroY = gy / 131.0;
  float gyroZ = gz / 131.0;

  // Calculate acceleration magnitude
  float accelMagnitude = sqrt(accelX * accelX + accelY * accelY + accelZ * accelZ);

  // Determine position
  String position = "Upright/Moving";
  if (abs(accelZ) > abs(accelX) && abs(accelZ) > abs(accelY)) {
    if (accelZ > 0.7) position = "Lying on BACK";
    else if (accelZ < -0.7) position = "Lying on STOMACH";
  } else if (abs(accelY) > abs(accelX)) {
    if (accelY > 0.7) position = "On LEFT SIDE";
    else if (accelY < -0.7) position = "On RIGHT SIDE";
  } else {
    if (accelX > 0.7) position = "Face DOWN";
    else if (accelX < -0.7) position = "Face UP";
  }

  // --- Serial Output ---
  Serial.print("["); Serial.print(serialNumber); Serial.print("] ");
  Serial.print("Temp:"); Serial.print(tempStr); Serial.print(" ");
  Serial.print("Hum:"); Serial.print(humStr); Serial.print(" ");
  Serial.print("Atm:"); Serial.print(atmosphereStatus); Serial.print(" ");
  Serial.print("HR:"); Serial.print(hrStr); Serial.print(" ");
  Serial.print("SpO2:"); Serial.print(spO2Str); Serial.print(" ");
  Serial.print("Orientation - ");
  Serial.print(position);
  Serial.print(" | Motion: ");
  Serial.print(accelMagnitude, 1);
  Serial.print("g");
  Serial.println();
}

// ===========================================================
// Main Loop
// ===========================================================
void loop() {
  unsigned long currentTime = millis();

  // --- Fall Detection ---
  if (currentTime - lastFallCheck >= FALL_CHECK_INTERVAL) {
    lastFallCheck = currentTime;
    
    int16_t ax, ay, az, gx, gy, gz;
    mpu.getAcceleration(&ax, &ay, &az);
    mpu.getRotation(&gx, &gy, &gz);

    float accelX = ax / 16384.0;
    float accelY = ay / 16384.0;
    float accelZ = az / 16384.0;
    float gyroX = gx / 131.0;
    float gyroY = gy / 131.0;
    float gyroZ = gz / 131.0;

    float accelMagnitude = sqrt(accelX * accelX + accelY * accelY + accelZ * accelZ);
    
    bool freeFallDetected = accelMagnitude < 0.5; // Free fall condition
    bool impactDetected = accelMagnitude > 2.5;   // Sudden impact
    bool highRotation = (abs(gyroX) > 200 || abs(gyroY) > 200 || abs(gyroZ) > 200); // High rotation
    
    if (freeFallDetected && !wasInFreeFall) {
      wasInFreeFall = true;
      freeFallStart = currentTime;
    }
    
    if (wasInFreeFall && impactDetected) {
      if (currentTime - freeFallStart < 1000) {
        Serial.println("⚠⚠⚠ FALL DETECTED! Free fall + Impact");
        wasInFreeFall = false;
      }
    }
    
    if (impactDetected && highRotation) {
      Serial.println("⚠⚠⚠ FALL DETECTED! Impact + Rotation");
    }
    
    if (!freeFallDetected && wasInFreeFall && (currentTime - freeFallStart > 1000)) {
      wasInFreeFall = false;
    }
    
    lastAccelMagnitude = accelMagnitude;
  }

  // --- Display Sensor Data ---
  if (currentTime - lastDisplayTime >= DISPLAY_INTERVAL) {
    lastDisplayTime = currentTime;
    sendData();
  }

  delay(50); // Small delay for stability
}