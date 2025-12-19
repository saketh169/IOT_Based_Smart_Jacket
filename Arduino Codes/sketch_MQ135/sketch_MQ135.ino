#define MQ135_PIN 34
float R0 = 22.46;  // Calibrated in clean air (100 ppm CO2)

void setup() {
  Serial.begin(115200);
  Serial.println("=====================================");
  Serial.println("MQ-135: AIR QUALITY MONITOR");
  Serial.println("R0 = 22.46 kΩ | 24h Preheat Complete");
  Serial.println("=====================================");
}

void loop() {
  int adc = analogRead(MQ135_PIN);
  float voltage = adc * 3.3f / 4095.0f;
  if (voltage < 0.1f) voltage = 0.1f;

  float Rs = (3.3f / voltage - 1.0f) * 10.0f;
  float ratio = Rs / R0;

  // === ALL GASES (ppm) ===
  float CO2   = constrain(605.33f * pow(ratio, -0.40f), 100, 5000);
  float NH3   = constrain(102.2f  * pow(ratio, -0.52f),  10,  300);
  float NOx   = constrain(212.4f  * pow(ratio, -0.42f), 0.1,   10);
  float Benz  = constrain(44.95f  * pow(ratio, -0.64f), 0.1,   10);
  float EtOH  = constrain(77.2f   * pow(ratio, -0.63f),  10,  300);

  // === AQI (0–500) based on CO2 ===
  float AQI = map(CO2, 400, 2000, 0, 500);
  AQI = constrain(AQI, 0, 500);

  // === AIR QUALITY STATUS ===
  String status;
  if (AQI <= 50)  status = "EXCELLENT";
  else if (AQI <= 100) status = "GOOD";
  else if (AQI <= 150) status = "MODERATE";
  else if (AQI <= 200) status = "POOR";
  else if (AQI <= 300) status = "UNHEALTHY";
  else status = "HAZARDOUS";

  // === PRINT RESULT ===
  Serial.println("─────────────────────────────────────");
  Serial.printf("CO₂: %4.0f ppm | AQI: %3.0f → %s\n", CO2, AQI, status.c_str());
  Serial.printf("NH₃: %3.0f ppm | NOx: %4.2f ppm | C₆H₆: %4.2f ppm | EtOH: %3.0f ppm\n",
                NH3, NOx, Benz, EtOH);
  Serial.println("─────────────────────────────────────");

  delay(2000);
}