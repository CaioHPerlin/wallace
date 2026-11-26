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

#include "DetectionClock.h"
#include "DetectionInput.h"
#include "HardwareConfig.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

namespace {
constexpr int64_t AlertDurationMs = 1000;
constexpr int64_t ConfigIntervalMs = 4000;
constexpr int64_t HeartbeatIntervalMs = 20000;
constexpr int64_t WiFiRetryMs = 10000;
constexpr int64_t DetectionRetryMs = 5000;
constexpr int64_t EarliestUnixSeconds = 1577836800;
constexpr uint16_t HttpTimeoutMs = 1500;
constexpr unsigned DetectionQueueCapacity = 32;

constexpr uint32_t LedEnabled = 1 << 0;
constexpr uint32_t BuzzerEnabled = 1 << 1;
constexpr uint32_t AllActuatorsEnabled = LedEnabled | BuzzerEnabled;
constexpr uint32_t WiFiConnected = 1 << 2;
constexpr uint32_t ApiReachable = 1 << 3;
constexpr uint32_t ObstaclePresent = 1 << 4;

DetectionInput sensor(hardware::SensorActiveHigh);
Adafruit_SSD1306 display(hardware::OledWidth, hardware::OledHeight, &Wire, -1);
bool displayReady = false;
uint32_t lastDisplayState = UINT32_MAX;
int64_t alertUntilMs = 0;

QueueHandle_t detections = nullptr;
std::atomic<uint32_t> actuatorFlags{AllActuatorsEnabled};
std::atomic<uint32_t> connectionFlags{0};
Preferences preferences;
bool preferencesReady = false;
uint8_t savedActuators = AllActuatorsEnabled;

void setActuator(uint8_t pin, bool activeHigh, bool on) {
  digitalWrite(pin, on == activeHigh ? HIGH : LOW);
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

void applyActuatorConfig(const String& response) {
  JsonDocument config;
  if (deserializeJson(config, response) || !config["led_enabled"].is<bool>() ||
      !config["buzzer_enabled"].is<bool>()) {
    Serial.println("Invalid actuator config");
    return;
  }

  uint8_t flags = 0;
  if (config["led_enabled"].as<bool>()) {
    flags |= LedEnabled;
  }
  if (config["buzzer_enabled"].as<bool>()) {
    flags |= BuzzerEnabled;
  }
  if (actuatorFlags.exchange(flags) != flags) {
    Serial.printf("Config updated: LED %s, buzzer %s\n", flags & LedEnabled ? "on" : "off",
                  flags & BuzzerEnabled ? "on" : "off");
  }
  if (preferencesReady && flags != savedActuators) {
    if (preferences.putUChar("actuators", flags) == sizeof(flags)) {
      savedActuators = flags;
    } else {
      Serial.println("Could not save actuator config");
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

  for (;;) {
    const int64_t nowMs = monotonicMs();
    if (WiFi.status() != WL_CONNECTED) {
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
      nextConfigPoll = nowMs;
      nextDetectionAttempt = nowMs;
    }

    if (nowMs >= nextHeartbeat) {
      nextHeartbeat = nowMs + HeartbeatIntervalMs;
      const int status = apiRequest(heartbeatUrl, "", nullptr, clock);
      recordRequestStatus("Heartbeat", status, status == HTTP_CODE_OK);
    }
    const int64_t configNow = monotonicMs();
    if (configNow >= nextConfigPoll) {
      nextConfigPoll = configNow + ConfigIntervalMs;
      String response;
      const int status = apiRequest(configUrl, nullptr, &response, clock);
      recordRequestStatus("Config poll", status, status == HTTP_CODE_OK);
      if (status == HTTP_CODE_OK) {
        applyActuatorConfig(response);
      }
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
  display.print(state & ObstaclePresent ? "Sensor: OBSTACLE" : "Sensor: CLEAR");
  display.setCursor(0, rowHeight * 3);
  display.printf("LED: %s  Buzz: %s", state & LedEnabled ? "ON" : "OFF",
                 state & BuzzerEnabled ? "ON" : "OFF");
  display.display();
}
}  // namespace

void setup() {
  // Set the inactive level before enabling the output so active-low actuators stay off at boot.
  setActuator(hardware::LedPin, hardware::LedActiveHigh, false);
  pinMode(hardware::LedPin, OUTPUT);
  setActuator(hardware::BuzzerPin, hardware::BuzzerActiveHigh, false);
  pinMode(hardware::BuzzerPin, OUTPUT);
  pinMode(hardware::SensorPin, hardware::SensorActiveHigh ? INPUT_PULLDOWN : INPUT_PULLUP);
  Serial.begin(115200);

  preferencesReady = preferences.begin("wallace", false);
  if (preferencesReady) {
    savedActuators = preferences.getUChar("actuators", AllActuatorsEnabled) & AllActuatorsEnabled;
    actuatorFlags.store(savedActuators);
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
  if (sensor.update(digitalRead(hardware::SensorPin) == HIGH, nowMs)) {
    alertUntilMs = nowMs + AlertDurationMs;
    Serial.println("Obstacle detected");
    if (detections != nullptr && xQueueSend(detections, &nowMs, 0) != pdTRUE) {
      Serial.println("Detection discarded: queue full");
    }
  }

  const uint32_t flags = actuatorFlags.load();
  const bool alertActive = nowMs < alertUntilMs;
  setActuator(hardware::LedPin, hardware::LedActiveHigh, alertActive && (flags & LedEnabled));
  setActuator(hardware::BuzzerPin, hardware::BuzzerActiveHigh,
              alertActive && (flags & BuzzerEnabled));
  updateDisplay(flags | connectionFlags.load() | (sensor.active() ? ObstaclePresent : 0));
  delay(5);
}
