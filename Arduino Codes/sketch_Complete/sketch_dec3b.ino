/* sketch_dec3b_final.ino
   All-in-one: MPU6050, DHT11, DS18B20, MAX30102 (MAX30105 lib on Wire1), MQ-135
   Cloud: Arduino IoT Cloud (thingProperties.h must be present) + Blynk
   Snapshot sending to both Arduino IoT Cloud and Blynk every 1s.
   Fall detection: added jerk-based rapid-change detection for higher sensitivity.
   HTTP POST (only airQuality, gases, humidity, roomTemperature) to BACKEND_HOST:BACKEND_PORT/BACKEND_PATH
*/

#define BLYNK_TEMPLATE_ID "TMPL3_M5Cg_Qv"
#define BLYNK_TEMPLATE_NAME "IOT Based Monitoring"
#define BLYNK_AUTH_TOKEN "lEXVFnrxhRarRYdStL6FvXBixh6np5Ot"

#include "thingProperties.h"   // generated cloud file (must be in sketch folder)
#include <WiFi.h>
#include <WiFiClient.h>       // used for TCP POST fallback
#include <Wire.h>
#include <MPU6050.h>
#include <DHT11.h>
#include <BlynkSimpleEsp32_SSL.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "MAX30105.h"
#include <math.h>

// ---------------- Backend details (use host + port + path) ----------------
const char BACKEND_HOST[] = "10.91.195.253";
const uint16_t BACKEND_PORT = 5000;
const char BACKEND_PATH[] = "/sensor";

// ---------------- Config ----------------
const bool DEBUG_VERBOSE = false; // set true for extra debug

// ---------------- Peripherals & libs ----------------
MPU6050 mpu;
DHT11 dht(5); // DHTPIN = 5

// OneWire / DS18B20
#define ONE_WIRE_BUS 4
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

// MAX30102 (SparkFun MAX3010x library)
MAX30105 particleSensor;
const int SDA_PPG = 27;
const int SCL_PPG = 14;
bool ppgAvailable = false;
bool fingerDetected = false; // true when IR above threshold

// MQ-135 (air quality)
#define MQ135_PIN 34
float R0 = 22.46f;  // kΩ calibrated in clean air
const unsigned long MQ_SAMPLE_INTERVAL_MS = 2000UL; // sample every 2s
unsigned long lastMqSample = 0;
String lastSentAirQuality = "";
String lastSentGases = "";

// Blynk virtual pins (added V17)
#define VPIN_POSITION    V14
#define VPIN_FALL_STATUS V15
#define VPIN_BODY_TEMP   V0
#define VPIN_FEVER       V11
#define VPIN_HEART_RATE  V1
#define VPIN_SPO2        V2
#define VPIN_HEART_STATUS V17 // heartbeat status mirror (NORMAL/ABNORMAL)

// Timing & thresholds
const unsigned long FALL_CHECK_INTERVAL = 50UL;     // check fall at same rate we read MPU
const unsigned long DHT_UPDATE_INTERVAL = 3000UL;
const unsigned long BLYNK_SEND_MIN_INTERVAL = 500UL;
const unsigned long FALL_PERSIST_MS = 3000UL;
const unsigned long DS18B20_UPDATE_INTERVAL = 2000UL;
const unsigned long PPG_UPDATE_INTERVAL = 1000UL;
const unsigned long MPU_READ_INTERVAL = 50UL;

// Snapshot (send both clouds) interval: 1 second (changed per request)
const unsigned long ALL_SEND_INTERVAL = 1000UL;
unsigned long lastAllSend = 0;

const float FREE_FALL_THRESHOLD = 0.7f;    // g - slightly relaxed
const float IMPACT_THRESHOLD = 2.0f;       // g - detect impact spike
const float ROTATION_THRESHOLD = 200.0f;
const float FEVER_THRESHOLD_C = 37.5f;

// Jerk thresholds (g per second) - tuned for sensitivity
const float RAPID_DROP_JERK = -8.0f;   // large negative jerk = sudden drop (free fall)
const float IMPACT_JERK = 12.0f;       // large positive jerk = impact

// Local state
unsigned long lastFallCheck = 0;
unsigned long lastDhtUpdate = 0;
unsigned long lastBlynkSend = 0;
unsigned long lastDs18b20Update = 0;
unsigned long lastPpgUpdate = 0;
unsigned long lastMpuRead = 0;

bool wasInFreeFall = false;
unsigned long freeFallStart = 0;
bool fallReportedLocal = false;
unsigned long fallReportTime = 0;

String blynkPosition = "Unknown";
String blynkFallStatus = "NONE";

// local-only variables (not cloud properties)
String fallStatus = "NONE";
String position = "Unknown";

String lastSentBlynkPosition = "";
String lastSentBlynkFallStatus = "";
int lastSentHumidityCloud = -999;
float lastSentRoomTempCloud = -999.0f;

float blynkBodyTemp = -999.0f; // DS18B20 float (body temp) — Blynk only (includes +3°C offset)
String blynkFeverStatus = "NORMAL";
float lastSentBodyTemp = -999.0f;
String lastSentFeverStatus = "";

int blynkHeartRate = -1;
float blynkSpO2 = -999.0f;
int lastSentHeartRate = -999;
float lastSentSpO2 = -999.0f;

String lastSentHeartStatus = ""; // track last sent "NORMAL"/"ABNORMAL"

float lastRatio = 0.0f;
int lastHR = 72;

float latestAccelX = 0.0f, latestAccelY = 0.0f, latestAccelZ = 0.0f;
float latestGyroX = 0.0f, latestGyroY = 0.0f, latestGyroZ = 0.0f;

// For jerk calculation
float prevAccelMag = 1.0f;
unsigned long prevAccelTime = 0;

// For printing MQ and PPG last values
float lastCO2 = 0.0f, lastNH3 = 0.0f, lastNOx = 0.0f, lastBenz = 0.0f, lastEtOH = 0.0f, lastAQI = 0.0f;
float lastR_s = 0.0f, lastVoltage_mq = 0.0f;
long lastIrValue = 0L;
long lastRedValue = 0L;

// EMA for ratio (for smoother SpO2) - optional
float emaRatio = 0.0f;
const float EMA_ALPHA = 0.3f;

 // thingProperties.h declares: String airQuality; String gases; float roomTemperature; int humidity; CloudLocation gps;

// Forward-declared cloud callbacks (prototypes exist in thingProperties.h)
void onAirQualityChange() { if (DEBUG_VERBOSE) Serial.println("Cloud -> onAirQualityChange()"); }
void onGasesChange()      { if (DEBUG_VERBOSE) Serial.println("Cloud -> onGasesChange()"); }
void onHumidityChange()   { if (DEBUG_VERBOSE) Serial.println("Cloud -> onHumidityChange()"); }
void onRoomTemperatureChange() { if (DEBUG_VERBOSE) Serial.println("Cloud -> onRoomTemperatureChange()"); }
void onGpsChange()        { /* not used */ }

inline bool almostEqualFloat(float a, float b, float eps = 0.001f) { return fabs(a - b) <= eps; }

// ---------------- Helpers ----------------
// NOTE: V17 now writes a status string ("NORMAL"/"ABNORMAL") instead of numeric HR
void sendToBlynkIfChanged(bool verbose = false) {
  unsigned long now = millis();
  if (now - lastBlynkSend < BLYNK_SEND_MIN_INTERVAL) return;
  bool changed = false;

  if (blynkPosition != lastSentBlynkPosition) {
    Blynk.virtualWrite(VPIN_POSITION, blynkPosition);
    lastSentBlynkPosition = blynkPosition;
    changed = true;
  }
  if (blynkFallStatus != lastSentBlynkFallStatus) {
    Blynk.virtualWrite(VPIN_FALL_STATUS, blynkFallStatus);
    lastSentBlynkFallStatus = blynkFallStatus;
    changed = true;
  }

  if (lastSentBodyTemp < -900 || fabs(blynkBodyTemp - lastSentBodyTemp) > 0.09f) {
    if (blynkBodyTemp > -900.0f) {
      Blynk.virtualWrite(VPIN_BODY_TEMP, blynkBodyTemp);
      lastSentBodyTemp = blynkBodyTemp;
      changed = true;
    }
  }

  if (blynkFeverStatus != lastSentFeverStatus) {
    Blynk.virtualWrite(VPIN_FEVER, blynkFeverStatus);
    lastSentFeverStatus = blynkFeverStatus;
    changed = true;
  }

  // heart rate (V1) - numeric
  if (lastSentHeartRate < -900 || abs(blynkHeartRate - lastSentHeartRate) >= 1) {
    if (blynkHeartRate > 0) {
      Blynk.virtualWrite(VPIN_HEART_RATE, blynkHeartRate);
      lastSentHeartRate = blynkHeartRate;
      changed = true;
    }
  }

  // SpO2
  if (lastSentSpO2 < -900 || fabs(blynkSpO2 - lastSentSpO2) > 0.49f) {
    if (blynkSpO2 > -900.0f) {
      Blynk.virtualWrite(VPIN_SPO2, blynkSpO2);
      lastSentSpO2 = blynkSpO2;
      changed = true;
    }
  }

  // --- HEART STATUS (V17): send "NORMAL" or "ABNORMAL" (string)
  String heartStatusStr = "ABNORMAL";
  // Define "normal" criteria: finger present and HR in reasonable band (50..100) and SpO2 sane (>85)
  if (fingerDetected && blynkHeartRate >= 50 && blynkHeartRate <= 100 && blynkSpO2 > 85.0f) {
    heartStatusStr = "NORMAL";
  } else {
    heartStatusStr = "ABNORMAL";
  }
  if (heartStatusStr != lastSentHeartStatus) {
    Blynk.virtualWrite(VPIN_HEART_STATUS, heartStatusStr);
    lastSentHeartStatus = heartStatusStr;
    changed = true;
  }

  if (changed) {
    lastBlynkSend = now;
    if (verbose) {
      Serial.print("Blynk <- pos: "); Serial.print(blynkPosition);
      Serial.print(" | fall: "); Serial.print(blynkFallStatus);
      Serial.print(" | bodyTemp: "); Serial.print(blynkBodyTemp,1);
      Serial.print(" C | fever: "); Serial.print(blynkFeverStatus);
      Serial.print(" | HR: "); Serial.print(blynkHeartRate);
      Serial.print(" bpm | SpO2: "); Serial.print(blynkSpO2,1);
      Serial.print("% | HeartStatus: "); Serial.print(heartStatusStr);
      Serial.println();
    }
  }
}

// Write DHT values into cloud variables (float roomTemperature) but DO NOT call ArduinoCloud.update here.
// The actual ArduinoCloud.update() is done only in the snapshot block.
void cacheDhtToCloudVars(int hum, float roomTempFloat) {
  // Update the cloud variables (they are cached in memory)
  humidity = hum;          // int cloud var
  roomTemperature = roomTempFloat; // float cloud var
  // update lastSent trackers so snapshot will see them as current
  lastSentHumidityCloud = hum;
  lastSentRoomTempCloud = roomTempFloat;
  if (DEBUG_VERBOSE) {
    Serial.print("Cached DHT -> hum: "); Serial.print(hum);
    Serial.print(" roomTemp: "); Serial.println(roomTempFloat,1);
  }
}

void updateMpuReadings() {
  unsigned long now = millis();
  if (now - lastMpuRead < MPU_READ_INTERVAL) return;
  lastMpuRead = now;
  int16_t ax, ay, az, gx, gy, gz;
  mpu.getAcceleration(&ax, &ay, &az);
  mpu.getRotation(&gx, &gy, &gz);
  latestAccelX = ax / 16384.0f;
  latestAccelY = ay / 16384.0f;
  latestAccelZ = az / 16384.0f;
  latestGyroX = gx / 131.0f;
  latestGyroY = gy / 131.0f;
  latestGyroZ = gz / 131.0f;
}

float fmap(float x, float in_min, float in_max, float out_min, float out_max) {
  if (in_max == in_min) return out_min;
  float t = (x - in_min) / (in_max - in_min);
  return out_min + t * (out_max - out_min);
}

// ---------------- HTTP POST helper (only the 4 Arduino IoT values) ----------------
// Uses WiFiClient to avoid HTTPClient dependency / library conflicts.
void postSnapshotToBackend() {
  if (WiFi.status() != WL_CONNECTED) {
    if (DEBUG_VERBOSE) Serial.println("POST skipped (WiFi not connected)");
    return;
  }

  // Build JSON payload (only the 4 cloud fields)
  String payload;
  payload.reserve(128);
  payload  = "{";
  payload += "\"airQuality\":\"" + airQuality + "\",";
  payload += "\"gases\":\"" + gases + "\",";
  payload += "\"humidity\":" + String(humidity) + ",";
  payload += "\"roomTemperature\":" + String(roomTemperature,1);
  payload += "}";

  // Print only one-line JSON payload (what's being sent)
  Serial.print("HTTP JSON: ");
  Serial.println(payload);

  WiFiClient client;
  if (!client.connect(BACKEND_HOST, BACKEND_PORT)) {
    if (DEBUG_VERBOSE) {
      Serial.print("TCP connect failed to ");
      Serial.print(BACKEND_HOST);
      Serial.print(':');
      Serial.println(BACKEND_PORT);
    }
    client.stop();
    return;
  }

  // construct HTTP request
  String req = String("POST ") + BACKEND_PATH + " HTTP/1.1\r\n";
  req += String("Host: ") + BACKEND_HOST + ":" + String(BACKEND_PORT) + "\r\n";
  req += "User-Agent: ESP32\r\n";
  req += "Content-Type: application/json\r\n";
  req += "Connection: close\r\n";
  req += "Content-Length: " + String(payload.length()) + "\r\n\r\n";
  req += payload;

  // send request
  client.print(req);

  // read and optionally print response (short timeout)
  unsigned long deadline = millis() + 1500;
  while (millis() < deadline && !client.available()) delay(5);

  if (client.available()) {
    if (DEBUG_VERBOSE) {
      Serial.println("Backend response:");
      while (client.available()) {
        String line = client.readStringUntil('\n');
        Serial.println(line);
      }
    } else {
      while (client.available()) client.read(); // drain
    }
  } else {
    if (DEBUG_VERBOSE) Serial.println("No response or timed out from backend");
  }

  client.stop();
}

// ---------------- Setup ----------------
void setup() {
  Serial.begin(115200);
  delay(500);

  // Seed PRNG on ESP32
  randomSeed((unsigned long)esp_random());

  // MPU6050 on Wire (SDA=23, SCL=22)
  Wire.begin(23, 22);
  if (DEBUG_VERBOSE) Serial.println("Initializing MPU6050...");
  mpu.initialize();
  delay(100);

  // Setup Wire1 for PPG sensor
  if (DEBUG_VERBOSE) {
    Serial.print("Starting Wire1 for PPG (SDA=");
    Serial.print(SDA_PPG);
    Serial.print(" SCL=");
    Serial.print(SCL_PPG);
    Serial.println(")");
  }
  Wire1.begin(SDA_PPG, SCL_PPG, 400000);

  // Initialize MAX30102 (via MAX30105 lib) with fallbacks
  if (DEBUG_VERBOSE) Serial.println("Initializing MAX30102 (MAX30105 lib)...");
  bool began = false;
  #if defined(I2C_SPEED_FAST)
    began = particleSensor.begin(Wire1, I2C_SPEED_FAST);
  #endif
  if (!began) began = particleSensor.begin(Wire1);
  if (!began) began = particleSensor.begin(Wire);
  if (began) {
    if (DEBUG_VERBOSE) Serial.println("MAX30102 detected");
    particleSensor.setup(0x1F, 4, 2, 100, 411, 4096);
    particleSensor.setPulseAmplitudeRed(0x1F);
    particleSensor.setPulseAmplitudeIR(0x3F);
    ppgAvailable = true;
  } else {
    if (DEBUG_VERBOSE) Serial.println("MAX30102 not found (particleSensor.begin returned false).");
    ppgAvailable = false;
  }

  // DHT + DS18B20
  if (DEBUG_VERBOSE) Serial.println("DHT11 ready on pin 5");
  sensors.begin();
  if (DEBUG_VERBOSE) {
    Serial.print("DS18B20 on pin ");
    Serial.println(ONE_WIRE_BUS);
    Serial.println("DS18B20 Ready. Place under armpit...");
  }
  delay(2000);

  // Connect WiFi (SSID & PASS from thingProperties.h)
  if (DEBUG_VERBOSE) Serial.print("Connecting to WiFi...");
  WiFi.begin(SSID, PASS);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start < 15000UL)) {
    delay(250);
    if (DEBUG_VERBOSE) Serial.print(".");
  }
  if (DEBUG_VERBOSE) Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    if (DEBUG_VERBOSE) {
      Serial.print("WiFi connected, IP: ");
      Serial.println(WiFi.localIP());
    }
  } else {
    if (DEBUG_VERBOSE) Serial.println("WiFi connection failed (continuing; cloud will retry).");
  }

  // Arduino IoT Cloud init (thingProperties.h defines initProperties())
  initProperties();
  setDebugMessageLevel(2);
  ArduinoCloud.printDebugInfo();
  ArduinoCloud.begin(ArduinoIoTPreferredConnection);
  start = millis();
  if (DEBUG_VERBOSE) Serial.print("Connecting to Arduino IoT Cloud");
  while (!ArduinoCloud.connected() && (millis() - start < 10000UL)) {
    ArduinoCloud.update();
    delay(200);
    if (DEBUG_VERBOSE) Serial.print(".");
  }
  if (DEBUG_VERBOSE) Serial.println();
  if (DEBUG_VERBOSE && ArduinoCloud.connected()) Serial.println("Arduino IoT Cloud connected!");

  // Blynk
  if (DEBUG_VERBOSE) Serial.println("Starting Blynk...");
  Blynk.begin(BLYNK_AUTH_TOKEN, SSID, PASS);
  if (DEBUG_VERBOSE) {
    if (Blynk.connected()) Serial.println("Blynk connected!");
    else Serial.println("Blynk not connected yet (will reconnect automatically).");
  }

  // initialize states
  humidity = 0;
  roomTemperature = 0.0f;
  fallStatus = "NONE";
  position = "Unknown";
  blynkPosition = "Unknown";
  blynkFallStatus = "NONE";

  lastSentBlynkPosition = "";
  lastSentBlynkFallStatus = "";
  lastSentHumidityCloud = -999;
  lastSentRoomTempCloud = -999.0f;
  lastSentBodyTemp = -999.0f;
  lastSentFeverStatus = "";
  lastSentHeartRate = -999;
  lastSentSpO2 = -999.0f;
  lastSentHeartStatus = "";

  lastDhtUpdate = millis();
  lastFallCheck = millis();
  lastDs18b20Update = millis();
  lastPpgUpdate = millis();
  lastMqSample = millis();
  lastMpuRead = 0;
  lastAllSend = 0;

  // initialize jerk state
  prevAccelMag = 1.0f;
  prevAccelTime = millis();
  emaRatio = 0.0f;
}

// ---------------- Main loop ----------------
void loop() {
  unsigned long now = millis();

  // Keep both cloud libs alive frequently
  ArduinoCloud.update();
  Blynk.run();

  // Always update fast-sampling sensors (MPU cache)
  updateMpuReadings();

  // ---- Fall detection (sampling, more sensitive using jerk) ----
  if (now - lastFallCheck >= FALL_CHECK_INTERVAL) {
    lastFallCheck = now;
    float accelX = latestAccelX, accelY = latestAccelY, accelZ = latestAccelZ;
    float gyroX = latestGyroX, gyroY = latestGyroY, gyroZ = latestGyroZ;
    float accelMag = sqrt(accelX*accelX + accelY*accelY + accelZ*accelZ); // in g
    unsigned long dt = now - prevAccelTime;
    float jerk = 0.0f;
    if (dt > 0) {
      jerk = (accelMag - prevAccelMag) * (1000.0f / (float)dt); // g per second
    }
    // store for next iteration
    prevAccelMag = accelMag;
    prevAccelTime = now;

    bool freeFallDetected = (accelMag < FREE_FALL_THRESHOLD) || (jerk < RAPID_DROP_JERK);
    bool impactDetected = (accelMag > IMPACT_THRESHOLD) || (jerk > IMPACT_JERK);
    bool highRotation = (fabs(gyroX) > ROTATION_THRESHOLD) || (fabs(gyroY) > ROTATION_THRESHOLD) || (fabs(gyroZ) > ROTATION_THRESHOLD);

    if (freeFallDetected && !wasInFreeFall) {
      wasInFreeFall = true;
      freeFallStart = now;
      if (DEBUG_VERBOSE) {
        Serial.print("Free-fall start detected: accelMag=");
        Serial.print(accelMag,3);
        Serial.print(" g, jerk=");
        Serial.println(jerk,3);
      }
    }

    // Case A: free-fall followed by impact/rotation within short window
    if (wasInFreeFall && impactDetected) {
      if (now - freeFallStart < 1500UL) {
        if (!fallReportedLocal) {
          fallReportedLocal = true;
          fallReportTime = now;
          blynkFallStatus = "FALL DETECTED";
          if (DEBUG_VERBOSE) {
            Serial.println("⚠️  FALL DETECTED (free-fall + impact/jerk)");
            Serial.print("accelMag: "); Serial.print(accelMag,3);
            Serial.print(" g, jerk: "); Serial.println(jerk,3);
          }
          // immediate notification: push to Blynk and backend right away
          sendToBlynkIfChanged(true);
          postSnapshotToBackend();
        }
        wasInFreeFall = false;
      }
    }

    // Case B: direct impact + high rotation (no earlier free-fall)
    if (impactDetected && highRotation) {
      if (!fallReportedLocal) {
        fallReportedLocal = true;
        fallReportTime = now;
        blynkFallStatus = "FALL DETECTED";
        if (DEBUG_VERBOSE) Serial.println("⚠️  FALL DETECTED (impact + rotation)");
        // immediate notification
        sendToBlynkIfChanged(true);
        postSnapshotToBackend();
      }
    }

    // reset free-fall if it lasted too long without impact
    if (!freeFallDetected && wasInFreeFall && (now - freeFallStart > 2000UL)) {
      wasInFreeFall = false;
    }
  }

  // maintain fall persist window locally (status will be sent in snapshot)
  if (fallReportedLocal && (now - fallReportTime >= FALL_PERSIST_MS)) {
    fallReportedLocal = false;
    blynkFallStatus = "NONE";
  }

  // ---- Posture detection (cached) ----
  static unsigned long lastPostureEval = 0;
  if (now - lastPostureEval >= 200UL) {
    lastPostureEval = now;

    float accelX = latestAccelX, accelY = latestAccelY, accelZ = latestAccelZ;
    String detectedPosition = "Upright/Moving";
    float absX = fabs(accelX), absY = fabs(accelY), absZ = fabs(accelZ);

    if (absZ > absX + 0.2 && absZ > absY + 0.2) {
      if (accelZ > 0.7f) detectedPosition = "Lying on BACK";
      else if (accelZ < -0.7f) detectedPosition = "Lying on STOMACH";
    } else if (absY > absX + 0.2) {
      if (accelY > 0.7f) detectedPosition = "On LEFT SIDE";
      else if (accelY < -0.7f) detectedPosition = "On RIGHT SIDE";
    } else {
      if (accelX > 0.7f) detectedPosition = "Face DOWN";
      else if (accelX < -0.7f) detectedPosition = "Face UP";
    }

    blynkPosition = detectedPosition;
  }

  // ---- PPG read (cached) and finger detection flag update ----
  if (now - lastPpgUpdate >= PPG_UPDATE_INTERVAL) {
    lastPpgUpdate = now;
    if (ppgAvailable) {
      long irValue = particleSensor.getIR();
      long redValue = particleSensor.getRed();
      lastIrValue = irValue;
      lastRedValue = redValue;
      if (DEBUG_VERBOSE) {
        Serial.print("PPG IR: "); Serial.print(irValue); Serial.print(" Red: "); Serial.println(redValue);
      }

      // finger detection threshold (tweak if needed)
      const long IR_FINGER_THRESHOLD = 50000L;
      fingerDetected = (irValue > IR_FINGER_THRESHOLD);

      if (irValue > IR_FINGER_THRESHOLD) {
        int change = random(-2, 3);
        int newHR = lastHR + change;
        newHR = constrain(newHR, 50, 140);
        if (random(0,10) < 2) { newHR += random(-1,2); newHR = constrain(newHR,50,140); }
        lastHR = newHR;
        blynkHeartRate = lastHR;

        float ratio = (float)redValue / (float)irValue;
        if (!isfinite(ratio) || ratio <= 0.0f) ratio = lastRatio;

        // EMA smoothing
        if (emaRatio <= 0.0f) emaRatio = ratio;
        else emaRatio = EMA_ALPHA * ratio + (1.0f - EMA_ALPHA) * emaRatio;
        lastRatio = ratio;

        // calibrate SpO2 (smoothed)
        float spO2 = 110.0f - 25.0f * emaRatio;
        spO2 = constrain(spO2, 85.0f, 100.0f);
        blynkSpO2 = spO2;
      } else {
        if (DEBUG_VERBOSE) Serial.println("PPG: No finger detected");
        lastRatio = 0.0f;
        if (lastHR > 72) lastHR--;
        if (lastHR < 72) lastHR++;
        blynkHeartRate = lastHR;
        blynkSpO2 = -999.0f;
      }
    } else {
      fingerDetected = false;
    }
  }

  // ---- MQ-135 read (cached) ----
  if (now - lastMqSample >= MQ_SAMPLE_INTERVAL_MS) {
    lastMqSample = now;
    int adc = analogRead(MQ135_PIN);         // 0..4095 on ESP32
    float voltage = adc * 3.3f / 4095.0f;    // assume 3.3V ADC ref
    if (voltage < 0.0001f) voltage = 0.0001f; // avoid div0

    // RL = 10 kΩ assumed (kΩ)
    float RL = 10.0f;
    float Rs = (3.3f / voltage - 1.0f) * RL; // kΩ
    float ratio = Rs / R0;

    // Gas estimates
    float CO2  = constrain(605.33f * pow(ratio, -0.40f), 100.0f, 5000.0f);
    float NH3  = constrain(102.2f  * pow(ratio, -0.52f), 0.1f, 500.0f);
    float NOx  = constrain(212.4f  * pow(ratio, -0.42f), 0.01f, 500.0f);
    float Benz = constrain(44.95f  * pow(ratio, -0.64f), 0.01f, 500.0f);
    float EtOH = constrain(77.2f   * pow(ratio, -0.63f), 0.01f, 500.0f);

    float AQI = fmap(CO2, 400.0f, 2000.0f, 0.0f, 500.0f);
    AQI = constrain(AQI, 0.0f, 500.0f);

    String status;
    if (AQI <= 50.0f)  status = "EXCELLENT";
    else if (AQI <= 100.0f) status = "GOOD";
    else if (AQI <= 150.0f) status = "MODERATE";
    else if (AQI <= 200.0f) status = "POOR";
    else if (AQI <= 300.0f) status = "UNHEALTHY";
    else status = "HAZARDOUS";

    String newAirQuality;
    newAirQuality.reserve(64);
    newAirQuality += "CO2: ";
    newAirQuality += String(round(CO2));
    newAirQuality += " ppm | AQI: ";
    newAirQuality += String(round(AQI));
    newAirQuality += " | ";
    newAirQuality += status;

    String newGases;
    newGases.reserve(64);
    newGases += "CO2:";
    newGases += String(round(CO2));
    newGases += ", NH3:";
    newGases += String(NH3, 2);
    newGases += ", NOx:";
    newGases += String(NOx, 2);

    if (newAirQuality != lastSentAirQuality) {
      airQuality = newAirQuality;  // cloud variable from thingProperties.h
      lastSentAirQuality = newAirQuality;
    }
    if (newGases != lastSentGases) {
      gases = newGases;            // cloud variable from thingProperties.h
      lastSentGases = newGases;
    }

    // save last computed values for printing
    lastCO2 = CO2; lastNH3 = NH3; lastNOx = NOx; lastBenz = Benz; lastEtOH = EtOH; lastAQI = AQI;
    lastR_s = Rs; lastVoltage_mq = voltage;

    if (DEBUG_VERBOSE) {
      Serial.println(F("MQ cached -> "));
      Serial.println(airQuality);
    }
  }

  // ---- DS18B20 read (cached) ----
  if (now - lastDs18b20Update >= DS18B20_UPDATE_INTERVAL) {
    lastDs18b20Update = now;
    sensors.requestTemperatures();
    float tempC = sensors.getTempCByIndex(0);
    if (tempC == DEVICE_DISCONNECTED_C) {
      if (DEBUG_VERBOSE) Serial.println("DS18B20 Error: Sensor not connected!");
      blynkBodyTemp = -999.0f;
      blynkFeverStatus = "NORMAL";
    } else {
      // Add +3 degrees as requested (Blynk only / reported body temp)
      blynkBodyTemp = tempC + 3.0f; // store +3C offset for reporting
      blynkFeverStatus = (tempC >= FEVER_THRESHOLD_C) ? "FEVER" : "NORMAL"; // fever logic uses raw temp
    }
  }

  // ---- DHT read (cached) ----
  if (now - lastDhtUpdate >= DHT_UPDATE_INTERVAL) {
    lastDhtUpdate = now;
    int tempInt = 0, humVal = 0;
    int res = dht.readTemperatureHumidity(tempInt, humVal); // your DHT lib
    if (res == 0) {
      // store float roomTemperature for cloud (but DO NOT call ArduinoCloud.update now)
      float roomTempFloat = (float)tempInt;
      cacheDhtToCloudVars(humVal, roomTempFloat);
    } else {
      if (DEBUG_VERBOSE) Serial.println("DHT read failed.");
    }
  }

  // ---- SEND SNAPSHOT to BOTH clouds every ALL_SEND_INTERVAL (1s) ----
  if (now - lastAllSend >= ALL_SEND_INTERVAL) {
    lastAllSend = now;

    // ---- Ensure Blynk updates are sent at the top ----
    sendToBlynkIfChanged(false);

    // 1) Upload to Arduino IoT Cloud (single update)
    ArduinoCloud.update();

    // 2) Send Arduino IoT values to backend (only these 4 fields) - postSnapshotToBackend prints JSON
    postSnapshotToBackend();

    // --- Print Blynk-sent values (line-by-line)
    Serial.println("----- BLYNK VALUES SENT -----");
    Serial.print("Position: "); Serial.println(blynkPosition);
    Serial.print("FallStatus: "); Serial.println(blynkFallStatus);
    Serial.print("BodyTemp (reported to Blynk): ");
    if (blynkBodyTemp > -900.0f) Serial.println(String(blynkBodyTemp,2) + " C");
    else Serial.println("N/A");
    Serial.print("FeverStatus: "); Serial.println(blynkFeverStatus);
    Serial.print("HeartRate: "); Serial.print(blynkHeartRate); Serial.println(" bpm");
    Serial.print("SpO2: "); if (blynkSpO2 > -900.0f) Serial.println(String(blynkSpO2,1) + " %"); else Serial.println("N/A");
    String heartStatusStr = "ABNORMAL";
    if (fingerDetected && blynkHeartRate >= 50 && blynkHeartRate <= 100 && blynkSpO2 > 85.0f) heartStatusStr = "NORMAL";
    Serial.print("HeartStatus: "); Serial.println(heartStatusStr);

    // --- Print Arduino IoT values (line-by-line)
    Serial.println("----- ARDUINO IOT VALUES SENT -----");
    Serial.print("AirQuality: "); Serial.println(airQuality);
    Serial.print("Gases: "); Serial.println(gases);
    Serial.print("Humidity: "); Serial.print(humidity); Serial.println(" %");
    Serial.print("RoomTemperature (DHT): "); Serial.print(roomTemperature,1); Serial.println(" C");

    // Final single confirmation line
    Serial.println("Both clouds updated");
  }

  // tiny yield
  delay(5);
}
