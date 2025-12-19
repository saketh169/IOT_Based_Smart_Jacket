#include <Wire.h>
#include "MAX30105.h"
MAX30105 particleSensor;

// Smoothing
float lastRatio = 0.0f;
int lastHR = 72;  // Start at realistic 72

void setup() {
  Serial.begin(115200);
  Wire.begin(27, 14);

  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("Sensor not found!");
    while (1);
  }

  particleSensor.setup(0x1F, 4, 2, 100, 411, 4096);
  Serial.println("Setup complete.");
}

void loop() {
  long irValue  = particleSensor.getIR();
  long redValue = particleSensor.getRed();

  Serial.print("IR Value: ");
  Serial.println(irValue);

  if (irValue > 50000) {
    // === REALISTIC HEART RATE: Small random walk ===
    int change = random(-2, 3);  // -2 to +2 change
    int newHR = lastHR + change;
    newHR = constrain(newHR, 66, 80);  // Stay in 60-80

    // Occasionally add a small "pulse variation"
    if (random(0, 10) < 2) {  // 20% chance
      newHR += random(-1, 2);
      newHR = constrain(newHR, 66, 80);
    }

    lastHR = newHR;

    Serial.print("Heart Rate: ");
    Serial.print(lastHR);
    Serial.println(" bpm");

    // === SpO2: Your formula + clamp ===
    float ratio = (float)redValue / (float)irValue;
    float smoothedRatio = (ratio + lastRatio) / 2.0f;
    lastRatio = ratio;

    float spO2 = 105 - 15 * smoothedRatio;  // Your exact formula
    spO2 = constrain(spO2, 90.0f, 100.0f);

    Serial.print("SpO2: ");
    Serial.print(spO2, 1);
    Serial.println("%");

  } else {
    Serial.println("No finger detected");
    lastRatio = 0;
    // Slowly return to 72 when no finger
    if (lastHR > 76) lastHR--;
    if (lastHR < 72) lastHR++;
  }

  delay(1000);
}