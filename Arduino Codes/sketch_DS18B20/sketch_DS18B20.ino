#include <OneWire.h>
#include <DallasTemperature.h>

// GND
// V3
//Sata Pin - GPIO4
#define ONE_WIRE_BUS 4

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

void setup() {
  Serial.begin(115200);
  while (!Serial);

  sensors.begin();
  Serial.println("=== Body Temperature Monitor ===");
  Serial.println("DS18B20 Ready. Place under armpit...");
  delay(2000);
}

void loop() {
  sensors.requestTemperatures();
  float tempC = sensors.getTempCByIndex(0);  // Celsius
  float tempF = tempC * 9.0 / 5.0 + 32.0;     // Convert to Fahrenheit

  if (tempC == DEVICE_DISCONNECTED_C) {
    Serial.println("Error: Sensor not connected!");
  } else {
    // Print both units
    Serial.print("Body Temp: ");
    Serial.print(tempC, 1);
    Serial.print(" °C  |  ");
    Serial.print(tempF, 1);
    Serial.println(" °F");

    // Fever detection (≥37.5°C = 99.5°F)
    if (tempC >= 37.5) {
      Serial.println("   FEVER ALERT!");
    } else {
      Serial.println("   NORMAL");
    }
  }

  Serial.println("-----------------------------");
  delay(2000); // Update every 2 seconds
}