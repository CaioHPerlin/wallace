#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_timer.h>
#include <sys/time.h>

#include <atomic>

#include "AlarmState.h"
#include "DetectionClock.h"
#include "DetectionInput.h"
#include "HardwareConfig.h"
#include "SoundPreset.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

namespace {
constexpr int64_t ConfigIntervalMs = 4000;
constexpr int64_t HeartbeatIntervalMs = 20000;
constexpr int64_t HeartbeatRetryMs = 1000;
constexpr int64_t WiFiRetryMs = 10000;
constexpr int64_t DetectionRetryMs = 5000;
constexpr int64_t EarliestUnixSeconds = 1577836800;
constexpr uint16_t HttpTimeoutMs = 1500;
constexpr unsigned DetectionQueueCapacity = 32;

constexpr uint8_t BuzzerMode = !hardware::BuzzerActiveHigh && hardware::BuzzerOpenDrain
                                   ? OUTPUT_OPEN_DRAIN
                                   : OUTPUT;

constexpr uint32_t LedEnabled = 1 << 0;
constexpr uint32_t BuzzerEnabled = 1 << 1;
constexpr uint32_t AllActuatorsEnabled = LedEnabled | BuzzerEnabled;
constexpr uint32_t WiFiConnected = 1 << 2;
constexpr uint32_t ApiReachable = 1 << 3;
constexpr uint32_t ObstaclePresent = 1 << 4;
constexpr uint32_t ContinuousMode = 1 << 5;
constexpr uint32_t SoundShift = 8;
constexpr uint32_t SoundMask = 0x7 << SoundShift;
constexpr uint32_t StoredFlags = AllActuatorsEnabled | ContinuousMode | SoundMask;
constexpr uint8_t BuzzerChannel = 0;

struct DeviceSettings {
  uint32_t flags;
  uint32_t revision;
};

struct AlarmStatus {
  bool active;
  uint32_t revision;
  bool warmingUp;
  uint32_t warmupSeconds;

  // The countdown is excluded so it does not trigger a heartbeat every second.
  bool operator!=(const AlarmStatus& other) const {
    return active != other.active || revision != other.revision || warmingUp != other.warmingUp;
  }
};

// Sensor timing from the dashboard; unset values keep the board defaults.
struct SensorControl {
  SensorFilter filter;
  bool skipWarmup;
};

bool sameFilter(const SensorFilter& a, const SensorFilter& b) {
  return a.warmupMs == b.warmupMs && a.minActiveMs == b.minActiveMs &&
         a.minClearMs == b.minClearMs && a.cooldownMs == b.cooldownMs;
}

DetectionInput sensor(hardware::SensorActiveHigh, hardware::SensorFiltering);
bool sensorWarmupLogged = false;
Adafruit_SSD1306 display(hardware::OledWidth, hardware::OledHeight, &Wire, -1);
bool displayReady = false;
uint32_t lastDisplayState = UINT32_MAX;
AlarmState alarmState;

QueueHandle_t detections = nullptr;
std::atomic<uint32_t> connectionFlags{0};
Preferences preferences;
bool preferencesReady = false;
DeviceSettings savedSettings{AllActuatorsEnabled, 0};
DeviceSettings settings = savedSettings;
AlarmStatus alarmStatus{false, 0, false, 0};
SensorControl sensorControl{hardware::SensorFiltering, false};
portMUX_TYPE deviceStateLock = portMUX_INITIALIZER_UNLOCKED;

DeviceSettings readSettings() {
  portENTER_CRITICAL(&deviceStateLock);
  const DeviceSettings value = settings;
  portEXIT_CRITICAL(&deviceStateLock);
  return value;
}

AlarmStatus readAlarmStatus() {
  portENTER_CRITICAL(&deviceStateLock);
  const AlarmStatus value = alarmStatus;
  portEXIT_CRITICAL(&deviceStateLock);
  return value;
}

void setActuator(uint8_t pin, bool activeHigh, bool on) {
  digitalWrite(pin, on == activeHigh ? HIGH : LOW);
}

Sound soundOf(uint32_t flags) {
  const auto index = static_cast<uint8_t>((flags & SoundMask) >> SoundShift);
  return index < SoundCount ? static_cast<Sound>(index) : Sound::Beep;
}

void playTone(uint16_t frequency) {
  static uint16_t current = UINT16_MAX;
  if (frequency != current) {
    ledcWriteTone(BuzzerChannel, frequency);
    current = frequency;
  }
}

int64_t monotonicMs() {
  return esp_timer_get_time() / 1000;
}

void refreshSntpClock(DetectionClock& clock) {
  struct timeval now {};
  if (gettimeofday(&now, nullptr) == 0 && now.tv_sec >= EarliestUnixSeconds) {
    clock.synchronize(static_cast<int64_t>(now.tv_sec) * 1000 + now.tv_usec / 1000,
                      monotonicMs());
  }
}

int apiRequest(const String& url, const char* body, String* response, DetectionClock& clock) {
  WiFiClient connection;
  HTTPClient http;
  if (!http.begin(connection, url)) {
    return 0;
  }
  const char* headers[] = {"Date"};
  http.collectHeaders(headers, 1);
  http.setConnectTimeout(HttpTimeoutMs);
  http.setTimeout(HttpTimeoutMs);
  http.setReuse(false);
  http.addHeader("Authorization", String("Bearer ") + ApiToken);
  if (body != nullptr && body[0] != '\0') {
    http.addHeader("Content-Type", "application/json");
  }

  const int status = body == nullptr ? http.GET() : http.POST(body);
  if (status >= 200 && status < 300 && !clock.ready()) {
    const int64_t date = parseHttpDate(http.header("Date").c_str());
    if (date >= EarliestUnixSeconds) {
      clock.synchronize(date * 1000, monotonicMs());
    }
  }
  if (status == HTTP_CODE_OK && response != nullptr) {
    *response = http.getString();
  }
  http.end();
  return status;
}

void applyDeviceConfig(const String& response) {
  JsonDocument config;
  if (deserializeJson(config, response) || !config["led_enabled"].is<bool>() ||
      !config["buzzer_enabled"].is<bool>()) {
    Serial.println("Invalid actuator config");
    return;
  }

  const bool legacy = config["mode"].isNull() && config["alarm_revision"].isNull();
  const char* mode = config["mode"] | "";
  const bool continuous = strcmp(mode, "continuous") == 0;
  if (!legacy && ((!continuous && strcmp(mode, "normal") != 0) ||
                  !config["alarm_revision"].is<uint32_t>())) {
    Serial.println("Invalid alarm config");
    return;
  }

  Sound sound = Sound::Beep;
  parseSound(config["sound"] | "beep", sound);
  uint32_t flags = (continuous ? ContinuousMode : 0) | static_cast<uint32_t>(sound) << SoundShift;
  if (config["led_enabled"].as<bool>()) {
    flags |= LedEnabled;
  }
  if (config["buzzer_enabled"].as<bool>()) {
    flags |= BuzzerEnabled;
  }
  const auto revision = legacy ? 0 : config["alarm_revision"].as<uint32_t>();

  SensorFilter filter = hardware::SensorFiltering;
  if (config["warmup_s"].is<uint32_t>()) {
    filter.warmupMs = config["warmup_s"].as<uint32_t>() * 1000LL;
  }
  if (config["min_active_ms"].is<uint32_t>()) {
    filter.minActiveMs = config["min_active_ms"].as<uint32_t>();
  }
  if (config["cooldown_s"].is<uint32_t>()) {
    filter.cooldownMs = config["cooldown_s"].as<uint32_t>() * 1000LL;
  }
  // The first revision seen after boot is the baseline; a later change is a
  // new skip request, so an old request cannot skip the warm-up of a reboot.
  static int64_t skipBaseline = -1;
  bool skipRequested = false;
  if (config["warmup_skip_revision"].is<uint32_t>()) {
    const int64_t skipRevision = config["warmup_skip_revision"].as<uint32_t>();
    if (skipBaseline < 0) {
      skipBaseline = skipRevision;
    } else {
      skipRequested = skipRevision != skipBaseline;
    }
  }
  portENTER_CRITICAL(&deviceStateLock);
  const SensorControl previousControl = sensorControl;
  sensorControl = {filter, previousControl.skipWarmup || skipRequested};
  portEXIT_CRITICAL(&deviceStateLock);
  if (!sameFilter(previousControl.filter, filter)) {
    Serial.printf("Sensor timing: warm-up %lld s, minimum active %lld ms, cooldown %lld s\n",
                  static_cast<long long>(filter.warmupMs / 1000),
                  static_cast<long long>(filter.minActiveMs),
                  static_cast<long long>(filter.cooldownMs / 1000));
  }

  const DeviceSettings next{flags, revision};
  const DeviceSettings previous = readSettings();
  portENTER_CRITICAL(&deviceStateLock);
  settings = next;
  portEXIT_CRITICAL(&deviceStateLock);
  if (previous.flags != flags || previous.revision != revision) {
    Serial.printf("Config updated: mode %s, revision %lu, LED %s, buzzer %s, sound %s\n",
                  continuous ? "continuous" : "normal", static_cast<unsigned long>(revision),
                  flags & LedEnabled ? "on" : "off", flags & BuzzerEnabled ? "on" : "off",
                  soundName(sound));
  }
  if (preferencesReady && (savedSettings.flags != flags || savedSettings.revision != revision)) {
    const uint32_t stored[] = {flags, revision};
    if (preferences.putBytes("settings", stored, sizeof(stored)) == sizeof(stored)) {
      savedSettings = next;
    } else {
      Serial.println("Could not save device config");
    }
  }
}

void recordRequestStatus(const char* operation, int status, bool success) {
  connectionFlags.store(success ? WiFiConnected | ApiReachable : WiFiConnected);
  if (!success) {
    Serial.printf("%s failed (%d)\n", operation, status);
  }
}

void networkTask(void*) {
  String baseUrl(ApiBaseUrl);
  while (baseUrl.endsWith("/")) {
    baseUrl.remove(baseUrl.length() - 1);
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
    Serial.printf("Wi-Fi station disconnected (reason %u)\n",
                  static_cast<unsigned>(info.wifi_sta_disconnected.reason));
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.begin(WifiSsid, WifiPassword);
  const String deviceId = WiFi.macAddress();
  const String deviceUrl = baseUrl + "/api/devices/" + deviceId;
  const String configUrl = deviceUrl + "/config";
  const String heartbeatUrl = deviceUrl + "/heartbeat";
  const String detectionUrl = deviceUrl + "/detections";
  Serial.printf("Device ID: %s\n", deviceId.c_str());

  DetectionClock clock;
  bool wasConnected = false;
  bool sntpStarted = false;
  int64_t nextWiFiAttempt = monotonicMs() + WiFiRetryMs;
  int64_t nextHeartbeat = 0;
  int64_t nextConfigPoll = 0;
  int64_t nextDetectionAttempt = 0;
  int64_t pendingTimestamp = 0;
  int64_t nextHeartbeatAttempt = 0;
  AlarmStatus lastReported{false, 0, false, 0};
  AlarmReports reports;

  for (;;) {
    const int64_t nowMs = monotonicMs();
    if (WiFi.status() != WL_CONNECTED) {
      reports.reset();
      if (wasConnected) {
        Serial.println("Wi-Fi disconnected");
        connectionFlags.store(0);
        wasConnected = false;
        nextWiFiAttempt = nowMs;
      }
      if (nowMs >= nextWiFiAttempt) {
        WiFi.reconnect();
        nextWiFiAttempt = nowMs + WiFiRetryMs;
      }
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    if (!wasConnected) {
      connectionFlags.store(WiFiConnected);
      Serial.printf("Wi-Fi connected: %s\n", WiFi.localIP().toString().c_str());
      if (!sntpStarted) {
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        sntpStarted = true;
      }
      wasConnected = true;
      nextHeartbeat = nowMs;
      nextHeartbeatAttempt = nowMs;
      nextConfigPoll = nowMs;
      nextDetectionAttempt = nowMs;
    }

    const int64_t configNow = monotonicMs();
    if (configNow >= nextConfigPoll) {
      nextConfigPoll = configNow + ConfigIntervalMs;
      String response;
      const int status = apiRequest(configUrl, nullptr, &response, clock);
      recordRequestStatus("Config poll", status, status == HTTP_CODE_OK);
      if (status == HTTP_CODE_OK) {
        applyDeviceConfig(response);
      }
    }

    const AlarmStatus report = readAlarmStatus();
    const int64_t heartbeatNow = monotonicMs();
    if (heartbeatNow >= nextHeartbeatAttempt && (heartbeatNow >= nextHeartbeat || report != lastReported)) {
      char body[112];
      snprintf(body, sizeof(body),
               "{\"alarm_active\":%s,\"alarm_revision\":%lu,\"warmup_remaining_s\":%lu}",
               report.active ? "true" : "false", static_cast<unsigned long>(report.revision),
               static_cast<unsigned long>(report.warmupSeconds));
      const int status = apiRequest(heartbeatUrl, body, nullptr, clock);
      recordRequestStatus("Heartbeat", status, status == HTTP_CODE_OK);
      if (status == HTTP_CODE_OK) {
        lastReported = report;
        nextHeartbeat = heartbeatNow + HeartbeatIntervalMs;
      }
      nextHeartbeatAttempt = monotonicMs() + (status == HTTP_CODE_OK ? 0 : HeartbeatRetryMs);
    }

    refreshSntpClock(clock);
    int64_t detectedAtMs;
    if (clock.ready() && monotonicMs() >= nextDetectionAttempt &&
        xQueuePeek(detections, &detectedAtMs, 0) == pdTRUE) {
      // Keep the same timestamp if an HTTP failure requires retrying this event.
      if (pendingTimestamp == 0) {
        pendingTimestamp = clock.timestampAt(detectedAtMs);
      }
      char body[40];
      snprintf(body, sizeof(body), "{\"ts\":%lld}", static_cast<long long>(pendingTimestamp));
      const int status = apiRequest(detectionUrl, body, nullptr, clock);
      recordRequestStatus("Detection upload", status, status == HTTP_CODE_CREATED);
      if (status == HTTP_CODE_CREATED || status == HTTP_CODE_BAD_REQUEST) {
        xQueueReceive(detections, &detectedAtMs, 0);
        if (status == HTTP_CODE_CREATED) {
          Serial.printf("Detection recorded: %lld\n", static_cast<long long>(pendingTimestamp));
        } else {
          Serial.println("Detection discarded after API rejected the payload");
        }
        pendingTimestamp = 0;
      } else {
        nextDetectionAttempt = monotonicMs() + DetectionRetryMs;
      }
    }
    const auto current = readAlarmStatus();
    const auto config = readSettings();
    const int64_t reportAt = monotonicMs();
    const bool reporting = current.active && (config.flags & ContinuousMode) && current.revision == config.revision;
    if (reports.due(reportAt, reporting, current.revision) && clock.ready()) {
      char body[80];
      snprintf(body, sizeof(body), "{\"ts\":%lld,\"kind\":\"alarm_active\"}",
               static_cast<long long>(clock.timestampAt(reportAt)));
      const int status = apiRequest(detectionUrl, body, nullptr, clock);
      recordRequestStatus("Alarm update", status, status == HTTP_CODE_CREATED);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void setupDisplay() {
  if (!Wire.begin(hardware::OledSda, hardware::OledScl)) {
    Serial.println("OLED bus unavailable");
    return;
  }
  Wire.setTimeOut(20);
  constexpr uint8_t addresses[] = {0x3C, 0x3D};
  for (uint8_t address : addresses) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0 && display.begin(SSD1306_SWITCHCAPVCC, address, false, false)) {
      display.setTextSize(1);
      display.setTextColor(SSD1306_WHITE);
      displayReady = true;
      return;
    }
  }
  Serial.println("OLED unavailable");
}

void updateDisplay(uint32_t state) {
  if (!displayReady || state == lastDisplayState) {
    return;
  }
  lastDisplayState = state;
  constexpr int rowHeight = hardware::OledHeight / 4;
  display.clearDisplay();
  display.setCursor(0, 0);
  display.print("WallAce");
  display.setCursor(0, rowHeight);
  display.printf("WiFi: %s  API: %s", state & WiFiConnected ? "OK" : "OFF",
                 state & ApiReachable ? "OK" : "OFF");
  display.setCursor(0, rowHeight * 2);
  display.print(state & ObstaclePresent ? "Sensor: DETECTED" : "Sensor: CLEAR");
  display.setCursor(0, rowHeight * 3);
  display.printf("LED: %s  Buzz: %s", state & LedEnabled ? "ON" : "OFF",
                 state & BuzzerEnabled ? "ON" : "OFF");
  display.display();
}
}  // namespace

void setup() {
  // Load the idle levels before enabling either output.
  setActuator(hardware::LedPin, hardware::LedActiveHigh, false);
  pinMode(hardware::LedPin, OUTPUT);
  if (hardware::BuzzerPassive) {
    ledcSetup(BuzzerChannel, 2000, 8);
    ledcAttachPin(hardware::BuzzerPin, BuzzerChannel);
    playTone(0);
  } else {
    setActuator(hardware::BuzzerPin, hardware::BuzzerActiveHigh, false);
    pinMode(hardware::BuzzerPin, BuzzerMode);
  }
  pinMode(hardware::SensorPin, hardware::SensorActiveHigh ? INPUT_PULLDOWN : INPUT_PULLUP);
  Serial.begin(115200);
  if (hardware::SensorFiltering.warmupMs > 0) {
    Serial.printf("Sensor warming up for %lld s\n",
                  static_cast<long long>(hardware::SensorFiltering.warmupMs / 1000));
  }

  preferencesReady = preferences.begin("wallace", false);
  if (preferencesReady) {
    uint32_t stored[] = {AllActuatorsEnabled, 0};
    if (preferences.getBytesLength("settings") == sizeof(stored) &&
        preferences.getBytes("settings", stored, sizeof(stored)) == sizeof(stored)) {
      savedSettings = {stored[0] & StoredFlags, stored[1]};
    } else {
      savedSettings.flags = preferences.getUChar("actuators", AllActuatorsEnabled) & AllActuatorsEnabled;
    }
    settings = savedSettings;
    alarmStatus.revision = savedSettings.revision;
  } else {
    Serial.println("Actuator settings storage unavailable");
  }

  setupDisplay();
  if (WifiSsid[0] == '\0' || ApiToken[0] == '\0' || !String(ApiBaseUrl).startsWith("http://")) {
    Serial.println("Set Wi-Fi and HTTP API settings in wallace/secrets.h");
    return;
  }
  detections = xQueueCreate(DetectionQueueCapacity, sizeof(int64_t));
  if (detections == nullptr ||
      xTaskCreate(networkTask, "wallace-network", 8192, nullptr, 1, nullptr) != pdPASS) {
    Serial.println("Could not start the network task");
  }
}

void loop() {
  const int64_t nowMs = monotonicMs();
  const DeviceSettings config = readSettings();
  const uint32_t flags = config.flags;
  portENTER_CRITICAL(&deviceStateLock);
  const SensorControl control = sensorControl;
  portEXIT_CRITICAL(&deviceStateLock);
  static SensorFilter appliedFilter = hardware::SensorFiltering;
  if (!sameFilter(control.filter, appliedFilter)) {
    sensor.setFilter(control.filter);
    appliedFilter = control.filter;
  }
  if (control.skipWarmup && sensor.warmingUp(nowMs)) {
    sensor.skipWarmup();
    Serial.println("Warm-up skipped");
  }
  const bool levelHigh = digitalRead(hardware::SensorPin) == HIGH;
  const bool detected = sensor.update(levelHigh, nowMs);
  if (!sensorWarmupLogged && !sensor.warmingUp(nowMs)) {
    sensorWarmupLogged = true;
    if (appliedFilter.warmupMs > 0) {
      Serial.println("Sensor ready");
    }
  }
  if (alarmState.update(nowMs, flags & ContinuousMode, config.revision,
                   levelHigh != hardware::SensorActiveHigh, detected)) {
    Serial.println("Detection");
    if (detections != nullptr && xQueueSend(detections, &nowMs, 0) != pdTRUE) {
      Serial.println("Detection discarded: queue full");
    }
  }

  const bool normalAlert = alarmState.normalAlert(nowMs);
  const bool ledOn = (normalAlert || alarmState.active()) && (flags & LedEnabled);
  const bool buzzerOn = alarmState.buzzerPulse(nowMs) || (normalAlert && (flags & BuzzerEnabled));
  setActuator(hardware::LedPin, hardware::LedActiveHigh, ledOn);
  if (hardware::BuzzerPassive) {
    const bool sounding = alarmState.active() || (normalAlert && (flags & BuzzerEnabled));
    playTone(sounding ? soundFrequency(soundOf(flags), alarmState.alertElapsed(nowMs)) : 0);
  } else {
    setActuator(hardware::BuzzerPin, hardware::BuzzerActiveHigh, buzzerOn);
  }
  portENTER_CRITICAL(&deviceStateLock);
  alarmStatus = {alarmState.active(), config.revision, sensor.warmingUp(nowMs),
                 static_cast<uint32_t>((sensor.warmupRemainingMs(nowMs) + 999) / 1000)};
  portEXIT_CRITICAL(&deviceStateLock);
  updateDisplay(flags | connectionFlags.load() | (sensor.active() ? ObstaclePresent : 0));
  delay(5);
}
