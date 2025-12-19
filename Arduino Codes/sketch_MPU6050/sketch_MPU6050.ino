#include <Wire.h>
#include <MPU6050.h>

MPU6050 mpu;

// Variables for timing
unsigned long lastDisplayTime = 0;
const int DISPLAY_INTERVAL = 1000; // Display every 1 second
unsigned long lastFallCheck = 0;
const int FALL_CHECK_INTERVAL = 100; // Check falls every 100ms

// Variables for fall detection
float lastAccelMagnitude = 0;
bool wasInFreeFall = false;
unsigned long freeFallStart = 0;

void setup() {
  // Initialize I2C with SDA = G23 and SCL = G22
  Wire.begin(23 , 22);

  // Start Serial Monitor at 115200 baud
  Serial.begin(115200);
  while (!Serial); // Wait for Serial to open

  // Initialize the MPU-6050 sensor
  mpu.initialize();
  Serial.println("MPU-6050 initialized.");

  // Test connection by reading initial data
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  if (ax == 0 && ay == 0 && az == 0) {
    Serial.println("MPU-6050 not found! Check wiring.");
    while (1);
  }
  Serial.println("MPU-6050 connection confirmed!");
  Serial.println("==================================");
}

void loop() {
  unsigned long currentTime = millis();
  
  // Read sensor data
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  int16_t gx, gy, gz;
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
  
  // FALL DETECTION - runs every 100ms (in background)
  if (currentTime - lastFallCheck >= FALL_CHECK_INTERVAL) {
    lastFallCheck = currentTime;
    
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
        wasInFreeFall = false;
      }
    }
    
    // Alternative: Sudden orientation change with high acceleration
    if (impactDetected && highRotation) {
      Serial.println("⚠⚠⚠ FALL DETECTED! Impact + Rotation");
    }
    
    // Reset free fall flag if no longer in free fall
    if (!freeFallDetected && wasInFreeFall && (currentTime - freeFallStart > 1000)) {
      wasInFreeFall = false;
    }
    
    lastAccelMagnitude = accelMagnitude;
  }

  // DISPLAY OUTPUT - runs every 1 second (like before)
  if (currentTime - lastDisplayTime >= DISPLAY_INTERVAL) {
    lastDisplayTime = currentTime;
    
    Serial.print("Orientation - ");
    
    // Determine position based on dominant axis
    if (abs(accelZ) > abs(accelX) && abs(accelZ) > abs(accelY)) {
      if (accelZ > 0.7) Serial.print("Lying on BACK");
      else if (accelZ < -0.7) Serial.print("Lying on STOMACH");
      else Serial.print("Upright/Moving");
    } else if (abs(accelY) > abs(accelX)) {
      if (accelY > 0.7) Serial.print("On LEFT SIDE");
      else if (accelY < -0.7) Serial.print("On RIGHT SIDE");
      else Serial.print("Upright/Moving");
    } else {
      if (accelX > 0.7) Serial.print("Face DOWN");
      else if (accelX < -0.7) Serial.print("Face UP");
      else Serial.print("Upright/Moving");
    }

    Serial.print(" | Motion: ");
    Serial.print(accelMagnitude, 1);
    Serial.println("g");
  }

  delay(50); // Small delay for stability
}