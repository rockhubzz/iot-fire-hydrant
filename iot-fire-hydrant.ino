// ════════════════════════════════════════════════════════════════
//  hydrant_monitor.ino
//  Sensors → MQTT (HiveMQ TLS) + Firestore (params & valve control)
// ════════════════════════════════════════════════════════════════

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

#include "secrets.h"   // credentials — gitignored
#include "config.h"    // pins, topics, intervals — safe to commit

// ════════════════════════════════════════════════════════════════
//  Data Structures
// ════════════════════════════════════════════════════════════════

struct SensorParams {
  int  firePercentCriticalThreshold  = 80;
  int  firePercentThreshold          = 30;
  int  firePercentWarningThreshold   = 70;
  int  fireRawMax                    = 4095;
  int  fireRawMin                    = 0;
  int  flowRateThreshold             = 10;
  int  pressureThreshold             = 5;
  int  smokePercentCriticalThreshold = 60;
  int  smokePercentWarningThreshold  = 30;
  int  smokeRawMax                   = 1000;
  int  smokeRawMin                   = 0;
  int  tempRawMax                    = 100;
  int  tempRawMin                    = 0;
  int  temperatureCriticalThreshold  = 70;
  int  temperatureThreshold          = 60;
  int  temperatureWarningThreshold   = 50;
  int  waterLevelThreshold           = 30;
  bool waterLevelNotificationEnabled = true;
};

struct SensorReadings {
  int   flameRaw;
  int   gasRaw;
  int   water;
  float temp;
  float hum;
  float flamePct;
  float smokePct;
};

struct SensorFlags {
  bool fire, fireWarning, fireCritical;
  bool smoke, smokeCritical;
  bool tempWarning, tempHigh, tempCritical;
  bool fireConfirmed;
  bool waterLow;
};

struct ValveControl {
  bool   valveOpen   = false;
  String controlMode = "AUTO";
};

// ════════════════════════════════════════════════════════════════
//  Globals
// ════════════════════════════════════════════════════════════════

SensorParams  params;
ValveControl  valve;

FirebaseData   fbData;
FirebaseConfig fbConfig;
FirebaseAuth   fbAuth;
bool           firebaseReady = false;

WiFiClientSecure espClient;
PubSubClient     mqttClient(espClient);
DHT              dht(DHT_PIN, DHT_TYPE);

unsigned long lastParamFetch          = 0;
unsigned long lastControlFetch        = 0;
unsigned long manualClosedSince       = 0;
bool          manualClosedTimerActive = false;
bool          lastRelayState          = false;

// ════════════════════════════════════════════════════════════════
//  Utilities
// ════════════════════════════════════════════════════════════════

float rawToPercent(int raw, int rawMin, int rawMax) {
  return (float)(constrain(raw, rawMin, rawMax) - rawMin)
       / (rawMax - rawMin) * 100.0f;
}

// ── Firestore helpers ────────────────────────────────────────────

bool fsGetDocument(const char* path) {
  return Firebase.Firestore.getDocument(&fbData, FB_PROJECT, "", path, "");
}

bool fsParseInt(FirebaseJson& json, const char* field, int& target) {
  FirebaseJsonData result;
  String key = String("fields/") + field + "/integerValue";
  if (json.get(result, key.c_str())) { target = result.stringValue.toInt(); return true; }
  return false;
}

bool fsParseStr(FirebaseJson& json, const char* field, String& target) {
  FirebaseJsonData result;
  String key = String("fields/") + field + "/stringValue";
  if (json.get(result, key.c_str())) { target = result.stringValue; return true; }
  return false;
}

bool fsParseBool(FirebaseJson& json, const char* field, bool& target) {
  FirebaseJsonData result;
  String key = String("fields/") + field + "/booleanValue";
  if (json.get(result, key.c_str())) { target = result.boolValue; return true; }
  return false;
}

// ════════════════════════════════════════════════════════════════
//  Firebase / Firestore
// ════════════════════════════════════════════════════════════════

void initFirebase() {
  fbConfig.api_key               = FB_API_KEY;
  fbConfig.database_url          = FB_DB_URL;
  fbAuth.user.email              = FB_EMAIL;
  fbAuth.user.password           = FB_PASS;
  fbConfig.token_status_callback = tokenStatusCallback;

  Firebase.begin(&fbConfig, &fbAuth);
  Firebase.reconnectNetwork(true);

  Serial.print("Waiting for Firebase");
  unsigned long t = millis();
  while (!Firebase.ready() && millis() - t < 10000) {
    delay(500); Serial.print(".");
  }
  firebaseReady = Firebase.ready();
  Serial.println(firebaseReady
    ? "\n✅ Firebase ready!"
    : "\n⚠️ Firebase timeout, using defaults.");
}

void fetchSensorParams() {
  if (!firebaseReady || !Firebase.ready()) {
    Serial.println("⚠️ Firebase not ready, using cached params.");
    return;
  }
  Serial.println("📡 Fetching sensor params...");
  if (!fsGetDocument(FS_PARAMS)) {
    Serial.printf("❌ Params fetch error: %s\n", fbData.errorReason().c_str());
    return;
  }

  FirebaseJson json;
  json.setJsonData(fbData.payload().c_str());

  fsParseInt (json, "firePercentCriticalThreshold",  params.firePercentCriticalThreshold);
  fsParseInt (json, "firePercentThreshold",          params.firePercentThreshold);
  fsParseInt (json, "firePercentWarningThreshold",   params.firePercentWarningThreshold);
  fsParseInt (json, "fireRawMax",                    params.fireRawMax);
  fsParseInt (json, "fireRawMin",                    params.fireRawMin);
  fsParseInt (json, "flowRateThreshold",             params.flowRateThreshold);
  fsParseInt (json, "pressureThreshold",             params.pressureThreshold);
  fsParseInt (json, "smokePercentCriticalThreshold", params.smokePercentCriticalThreshold);
  fsParseInt (json, "smokePercentWarningThreshold",  params.smokePercentWarningThreshold);
  fsParseInt (json, "smokeRawMax",                   params.smokeRawMax);
  fsParseInt (json, "smokeRawMin",                   params.smokeRawMin);
  fsParseInt (json, "tempRawMax",                    params.tempRawMax);
  fsParseInt (json, "tempRawMin",                    params.tempRawMin);
  fsParseInt (json, "temperatureCriticalThreshold",  params.temperatureCriticalThreshold);
  fsParseInt (json, "temperatureThreshold",          params.temperatureThreshold);
  fsParseInt (json, "temperatureWarningThreshold",   params.temperatureWarningThreshold);
  fsParseInt (json, "waterLevelThreshold",           params.waterLevelThreshold);
  fsParseBool(json, "waterLevelNotificationEnabled", params.waterLevelNotificationEnabled);

  Serial.println("✅ Params loaded.");
}

void fetchValveControl() {
  if (!firebaseReady || !Firebase.ready()) return;

  String prevMode  = valve.controlMode;
  bool   prevValve = valve.valveOpen;

  if (!fsGetDocument(FS_VALVE)) {
    Serial.printf("❌ Control fetch error: %s\n", fbData.errorReason().c_str());
    return;
  }

  FirebaseJson json;
  json.setJsonData(fbData.payload().c_str());
  fsParseStr(json, "controlMode", valve.controlMode);

  if (valve.controlMode == "MANUAL") {
    fsParseBool(json, "valveOpen", valve.valveOpen);
  } else {
    valve.valveOpen = false;
  }

  if (valve.controlMode != prevMode || valve.valveOpen != prevValve) {
    manualClosedTimerActive = false;
    manualClosedSince       = 0;
    Serial.println("⏱️ Timer reset due to Firestore change.");
  }

  Serial.printf("🎛️ Mode: %s | Valve: %s\n",
    valve.controlMode.c_str(),
    valve.valveOpen ? "OPEN" : "CLOSE");
}

void pushValveStatus(bool relayOn) {
  if (!firebaseReady || !Firebase.ready()) return;

  bool isAuto = (valve.controlMode != "MANUAL");
  FirebaseJson content;
  content.set("fields/valveOpen/booleanValue", relayOn);
  content.set("fields/lastAction/stringValue",
    isAuto ? (relayOn ? "AUTO_OPEN" : "AUTO_CLOSE")
           : (relayOn ? "OPEN"      : "CLOSE"));

  if (Firebase.Firestore.patchDocument(
        &fbData, FB_PROJECT, "", FS_VALVE,
        content.raw(), "valveOpen,lastAction")) {
    Serial.println("📤 Valve status synced to Firestore.");
  } else {
    Serial.printf("❌ Valve sync error: %s\n", fbData.errorReason().c_str());
  }
}

// ════════════════════════════════════════════════════════════════
//  Sensors
// ════════════════════════════════════════════════════════════════

SensorReadings readSensors() {
  SensorReadings r;
  r.flameRaw = analogRead(FLAME_ANALOG);
  r.gasRaw   = analogRead(MQ2_PIN);
  r.water    = digitalRead(WATER_PIN);
  r.temp     = dht.readTemperature();
  r.hum      = dht.readHumidity();
  // Flame sensor is inverse: lower raw value = more fire detected
  r.flamePct = 100.0f - rawToPercent(r.flameRaw, params.fireRawMin,  params.fireRawMax);
  r.smokePct = rawToPercent(r.gasRaw, params.smokeRawMin, params.smokeRawMax);
  return r;
}

SensorFlags evaluateFlags(const SensorReadings& s) {
  SensorFlags f = {};

  f.fire         = s.flamePct >= params.firePercentThreshold;
  f.fireWarning  = s.flamePct >= params.firePercentWarningThreshold;
  f.fireCritical = s.flamePct >= params.firePercentCriticalThreshold;

  f.smoke         = s.smokePct >= params.smokePercentWarningThreshold;
  f.smokeCritical = s.smokePct >= params.smokePercentCriticalThreshold;

  f.tempWarning  = !isnan(s.temp) && s.temp >= params.temperatureWarningThreshold;
  f.tempHigh     = !isnan(s.temp) && s.temp >= params.temperatureThreshold;
  f.tempCritical = !isnan(s.temp) && s.temp >= params.temperatureCriticalThreshold;

  f.waterLow = (s.water == LOW);

  f.fireConfirmed = f.fireCritical || f.smokeCritical || f.tempCritical;

  return f;
}

// ════════════════════════════════════════════════════════════════
//  Relay
// ════════════════════════════════════════════════════════════════

bool computeRelay(const SensorFlags& f) {
  // Safety override: no water → relay OFF regardless of mode
  if (f.waterLow) return false;
  // MANUAL: Firestore controls the valve
  if (valve.controlMode == "MANUAL") return valve.valveOpen;
  // AUTO: sensor-driven
  return f.fireConfirmed;
}

void applyRelay(bool relayOn) {
  digitalWrite(RELAY_PIN, relayOn ? HIGH : LOW);
  if (relayOn != lastRelayState) {
    lastRelayState = relayOn;
    pushValveStatus(relayOn);
    publishValveStatus(relayOn);
  }
}

// ════════════════════════════════════════════════════════════════
//  MQTT
// ════════════════════════════════════════════════════════════════

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  // Reserved for future incoming commands via MQTT
}

void mqttReconnect() {
  while (!mqttClient.connected()) {
    Serial.print("Connecting to MQTT...");
    String clientId = "ESP32-" + String(random(0xffff), HEX);
    if (mqttClient.connect(clientId.c_str(), MQTT_USER, MQTT_PASS)) {
      Serial.println(" ✅ connected!");
      mqttClient.subscribe(MQTT_TOPIC_VALVE);
    } else {
      Serial.printf(" ❌ rc=%d, retry in 3s\n", mqttClient.state());
      delay(3000);
    }
  }
}

void publishMQTT(const SensorReadings& s, const SensorFlags& f, bool relayOn) {
  String payload = "{";
  payload += "\"flame_raw\":"    + String(s.flameRaw)                       + ",";
  payload += "\"flame_pct\":"    + String(s.flamePct, 1)                    + ",";
  payload += "\"gas_raw\":"      + String(s.gasRaw)                         + ",";
  payload += "\"smoke_pct\":"    + String(s.smokePct, 1)                    + ",";
  payload += "\"temp\":"         + String(s.temp, 1)                        + ",";
  payload += "\"hum\":"          + String(s.hum, 1)                         + ",";
  payload += "\"water\":"        + String(s.water)                          + ",";
  payload += "\"fire\":"         + String(f.fire          ? "true":"false") + ",";
  payload += "\"fire_warn\":"    + String(f.fireWarning   ? "true":"false") + ",";
  payload += "\"fire_crit\":"    + String(f.fireCritical  ? "true":"false") + ",";
  payload += "\"smoke\":"        + String(f.smoke         ? "true":"false") + ",";
  payload += "\"smoke_crit\":"   + String(f.smokeCritical ? "true":"false") + ",";
  payload += "\"temp_warn\":"    + String(f.tempWarning   ? "true":"false") + ",";
  payload += "\"temp_crit\":"    + String(f.tempCritical  ? "true":"false") + ",";
  payload += "\"confirmed\":"    + String(f.fireConfirmed ? "true":"false") + ",";
  payload += "\"relay\":"        + String(relayOn         ? "true":"false");
  payload += "}";

  bool ok = mqttClient.publish(MQTT_TOPIC_SENSOR, payload.c_str());
  Serial.printf("MQTT: %s\n", ok ? "✅ published" : "❌ failed");
}

void publishValveStatus(bool relayOn) {
  String lastAction = (valve.controlMode == "MANUAL")
    ? (relayOn ? "MANUAL_OPEN" : "MANUAL_CLOSE")
    : (relayOn ? "AUTO_OPEN"   : "AUTO_CLOSE");

  String payload = "{";
  payload += "\"valve\":"        + String(relayOn ? "true" : "false") + ",";
  payload += "\"mode\":\""       + valve.controlMode                  + "\",";
  payload += "\"lastAction\":\"" + lastAction                         + "\"";
  payload += "}";

  bool ok = mqttClient.publish(MQTT_TOPIC_VALVE, payload.c_str(), true);
  Serial.printf("Valve MQTT: %s → %s\n", ok ? "✅" : "❌", payload.c_str());
}

// ════════════════════════════════════════════════════════════════
//  Serial Debug
// ════════════════════════════════════════════════════════════════

void printStatus(const SensorReadings& s, const SensorFlags& f, bool relayOn) {
  Serial.println("===== STATUS SENSOR =====");
  Serial.printf("🔥 Flame : %4d | %5.1f%%  %s\n", s.flameRaw, s.flamePct,
    f.fireCritical ? "🚨KRITIS" : f.fireWarning ? "⚠️WARN" : f.fire ? "🔥" : "✅");
  Serial.printf("💨 Smoke : %4d | %5.1f%%  %s\n", s.gasRaw, s.smokePct,
    f.smokeCritical ? "🚨KRITIS" : f.smoke ? "💨" : "✅");
  Serial.printf("🌡️ Temp  : %.1f°C  %s\n", s.temp,
    f.tempCritical ? "🚨KRITIS" : f.tempHigh ? "⚠️TINGGI" : f.tempWarning ? "⚠️WARN" : "✅");
  Serial.printf("💧 Water : %s\n",
    f.waterLow ? "🚨 LOW — RELAY FORCED OFF" : "✅ OK");
  Serial.printf("🎛️ Mode  : %s\n", valve.controlMode.c_str());
  Serial.printf("🚨 Fire  : %s\n", f.fireConfirmed ? "CONFIRMED" : "NO");
  Serial.printf("🔌 Relay : %s%s\n",
    relayOn ? "ON" : "OFF",
    f.waterLow ? " (forced OFF — no water)" : "");
  Serial.printf("📡 MQTT  : %s | Firebase: %s\n",
    mqttClient.connected() ? "OK" : "DISCONNECTED",
    Firebase.ready()       ? "OK" : "DISCONNECTED");
  Serial.println("=========================\n");
}

// ════════════════════════════════════════════════════════════════
//  Manual Timeout
// ════════════════════════════════════════════════════════════════

void checkManualTimeout() {
  // Only applies in MANUAL mode with valve closed
  if (valve.controlMode != "MANUAL" || valve.valveOpen) {
    manualClosedTimerActive = false;
    manualClosedSince       = 0;
    return;
  }

  if (!manualClosedTimerActive) {
    manualClosedTimerActive = true;
    manualClosedSince       = millis();
    Serial.println("⏱️ Manual+Closed timer started (30 min).");
    return;
  }

  unsigned long elapsed   = millis() - manualClosedSince;
  unsigned long remaining = MANUAL_TIMEOUT_MS - elapsed;

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint >= 60000) {
    lastPrint = millis();
    Serial.printf("⏱️ Auto-switch in %lu min...\n", remaining / 60000);
  }

  if (elapsed >= MANUAL_TIMEOUT_MS) {
    Serial.println("⏰ Manual+Closed timeout! Switching to AUTO mode.");

    valve.controlMode       = "AUTO";
    valve.valveOpen         = false;
    manualClosedTimerActive = false;
    manualClosedSince       = 0;

    FirebaseJson content;
    content.set("fields/controlMode/stringValue", "AUTO");
    content.set("fields/valveOpen/booleanValue",  false);
    content.set("fields/lastAction/stringValue",  "AUTO_TIMEOUT");

    if (Firebase.Firestore.patchDocument(
          &fbData, FB_PROJECT, "", FS_VALVE,
          content.raw(), "controlMode,valveOpen,lastAction")) {
      Serial.println("📤 Mode switch synced to Firestore.");
    } else {
      Serial.printf("❌ Mode sync error: %s\n", fbData.errorReason().c_str());
    }

    publishValveStatus(false);
  }
}

// ════════════════════════════════════════════════════════════════
//  Setup & Loop
// ════════════════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);

  pinMode(WATER_PIN, INPUT_PULLUP);
  pinMode(LED_PIN,   OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(LED_PIN,   LOW);
  digitalWrite(RELAY_PIN, LOW);

  dht.begin();

  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nWiFi connected. IP: " + WiFi.localIP().toString());

  espClient.setInsecure();  // swap to setCACert(HIVEMQ_CA) for strict TLS
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(512);
  mqttClient.setKeepAlive(60);
  mqttClient.setSocketTimeout(10);

  initFirebase();
  fetchSensorParams();
  fetchValveControl();

  Serial.printf("MQ-2 warming up (%lus)...\n", WARMUP_MS / 1000);
  delay(WARMUP_MS);
}

void loop() {
  if (!mqttClient.connected()) mqttReconnect();
  mqttClient.loop();

  unsigned long now = millis();
  if (now - lastParamFetch >= INTERVAL_PARAMS) {
    lastParamFetch = now;
    fetchSensorParams();
  }
  if (now - lastControlFetch >= INTERVAL_CONTROL) {
    lastControlFetch = now;
    fetchValveControl();
  }

  checkManualTimeout();

  SensorReadings readings = readSensors();
  SensorFlags    flags    = evaluateFlags(readings);
  bool           relayOn  = computeRelay(flags);

  applyRelay(relayOn);
  printStatus(readings, flags, relayOn);
  publishMQTT(readings, flags, relayOn);

  // LED: system health indicator (sensor OK + MQTT connected)
  bool healthy = !isnan(readings.temp) && mqttClient.connected();
  digitalWrite(LED_PIN, healthy ? HIGH : LOW);

  delay(1000);
}
