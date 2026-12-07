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
#include "SetupPortal.h"
#include "SoundPreset.h"

namespace {
constexpr int64_t ConfigIntervalMs = 4000;
constexpr int64_t HeartbeatIntervalMs = 20000;
constexpr int64_t HeartbeatRetryMs = 1000;
constexpr int64_t WiFiRetryMs = 10000;
constexpr int64_t DetectionRetryMs = 5000;
constexpr int64_t EarliestUnixSeconds = 1577836800;
constexpr uint16_t HttpTimeoutMs = 1500;
constexpr unsigned DetectionQueueCapacity = 32;
// Without a connection for this long after boot, the setup portal opens so the
// board can be moved to a new network from a phone.
constexpr int64_t SetupPortalAfterMs = 60000;
constexpr int64_t SetupButtonHoldMs = 3000;
constexpr uint8_t SetupButtonPin = 0;

constexpr uint32_t LedEnabled = 1 << 0;
constexpr uint32_t BuzzerEnabled = 1 << 1;
constexpr uint32_t AllActuatorsEnabled = LedEnabled | BuzzerEnabled;
constexpr uint32_t WiFiConnected = 1 << 2;
constexpr uint32_t ApiReachable = 1 << 3;
constexpr uint32_t ObstaclePresent = 1 << 4;
constexpr uint32_t ContinuousMode = 1 << 5;
// Stored inverted so settings saved before arming existed load as armed.
constexpr uint32_t Disarmed = 1 << 6;
constexpr uint32_t SoundShift = 8;
constexpr uint32_t SoundMask = 0x7 << SoundShift;
constexpr uint32_t StoredFlags = AllActuatorsEnabled | ContinuousMode | Disarmed | SoundMask;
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
  // Each dashboard arm command bumps the sequence; the loop applies the delay once.
  uint32_t armSequence;
  uint32_t armDelayS;
};

bool sameFilter(const SensorFilter& a, const SensorFilter& b) {
  return a.warmupMs == b.warmupMs && a.minActiveMs == b.minActiveMs &&
         a.minClearMs == b.minClearMs && a.cooldownMs == b.cooldownMs;
}

DetectionInput sensor(true, hardware::SensorFiltering);
bool sensorWarmupLogged = false;
Adafruit_SSD1306 display(hardware::OledWidth, hardware::OledHeight, &Wire, -1);
bool displayReady = false;
uint32_t lastDisplayState = UINT32_MAX;
AlarmState alarmState;

QueueHandle_t detections = nullptr;
NetworkSettings network;
std::atomic<bool> portalRequested{false};
std::atomic<uint32_t> connectionFlags{0};
Preferences preferences;
bool preferencesReady = false;
DeviceSettings savedSettings{AllActuatorsEnabled | ContinuousMode, 0};
DeviceSettings settings = savedSettings;
AlarmStatus alarmStatus{false, 0, false, 0};
SensorControl sensorControl{hardware::SensorFiltering, 0, 0};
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
  http.addHeader("Authorization", String("Bearer ") + network.token);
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
  if (!(config["armed"] | true)) {
    flags |= Disarmed;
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
  // new arm command, so an old command cannot cut the warm-up of a reboot.
  static int64_t armBaseline = -1;
  bool armRequested = false;
  if (config["arm_revision"].is<uint32_t>()) {
    const int64_t armRevision = config["arm_revision"].as<uint32_t>();
    armRequested = armBaseline >= 0 && armRevision != armBaseline;
    armBaseline = armRevision;
  }
  const uint32_t armDelayS = config["arm_delay_s"] | 0;
  portENTER_CRITICAL(&deviceStateLock);
  const SensorControl previousControl = sensorControl;
  sensorControl = {filter, previousControl.armSequence + (armRequested ? 1 : 0),
                   armRequested ? armDelayS : previousControl.armDelayS};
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
    Serial.printf("Config updated: %s, mode %s, revision %lu, LED %s, buzzer %s, sound %s\n",
                  flags & Disarmed ? "disarmed" : "armed",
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
  if (portalRequested) {
    runSetupPortal(network);
  }
  String baseUrl(network.apiUrl);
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
  WiFi.begin(network.ssid.c_str(), network.password.c_str());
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

  bool everConnected = false;
  for (;;) {
    const int64_t nowMs = monotonicMs();
    if (portalRequested || (!everConnected && nowMs >= SetupPortalAfterMs)) {
      Serial.println(portalRequested ? "Setup button held" : "No Wi-Fi connection after 60 s");
      runSetupPortal(network);
    }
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
      everConnected = true;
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
      constexpr SensorFilter defaults = hardware::SensorFiltering;
      char body[224];
      snprintf(body, sizeof(body),
               "{\"alarm_active\":%s,\"alarm_revision\":%lu,\"warmup_remaining_s\":%lu,"
               "\"sensor_defaults\":{\"warmup_s\":%lld,\"min_active_ms\":%lld,\"cooldown_s\":%lld}}",
               report.active ? "true" : "false", static_cast<unsigned long>(report.revision),
               static_cast<unsigned long>(report.warmupSeconds),
               static_cast<long long>(defaults.warmupMs / 1000),
               static_cast<long long>(defaults.minActiveMs),
               static_cast<long long>(defaults.cooldownMs / 1000));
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
  // Load the idle level before enabling the LED output.
  digitalWrite(hardware::LedPin, LOW);
  pinMode(hardware::LedPin, OUTPUT);
  // A passive buzzer has no oscillator, so it plays a PWM tone.
  ledcSetup(BuzzerChannel, 2000, 8);
  ledcAttachPin(hardware::BuzzerPin, BuzzerChannel);
  playTone(0);
  pinMode(hardware::SensorPin, INPUT_PULLDOWN);
  Serial.begin(115200);
  if (hardware::SensorFiltering.warmupMs > 0) {
    Serial.printf("Sensor warming up for %lld s\n",
                  static_cast<long long>(hardware::SensorFiltering.warmupMs / 1000));
  }

  preferencesReady = preferences.begin("wallace", false);
  if (preferencesReady) {
    uint32_t stored[] = {AllActuatorsEnabled | ContinuousMode, 0};
    if (preferences.getBytesLength("settings") == sizeof(stored) &&
        preferences.getBytes("settings", stored, sizeof(stored)) == sizeof(stored)) {
      savedSettings = {stored[0] & StoredFlags, stored[1]};
    } else {
      savedSettings.flags =
          (preferences.getUChar("actuators", AllActuatorsEnabled) & AllActuatorsEnabled) | ContinuousMode;
    }
    settings = savedSettings;
    alarmStatus.revision = savedSettings.revision;
  } else {
    Serial.println("Actuator settings storage unavailable");
  }

  setupDisplay();
  pinMode(SetupButtonPin, INPUT_PULLUP);
  network = loadNetworkSettings();
  if (network.ssid.isEmpty() || !network.apiUrl.startsWith("http://")) {
    Serial.println("No Wi-Fi settings; opening the setup portal");
    portalRequested = true;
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
  static uint32_t appliedArmSequence = 0;
  if (control.armSequence != appliedArmSequence) {
    appliedArmSequence = control.armSequence;
    sensor.armAfter(nowMs, control.armDelayS * 1000LL);
    sensorWarmupLogged = false;
    Serial.printf("Arming in %lu s\n", static_cast<unsigned long>(control.armDelayS));
  }
  const bool levelHigh = digitalRead(hardware::SensorPin) == HIGH;
  const bool detected = sensor.update(levelHigh, nowMs) && !(flags & Disarmed);
  if (!sensorWarmupLogged && !sensor.warmingUp(nowMs)) {
    sensorWarmupLogged = true;
    Serial.println("Sensor ready");
  }
  if (alarmState.update(nowMs, flags & ContinuousMode, config.revision,
                   !levelHigh, detected)) {
    Serial.println("Detection");
    if (detections != nullptr && xQueueSend(detections, &nowMs, 0) != pdTRUE) {
      Serial.println("Detection discarded: queue full");
    }
  }

  // Disarming silences an alarm at once, before the new revision arrives.
  const bool armed = !(flags & Disarmed);
  const bool alarmActive = armed && alarmState.active();
  const bool normalAlert = armed && alarmState.normalAlert(nowMs);
  const bool ledOn = (normalAlert || alarmActive) && (flags & LedEnabled);
  // A slow blink tells the person at the device that the setup portal is open.
  const bool setupBlink = setupPortalActive && (nowMs / 500) % 2 == 0;
  digitalWrite(hardware::LedPin, ledOn || setupBlink ? HIGH : LOW);

  static int64_t setupButtonSince = -1;
  if (digitalRead(SetupButtonPin) == LOW) {
    if (setupButtonSince < 0) {
      setupButtonSince = nowMs;
    } else if (nowMs - setupButtonSince >= SetupButtonHoldMs && !portalRequested) {
      portalRequested = true;
    }
  } else {
    setupButtonSince = -1;
  }
  const bool sounding = (alarmActive || normalAlert) && (flags & BuzzerEnabled);
  playTone(sounding ? soundFrequency(soundOf(flags), alarmState.alertElapsed(nowMs)) : 0);
  portENTER_CRITICAL(&deviceStateLock);
  alarmStatus = {alarmActive, config.revision, sensor.warmingUp(nowMs),
                 static_cast<uint32_t>((sensor.warmupRemainingMs(nowMs) + 999) / 1000)};
  portEXIT_CRITICAL(&deviceStateLock);
  updateDisplay(flags | connectionFlags.load() | (sensor.active() ? ObstaclePresent : 0));
  delay(5);
}
