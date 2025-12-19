#define BLYNK_TEMPLATE_ID "TMPL3_M5Cg_Qv"
#define BLYNK_TEMPLATE_NAME "IOT Based Monitoring"
#define BLYNK_AUTH_TOKEN "lEXVFnrxhRarRYdStL6FvXBixh6np5Ot"

#include <DHT11.h>
#include <Wire.h>
#include <MAX30105.h>
#include <MPU6050.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <BlynkSimpleEsp32_SSL.h>
#include <time.h>
#include <math.h>

// --- WiFi Credentials ---
char ssid[] = "IQOO Z9S 5G";
char pass[] = "17062006";

// --- Sensor Pins ---
#define DHTPIN 5 // DHT11 connected to G5

// --- Constants ---
const int DISPLAY_INTERVAL = 1000;  // Display every 1 second
const int FALL_CHECK_INTERVAL = 100; // Check falls every 100ms
const int RECONNECT_INTERVAL = 5000; // Reconnect every 5 seconds
const int NOTIFY_COOLDOWN = 10000;  // 10 seconds cooldown for notifications
const int FALL_RESET_INTERVAL = 5000; // Reset fall status after 5s no activity
const int BLYNK_UPDATE_INTERVAL = 3000; // Blynk update every 3 seconds

// --- Virtual Pins ---
#define VPIN_HEART_RATE V1
#define VPIN_SPO2       V2
#define VPIN_TEMP       V3
#define VPIN_HUM        V4
#define VPIN_MOVEMENT_INTENSITY V11
#define VPIN_POSITION   V14
#define VPIN_FALL_STATUS V15
#define VPIN_ATMOSPHERE_STATUS V16
#define VPIN_HEARTBEAT_STATUS V17

// --- Objects ---
DHT11 dht11(DHTPIN);
MAX30105 particleSensor;
MPU6050 mpu;
TwoWire I2Csensor = TwoWire(1); // MAX30105 I2C bus
BlynkTimer timer; // Blynk timer for scheduled updates

// --- Variables for SpO2 smoothing ---
float lastRatio = 0;

// --- Variables for timing ---
unsigned long lastDisplayTime = 0;
unsigned long lastFallCheck = 0;
unsigned long lastNotifyTime = 0;
unsigned long lastReconnectTime = 0;
unsigned long lastBlynkUpdate = 0;

// --- Variables for fall detection ---
float lastAccelMagnitude = 0;
bool wasInFreeFall = false;
unsigned long freeFallStart = 0;
bool fallDetected = false; // Added for Blynk

// --- Serial number for console output ---
unsigned long serialNumber = 0;

// --- Function Prototypes ---
void scanI2CBus(TwoWire &wireBus, const char* busName);
void sendData();
void sendDataToBlynk();
void checkWiFiAndBlynk();
void configureNTP();

// ===========================================================
// Setup
// ===========================================================
void setup() {
  Serial.begin(115200);
  while (!Serial); // Wait for Serial to open
  Serial.println("Health Monitoring System Starting... 🛠");

  // Initialize WiFi and Blynk
  WiFi.begin(ssid, pass);
  Serial.print("Connecting to WiFi...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("WiFi connected! 📶");

  // Configure NTP for time synchronization
  configureNTP();

  // Initialize Blynk
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  Serial.println("Blynk initialized! 🌐");

  // Setup Blynk timer
  timer.setInterval(BLYNK_UPDATE_INTERVAL, sendDataToBlynk);
  Serial.println("Blynk timer set for 3-second updates! ⏲");

  // Initialize DHT11
  Serial.println("DHT11 initialized on pin 5! 🌡");
  delay(2000); // Stabilize sensor

  // Initialize MAX30105
  I2Csensor.begin(25, 26); // MAX30105 (SDA=25, SCL=26)
  I2Csensor.setClock(400000); // Fast I2C for MAX30105
  Serial.println("MAX30105 I2C bus initialized (SDA=25, SCL=26).");

  Serial.println("Initializing MAX30105 Sensor...");
  if (!particleSensor.begin(I2Csensor, I2C_SPEED_FAST)) {
    Serial.println("MAX30105 Sensor not found! Check wiring or power. ⚠");
    scanI2CBus(I2Csensor, "MAX30105 Sensor Bus");
    while (1);
  } else {
    Serial.println("MAX30105 Sensor connected successfully! ✅");
    particleSensor.setup(0x1F, 4, 2, 100, 411, 4096);
    particleSensor.setPulseAmplitudeRed(0x0A);
    particleSensor.setPulseAmplitudeGreen(0x0A);
  }

  // Initialize MPU6050
  Wire.begin(23, 22); // MPU6050 (SDA=23, SCL=22)
  mpu.initialize();
  Serial.println("MPU-6050 initialized. 🌀");

  // Test MPU6050 connection
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  if (ax == 0 && ay == 0 && az == 0) {
    Serial.println("MPU-6050 not found! Check wiring. ⚠");
    while (1);
  }
  Serial.println("MPU-6050 connection confirmed! ✅");
  Serial.println("All sensors setup complete! 🎉");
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
    Serial.println("No I2C devices found on this bus ⚠");
  } else {
    Serial.println("Scan complete. ✅");
  }
}

// ===========================================================
// Configure NTP for Time Synchronization
// ===========================================================
void configureNTP() {
  configTime(5 * 3600 + 30 * 60, 0, "pool.ntp.org"); // IST (UTC+5:30)
  Serial.println("Waiting for NTP time sync...");
  time_t now = time(nullptr);
  while (now < 8 * 3600) { // Wait until valid time is received
    delay(500);
    Serial.print(".");
    now = time(nullptr);
  }
  Serial.println("\nTime synchronized! ⏰");
}

// ===========================================================
// Send Sensor Data to Serial
// ===========================================================
void sendData() {
  unsigned long currentTime = millis();
  serialNumber++;

  // --- Get timestamp ---
  time_t now = time(nullptr);
  char timeStr[20];
  strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", localtime(&now));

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

  // --- MAX30105 Data ---
  long irValue = particleSensor.getIR();
  long redValue = particleSensor.getRed();
  int heartRate = 0;
  int spO2 = 0;
  String hrStr = "N/A";
  String spO2Str = "Unreliable";
  String heartbeatStatus = "Normal 😊";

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
    // Check for abnormal heart rate or SpO2
    if (heartRate < 60 || heartRate > 100 || spO2 < 90) {
      heartbeatStatus = "Abnormal ⚠";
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
  Serial.print(timeStr); Serial.print(" ");
  Serial.print("Temp:"); Serial.print(tempStr); Serial.print(" ");
  Serial.print("Hum:"); Serial.print(humStr); Serial.print(" ");
  Serial.print("HR:"); Serial.print(hrStr); Serial.print(" ");
  Serial.print("SpO2:"); Serial.print(spO2Str); Serial.print(" ");
  Serial.print("Orientation - ");
  Serial.print(position);
  Serial.print(" | Motion: ");
  Serial.print(accelMagnitude, 1);
  Serial.print("g ");
  Serial.print("Fall:"); Serial.print(fallDetected ? "Detected ⚠" : "None 😊"); Serial.print(" ");
  Serial.print("Atm:"); Serial.print(atmosphereStatus); Serial.print(" ");
  Serial.print("Heart:"); Serial.println(heartbeatStatus);
}

// ===========================================================
// Send Sensor Data to Blynk
// ===========================================================
void sendDataToBlynk() {
  // --- DHT11 Data ---
  int temperature = 0;
  int humidity = 0;
  String atmosphereStatus = "Normal 😊";
  int result = dht11.readTemperatureHumidity(temperature, humidity);
  if (result == 0) {
    Blynk.virtualWrite(VPIN_TEMP, temperature);
    Blynk.virtualWrite(VPIN_HUM, humidity);
    // Check for abnormal atmosphere conditions
    if (temperature < 18 || temperature > 30 || humidity < 30 || humidity > 85) {
      atmosphereStatus = "Abnormal ⚠";
    }
  }
  Blynk.virtualWrite(VPIN_ATMOSPHERE_STATUS, atmosphereStatus);

  // --- MAX30105 Data ---
  long irValue = particleSensor.getIR();
  long redValue = particleSensor.getRed();
  int heartRate = 0;
  int spO2 = 0;
  String heartbeatStatus = "Normal 😊";

  if (irValue > 50000) {
    heartRate = irValue / 1000;
    Blynk.virtualWrite(VPIN_HEART_RATE, heartRate);
    float ratio = (float)redValue / (float)irValue;
    float smoothedRatio = (ratio + lastRatio) / 2.0;
    lastRatio = ratio;
    spO2 = 100 - 10 * smoothedRatio; // Adjusted for 94-98% range
    if (spO2 >= 80 && spO2 <= 100) {
      Blynk.virtualWrite(VPIN_SPO2, spO2);
    } else {
      Blynk.virtualWrite(VPIN_SPO2, 0);
    }
    // Check for abnormal heart rate or SpO2
    if (heartRate < 60 || heartRate > 100 || spO2 < 90) {
      heartbeatStatus = "Abnormal ⚠";
    }
  }
  Blynk.virtualWrite(VPIN_HEARTBEAT_STATUS, heartbeatStatus);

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

  // Calculate movement intensity
  float movementIntensity = sqrt(gyroX * gyroX + gyroY * gyroY + gyroZ * gyroZ);
  Blynk.virtualWrite(VPIN_MOVEMENT_INTENSITY, movementIntensity);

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
  Blynk.virtualWrite(VPIN_POSITION, position);

  // Update fall status
  Blynk.virtualWrite(VPIN_FALL_STATUS, fallDetected ? "Fall Detected ⚠" : "No Fall 😊");
}

// ===========================================================
// Check WiFi and Blynk Connection
// ===========================================================
void checkWiFiAndBlynk() {
  unsigned long currentTime = millis();
  if (currentTime - lastReconnectTime >= RECONNECT_INTERVAL) {
    lastReconnectTime = currentTime;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi disconnected, reconnecting... 📡");
      WiFi.begin(ssid, pass);
      int attempts = 0;
      while (WiFi.status() != WL_CONNECTED && attempts < 10) {
        delay(500);
        Serial.print(".");
        attempts++;
      }
      if (WiFi.status() == WL_CONNECTED) {
        Serial.println("WiFi reconnected! 📶");
      } else {
        Serial.println("WiFi reconnection failed! ⚠");
      }
    }
    if (WiFi.status() == WL_CONNECTED && !Blynk.connected()) {
      Serial.println("Blynk disconnected, reconnecting... 🌐");
      Blynk.connect();
      if (Blynk.connected()) {
        Serial.println("Blynk reconnected! ✅");
      } else {
        Serial.println("Blynk reconnection failed! ⚠");
      }
    }
  }
}

// ===========================================================
// Main Loop
// ===========================================================
void loop() {
  unsigned long currentTime = millis();

  // Run Blynk and timer
  if (Blynk.connected()) {
    Blynk.run();
    timer.run();
  }

  // Check WiFi and Blynk connection
  checkWiFiAndBlynk();

  // --- Fall Detection ---
  if (currentTime - lastFallCheck >= FALL_CHECK_INTERVAL) {
    lastFallCheck = currentTime;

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

    // Improved fall detection logic
    bool freeFallDetected = accelMagnitude < 0.5; // Free fall condition
    bool impactDetected = accelMagnitude > 2.5;   // Sudden impact
    bool highRotation = (abs(gyroX) > 200 || abs(gyroY) > 200 || abs(gyroZ) > 200); // High rotation

    // Check for free fall followed by impact (classic fall pattern)
    if (freeFallDetected && !wasInFreeFall) {
      wasInFreeFall = true;
      freeFallStart = currentTime;
    }

    if (wasInFreeFall && impactDetected) {
      // Free fall followed by impact within 1 second
      if (currentTime - freeFallStart < 1000) {
        Serial.println("⚠⚠⚠ FALL DETECTED! Free fall + Impact");
        fallDetected = true; // Set for Blynk
        Blynk.logEvent("fall_alert", "Fall detected! Free fall followed by impact.");
      }
    }

    if (impactDetected && highRotation) {
      Serial.println("⚠⚠⚠ FALL DETECTED! Impact + Rotation");
      fallDetected = true; // Set for Blynk
      Blynk.logEvent("fall_alert", "Fall detected! High impact with rotation.");
    }

    // Reset free fall flag if no longer in free fall
    if (!freeFallDetected && wasInFreeFall && (currentTime - freeFallStart > 1000)) {
      wasInFreeFall = false;
    }

    // Reset fall status for Blynk after FALL_RESET_INTERVAL
    if (fallDetected && (currentTime - lastNotifyTime >= FALL_RESET_INTERVAL)) {
      fallDetected = false;
      lastNotifyTime = currentTime;
    }

    lastAccelMagnitude = accelMagnitude;
  }

  // --- Display Sensor Data to Serial ---
  if (currentTime - lastDisplayTime >= DISPLAY_INTERVAL) {
    lastDisplayTime = currentTime;
    sendData();
  }

  delay(50); // Small delay for stability
}