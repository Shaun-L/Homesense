// HomeSense: indoor comfort monitor. BMP280 -> local comfort rule -> OLED face, LEDs, buzzer,
// plus signed telemetry over Wi-Fi/MQTT. Open Serial Monitor at 115200.
// Old kit check sketch is kept in extras/kit_check.cpp.
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_BMP280.h>
#include <esp_task_wdt.h>
#include <mbedtls/md.h>
#include <time.h>
#include "config.h"
#include "secrets.h"

// Fall 2026 pin map (same as the kit check)
const int LED_RED = 2, LED_YELLOW = 4, LED_GREEN = 15;
const int BUTTON_1 = 32, BUTTON_2 = 33;              // to GND, INPUT_PULLUP
const int POT_ADC = 34, BUZZER = 27;
const int OLED_CS = 5, OLED_DC = 16, OLED_RST = 17;  // SCK 18, MOSI 23
const int I2C_SDA = 21, I2C_SCL = 22;
const uint8_t BMP280_ADDR = 0x76;

Adafruit_SSD1306 oled(128, 64, &SPI, OLED_DC, OLED_RST, OLED_CS);
Adafruit_BMP280 bmp(&Wire);
#if MQTT_USE_TLS
WiFiClientSecure net;
#else
WiFiClient net;
#endif
PubSubClient mqtt(net);
String topicTelemetry, topicStatus, topicEvent, topicDownlink;

enum Comfort : uint8_t { COMFY, HOT, COLD };
const char* COMFORT_NAMES[] = {"comfy", "hot", "cold"};

// ---- device state ----
uint32_t bootCount = 0, seq = 0, dropped = 0, wifiStackResets = 0;
const char* resetReason = "unknown";
bool bootEventSent = false;

bool sensorOk = false;
float tempF = NAN, pressureHpa = NAN, targetF = 22.0f, potSmooth = -1;
Comfort comfort = COMFY;
uint32_t outOfBandSince = 0;
bool alertActive = false, rapidChange = false;
uint32_t lastBeepMs = 0, snoozeStart = 0;
bool snoozeActive = false;

float outdoorF = NAN;
uint32_t outdoorAtMs = 0;
long lastDownlinkTs = 0;
char wxNote[24] = "";

uint32_t mqttDownSince = 0, wifiDownSince = 0, lastWifiOutageS = 0;
int lastMqttState = 0;
int page = 0;                       // button 2: 0 = face, 1 = diagnostics

// ---- offline queue (RAM ring buffer) ----
struct Reading {
  uint32_t seq, upS;
  long ts;                          // epoch seconds, 0 if NTP not synced yet
  float t, p, target;
  Comfort comfort;
  bool alert, valid;
};
Reading queue_[QUEUE_CAPACITY];
int qHead = 0, qCount = 0;

// ---- history for rapid-change detection (one entry per publish sample) ----
const int HIST = RAPID_PRESSURE_WINDOW + 1;
float tHist[HIST], pHist[HIST];
int hHead = 0, hCount = 0;

void logLine(const char* fmt, ...) {
  char buf[200];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof buf, fmt, args);
  va_end(args);
  Serial.printf("[%7lus] %s\n", millis() / 1000, buf);
}

bool timeValid() { return time(nullptr) > 1700000000; }

const char* resetReasonName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "poweron";
    case ESP_RST_SW:       return "software";
    case ESP_RST_PANIC:    return "panic";
    case ESP_RST_INT_WDT:  return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_WDT:      return "wdt";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_EXT:      return "external";
    default:               return "unknown";
  }
}

// JSON number, or null when the value is missing
String jsonNum(float v, int digits) { return isnan(v) ? String("null") : String(v, digits); }

// ---- message signing: payload is "<json body>\n<hex HMAC-SHA256 of body>" ----
String hmacHex(const String& body) {
  uint8_t mac[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                  (const uint8_t*)DEVICE_HMAC_KEY, strlen(DEVICE_HMAC_KEY),
                  (const uint8_t*)body.c_str(), body.length(), mac);
  char hex[65];
  for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", mac[i]);
  return String(hex);
}

String signedMessage(const String& body) { return body + "\n" + hmacHex(body); }

bool equalsConstTime(const String& a, const String& b) {
  if (a.length() != b.length()) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < a.length(); i++) diff |= a[i] ^ b[i];
  return diff == 0;
}

void publishEvent(const char* name, const String& extra = "") {
  if (!mqtt.connected()) return;
  String body = String("{\"dev\":\"" DEVICE_ID "\",\"boot\":") + bootCount +
                ",\"ts\":" + (long)(timeValid() ? time(nullptr) : 0) +
                ",\"up\":" + millis() / 1000 + ",\"event\":\"" + name + "\"" + extra + "}";
  mqtt.publish(topicEvent.c_str(), signedMessage(body).c_str());
  logLine("event %s%s", name, extra.c_str());
}

// ---- downlink from server: outdoor temperature + optional weather note ----
void onMessage(char* topic, byte* payload, unsigned int len) {
  String msg;
  msg.reserve(len);
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  int nl = msg.lastIndexOf('\n');
  if (nl < 0) { logLine("downlink ignored: unsigned"); return; }
  String body = msg.substring(0, nl), sig = msg.substring(nl + 1);
  sig.trim();
  if (!equalsConstTime(sig, hmacHex(body))) { logLine("downlink ignored: bad signature"); return; }

  JsonDocument doc;
  if (deserializeJson(doc, body)) { logLine("downlink ignored: bad JSON"); return; }
  long ts = doc["ts"].as<long>();
  long now = time(nullptr);
  // reject replays: timestamps must increase and (once NTP works) be within 30 min of now
  if (ts <= lastDownlinkTs || (timeValid() && labs(now - ts) > 1800)) {
    logLine("downlink ignored: stale or replayed ts=%ld", ts);
    return;
  }
  lastDownlinkTs = ts;
  if (!doc["out_f"].isNull()) {      // JSON may send 65 or 65.1
    outdoorF = doc["out_f"].as<float>();
    outdoorAtMs = millis();
  }
  strlcpy(wxNote, doc["wx"] | "", sizeof wxNote);
  logLine("downlink: outdoor %.1f F, wx \"%s\"", outdoorF, wxNote);
}

// ---- sensing ----
bool initBmp() {
  if (!bmp.begin(BMP280_ADDR)) return false;
  // forced mode: the sensor sleeps between readings, which keeps self-heating down
  bmp.setSampling(Adafruit_BMP280::MODE_FORCED, Adafruit_BMP280::SAMPLING_X2,
                  Adafruit_BMP280::SAMPLING_X16, Adafruit_BMP280::FILTER_X4,
                  Adafruit_BMP280::STANDBY_MS_1);
  return true;
}

void readSensor() {
  if (!sensorOk && !(sensorOk = initBmp())) { tempF = pressureHpa = NAN; return; }
  if (!bmp.takeForcedMeasurement()) {
    logLine("BMP280 read failed");
    sensorOk = false;
    tempF = pressureHpa = NAN;
    return;
  }
  tempF = bmp.readTemperature() * 9.0f / 5.0f + 32.0f + TEMP_OFFSET_F;   // sensor reports °C
  pressureHpa = bmp.readPressure() / 100.0f;
}

void readPot() {
  int raw = 0;
  for (int i = 0; i < 8; i++) raw += analogRead(POT_ADC);
  raw /= 8;
  potSmooth = potSmooth < 0 ? raw : potSmooth * 0.8f + raw * 0.2f;
  float t = TARGET_MIN_F + (TARGET_MAX_F - TARGET_MIN_F) * potSmooth / 4095.0f;
  targetF = roundf(t);              // 1 degree steps
}

// ---- comfort rule ----
void updateComfort() {
  if (isnan(tempF)) return;
  float lo = targetF - COMFORT_HALF_BAND_F, hi = targetF + COMFORT_HALF_BAND_F;
  Comfort next = comfort;
  if (tempF > hi) next = HOT;
  else if (tempF < lo) next = COLD;
  else if ((comfort == HOT && tempF < hi - HYSTERESIS_F) ||
           (comfort == COLD && tempF > lo + HYSTERESIS_F)) next = COMFY;
  if (next != comfort) {
    logLine("comfort %s -> %s (%.2f F, target %.1f F)", COMFORT_NAMES[comfort], COMFORT_NAMES[next], tempF, targetF);
    comfort = next;
    outOfBandSince = millis();
  }
  bool alertNow = comfort != COMFY && millis() - outOfBandSince >= ALERT_AFTER_MS;
  if (alertNow != alertActive) {
    alertActive = alertNow;
    if (alertNow) { lastBeepMs = 0; snoozeActive = false; }
    publishEvent(alertNow ? "alert_on" : "alert_off",
                 String(",\"comfort\":\"") + COMFORT_NAMES[comfort] + "\",\"t_in_f\":" + jsonNum(tempF, 2));
  }
}

float histAgo(const float* h, int n) {
  if (n >= hCount) return NAN;
  return h[(hHead - 1 - n + HIST) % HIST];
}

void updateRapidChange() {
  bool rapid = fabsf(tempF - histAgo(tHist, RAPID_TEMP_WINDOW)) >= RAPID_TEMP_F ||
               fabsf(pressureHpa - histAgo(pHist, RAPID_PRESSURE_WINDOW)) >= RAPID_PRESSURE_HPA;
  if (rapid && !rapidChange) {
    tone(BUZZER, 3000, 300);
    publishEvent("rapid_change", String(",\"t_in_f\":") + jsonNum(tempF, 2) + ",\"p_hpa\":" + jsonNum(pressureHpa, 2));
  }
  rapidChange = rapid;
}

// ---- one sample per minute: history + queue for upload ----
void enqueue(const Reading& r) {
  if (qCount == QUEUE_CAPACITY) {   // full: drop the oldest and count it
    qHead = (qHead + 1) % QUEUE_CAPACITY;
    qCount--;
    dropped++;
  }
  queue_[(qHead + qCount) % QUEUE_CAPACITY] = r;
  qCount++;
}

void recordSample() {
  Reading r;
  r.seq = ++seq;
  r.upS = millis() / 1000;
  r.ts = timeValid() ? time(nullptr) : 0;
  r.valid = sensorOk && !isnan(tempF);
  r.t = tempF;
  r.p = pressureHpa;
  r.target = targetF;
  r.comfort = comfort;
  r.alert = alertActive;
  if (r.valid) {
    tHist[hHead] = tempF;
    pHist[hHead] = pressureHpa;
    hHead = (hHead + 1) % HIST;
    if (hCount < HIST) hCount++;
    updateRapidChange();
  }
  enqueue(r);
  logLine("sample #%u: %.2f F, %.2f hPa, target %.1f F, %s%s (queue %d)", r.seq, r.t, r.p, r.target,
          COMFORT_NAMES[comfort], alertActive ? " ALERT" : "", qCount);
}

String telemetryBody(const Reading& r) {
  char buf[360];
  snprintf(buf, sizeof buf,
           "{\"dev\":\"%s\",\"boot\":%u,\"seq\":%u,\"ts\":%ld,\"up\":%u,\"t_in_f\":%s,\"p_hpa\":%s,"
           "\"target_f\":%.1f,\"comfort\":\"%s\",\"alert\":%s,\"sensor_ok\":%s,"
           "\"rssi\":%d,\"heap\":%u,\"q\":%d,\"drop\":%u,\"wifi_resets\":%u}",
           DEVICE_ID, bootCount, r.seq, r.ts, r.upS, jsonNum(r.valid ? r.t : NAN, 2).c_str(),
           jsonNum(r.valid ? r.p : NAN, 2).c_str(), r.target, COMFORT_NAMES[r.comfort],
           r.alert ? "true" : "false", r.valid ? "true" : "false", WiFi.RSSI(), ESP.getFreeHeap(),
           qCount - 1, dropped, wifiStackResets);
  return buf;
}

void drainQueue() {
  for (int sent = 0; sent < 5 && qCount > 0 && mqtt.connected(); sent++) {
    if (!mqtt.publish(topicTelemetry.c_str(), signedMessage(telemetryBody(queue_[qHead])).c_str())) {
      logLine("publish failed, will retry");
      return;
    }
    qHead = (qHead + 1) % QUEUE_CAPACITY;
    qCount--;
  }
}

// ---- connectivity ----
void maintainWifi() {
  static bool wasUp = false;
  static uint32_t lastStackReset = 0;
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !wasUp) {
    lastWifiOutageS = wifiDownSince ? (millis() - wifiDownSince) / 1000 : 0;
    logLine("Wi-Fi up: %s, RSSI %d (outage %us)", WiFi.localIP().toString().c_str(), WiFi.RSSI(), lastWifiOutageS);
    wifiDownSince = 0;
  }
  if (!up && wifiDownSince == 0) {
    wifiDownSince = millis();
    if (wasUp) logLine("Wi-Fi lost");
  }
  // auto-reconnect handles short drops; restart the Wi-Fi stack if it stays stuck.
  // (A full reboot would lose the RAM queue, so the watchdog is only for real hangs.)
  if (!up && millis() - wifiDownSince > WIFI_STACK_RESET_MS && millis() - lastStackReset > WIFI_STACK_RESET_MS) {
    logLine("Wi-Fi down %us, restarting Wi-Fi stack", (millis() - wifiDownSince) / 1000);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(200);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    lastStackReset = millis();
    wifiStackResets++;
  }
  wasUp = up;
}

void maintainMqtt() {
  static uint32_t lastTry = 0, backoff = 2000;
  static bool wasConnected = false;
  if (mqtt.connected()) { wasConnected = true; return; }
  if (wasConnected) {
    wasConnected = false;
    mqttDownSince = millis();
    logLine("MQTT disconnected (state %d)", mqtt.state());
  }
  if (WiFi.status() != WL_CONNECTED) return;
  if (MQTT_USE_TLS && !timeValid() && millis() < 60000) return;  // give NTP a moment first
  if (lastTry != 0 && millis() - lastTry < backoff) return;
  lastTry = millis();

  String will = signedMessage(String("{\"dev\":\"" DEVICE_ID "\",\"online\":false,\"boot\":") + bootCount + "}");
  esp_task_wdt_reset();
  if (mqtt.connect(DEVICE_ID, MQTT_USER, MQTT_PASS, topicStatus.c_str(), 1, true, will.c_str())) {
    backoff = 2000;
    wasConnected = true;
    uint32_t offlineS = (millis() - mqttDownSince) / 1000;
    logLine("MQTT connected to %s:%d", MQTT_HOST, MQTT_PORT);
    mqtt.subscribe(topicDownlink.c_str(), 1);
    String online = String("{\"dev\":\"" DEVICE_ID "\",\"online\":true,\"boot\":") + bootCount + "}";
    mqtt.publish(topicStatus.c_str(), signedMessage(online).c_str(), true);
    if (!bootEventSent) {
      bootEventSent = true;
      publishEvent("boot", String(",\"reason\":\"") + resetReason + "\"");
    }
    publishEvent("mqtt_connected", String(",\"offline_s\":") + offlineS + ",\"wifi_outage_s\":" +
                 lastWifiOutageS + ",\"queued\":" + qCount + ",\"dropped\":" + dropped);
  } else {
    lastMqttState = mqtt.state();
    backoff = min<uint32_t>(backoff * 2, 60000);
    logLine("MQTT connect failed (state %d), retry in %us", lastMqttState, backoff / 1000);
  }
}

// ---- buttons, LEDs, buzzer ----
bool buttonPressed(int pin, bool& last, uint32_t& lastChange) {
  bool down = digitalRead(pin) == LOW;
  if (down == last || millis() - lastChange < 50) return false;
  last = down;
  lastChange = millis();
  return down;
}

void handleButtons() {
  static bool b1 = false, b2 = false;
  static uint32_t t1 = 0, t2 = 0;
  if (buttonPressed(BUTTON_1, b1, t1) && alertActive) {   // snooze the buzzer, LEDs stay red
    snoozeActive = true;
    snoozeStart = millis();
    tone(BUZZER, 600, 80);
    publishEvent("snooze");
  }
  if (buttonPressed(BUTTON_2, b2, t2)) page = (page + 1) % 2;
}

void updateOutputs() {
  if (!sensorOk) {                  // sensor fault: blink yellow only
    bool on = (millis() / 500) % 2;
    digitalWrite(LED_RED, LOW); digitalWrite(LED_GREEN, LOW); digitalWrite(LED_YELLOW, on);
    return;
  }
  bool red = alertActive || rapidChange;
  digitalWrite(LED_RED, red);
  digitalWrite(LED_YELLOW, !red && comfort != COMFY);
  digitalWrite(LED_GREEN, !red && comfort == COMFY);

  if (snoozeActive && millis() - snoozeStart >= SNOOZE_MS) snoozeActive = false;
  if (alertActive && !snoozeActive && (lastBeepMs == 0 || millis() - lastBeepMs >= ALERT_REPEAT_MS)) {
    tone(BUZZER, comfort == HOT ? 2000 : 800, 400);
    lastBeepMs = millis();
  }
}

// ---- display ----
enum Mood { MOOD_COMFY, MOOD_HOT, MOOD_COLD, MOOD_ALARMED, MOOD_UNKNOWN };

void drawFace(Mood mood, bool blink) {
  const int cx = 32, ey = 22, lx = 19, rx = 45, my = 46;
  // eyes
  if (mood == MOOD_ALARMED) {
    for (int x : {lx, rx}) { oled.drawCircle(x, ey, 7, SSD1306_WHITE); oled.fillCircle(x, ey, 2, SSD1306_WHITE); }
  } else if (blink || mood == MOOD_UNKNOWN) {
    for (int x : {lx, rx}) oled.drawFastHLine(x - 5, ey, 11, SSD1306_WHITE);
  } else if (mood == MOOD_HOT) {     // droopy half-closed eyes
    for (int x : {lx, rx}) { oled.fillCircle(x, ey, 5, SSD1306_WHITE); oled.fillRect(x - 6, ey - 6, 13, 6, SSD1306_BLACK); }
  } else {
    int r = mood == MOOD_COLD ? 3 : 5;
    for (int x : {lx, rx}) oled.fillCircle(x, ey, r, SSD1306_WHITE);
  }
  // mouth
  switch (mood) {
    case MOOD_COMFY:                 // smile
      for (int x = -12; x <= 12; x++) {
        int y = my - 4 + (144 - x * x) / 36;
        oled.drawPixel(cx + x, y, SSD1306_WHITE);
        oled.drawPixel(cx + x, y + 1, SSD1306_WHITE);
      }
      break;
    case MOOD_HOT:                   // wavy mouth + sweat drop
      for (int x = -12; x < 12; x += 4) oled.drawLine(cx + x, my, cx + x + 2, my + 2, SSD1306_WHITE), oled.drawLine(cx + x + 2, my + 2, cx + x + 4, my, SSD1306_WHITE);
      oled.fillTriangle(53, 12, 59, 12, 56, 5, SSD1306_WHITE);
      oled.fillCircle(56, 13, 3, SSD1306_WHITE);
      break;
    case MOOD_COLD: {                // chattering teeth + shiver lines
      oled.drawRect(cx - 12, my - 3, 25, 8, SSD1306_WHITE);
      for (int x = -8; x <= 8; x += 4) oled.drawFastVLine(cx + x, my - 3, 8, SSD1306_WHITE);
      int jitter = (millis() / 150) % 2;
      oled.drawFastVLine(3 + jitter, 15, 14, SSD1306_WHITE);
      oled.drawFastVLine(60 - jitter, 15, 14, SSD1306_WHITE);
      break;
    }
    case MOOD_ALARMED:
      oled.drawCircle(cx, my + 2, 6, SSD1306_WHITE);
      break;
    default:
      oled.drawFastHLine(cx - 8, my, 17, SSD1306_WHITE);
  }
}

void drawScreen() {
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  bool outdoorFresh = !isnan(outdoorF) && millis() - outdoorAtMs < OUTDOOR_STALE_MS;

  if (page == 0) {
    Mood mood = !sensorOk ? MOOD_UNKNOWN
              : rapidChange ? MOOD_ALARMED
              : comfort == HOT ? MOOD_HOT : comfort == COLD ? MOOD_COLD : MOOD_COMFY;
    bool blink = (millis() % 4000) < 150;
    drawFace(mood, blink);

    const int x = 66;
    oled.setCursor(x, 0);
    if (sensorOk) oled.printf("In %5.1fF", tempF); else oled.print("In  ERR");
    oled.setCursor(x, 10);
    if (outdoorFresh) oled.printf("Out%5.1fF", outdoorF); else oled.print("Out  --");
    oled.setCursor(x, 20); oled.printf("Set%5.1fF", targetF);
    oled.setCursor(x, 30);
    if (sensorOk) oled.printf("%6.1fhPa", pressureHpa);
    oled.setCursor(x, 42);
    oled.print(alertActive ? (snoozeActive ? "SNOOZED" : "ALERT!") : rapidChange ? "CHANGING" :
               comfort == HOT ? "TOO HOT" : comfort == COLD ? "TOO COLD" : "COMFY");
    oled.setCursor(x, 54);
    if (wxNote[0] && outdoorFresh) oled.printf("%.10s", wxNote);
    else oled.printf("W%c M%c Q%d", WiFi.status() == WL_CONNECTED ? '+' : '-', mqtt.connected() ? '+' : '-', qCount);
  } else {
    uint32_t up = millis() / 1000;
    oled.setCursor(0, 0);
    oled.println("HomeSense " DEVICE_ID);
    if (WiFi.status() == WL_CONNECTED) oled.printf("WiFi ok %ddBm\n%s\n", WiFi.RSSI(), WiFi.localIP().toString().c_str());
    else oled.printf("WiFi down %lus\n\n", wifiDownSince ? (millis() - wifiDownSince) / 1000 : 0);
    oled.printf("MQTT %s\n", mqtt.connected() ? "ok" : ("down rc=" + String(lastMqttState)).c_str());
    oled.printf("boot %u seq %u\n", bootCount, seq);
    oled.printf("queue %d drop %u\n", qCount, dropped);
    oled.printf("up %luh%02lum %s\n", up / 3600, (up / 60) % 60, timeValid() ? "NTP ok" : "no NTP");
    oled.printf("reset: %s", resetReason);
  }
  oled.display();
}

void setup() {
  Serial.begin(115200);
  delay(200);
  for (int pin : {LED_RED, LED_YELLOW, LED_GREEN}) pinMode(pin, OUTPUT);
  pinMode(BUTTON_1, INPUT_PULLUP);
  pinMode(BUTTON_2, INPUT_PULLUP);

  Preferences prefs;                // boot counter survives resets: (boot, seq) identifies every message
  prefs.begin("homesense", false);
  bootCount = prefs.getUInt("boot", 0) + 1;
  prefs.putUInt("boot", bootCount);
  prefs.end();
  resetReason = resetReasonName(esp_reset_reason());
  logLine("HomeSense %s boot #%u (reset: %s)", DEVICE_ID, bootCount, resetReason);

  SPI.begin();
  if (!oled.begin(SSD1306_SWITCHCAPVCC)) logLine("OLED init failed (check the 7 OLED wires)");
  oled.clearDisplay(); oled.setTextColor(SSD1306_WHITE); oled.setTextSize(2);
  oled.setCursor(0, 20); oled.print("HomeSense"); oled.display();

  Wire.begin(I2C_SDA, I2C_SCL);
  sensorOk = initBmp();
  logLine(sensorOk ? "BMP280 ok at 0x76" : "BMP280 not found at 0x76 (check I2C wiring)");

  String base = "homesense/" DEVICE_ID "/";
  topicTelemetry = base + "telemetry";
  topicStatus = base + "status";
  topicEvent = base + "event";
  topicDownlink = base + "downlink";

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");   // UTC; the dashboard converts to local time
#if MQTT_USE_TLS
  net.setCACert(MQTT_CA_CERT);
  net.setHandshakeTimeout(15);
#endif
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(10);
  mqttDownSince = millis();

  esp_task_wdt_init(WDT_TIMEOUT_S, true);
  esp_task_wdt_add(NULL);

  readPot();
  readSensor();
  updateComfort();
}

void loop() {
  static uint32_t lastSense = 0, lastDraw = 0;
  static uint32_t lastSample = millis() - PUBLISH_PERIOD_MS + 10000;   // first sample ~10 s after boot
  esp_task_wdt_reset();

  maintainWifi();
  maintainMqtt();
  mqtt.loop();
  handleButtons();

  uint32_t now = millis();
  if (now - lastSense >= SENSE_PERIOD_MS) {
    lastSense = now;
    readPot();
    readSensor();
    updateComfort();
  }
  if (now - lastSample >= PUBLISH_PERIOD_MS) {
    lastSample = now;
    recordSample();
  }
  drainQueue();
  updateOutputs();
  if (now - lastDraw >= 200) {
    lastDraw = now;
    drawScreen();
  }
  delay(10);
}
