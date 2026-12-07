#include "SetupPortal.h"

#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

std::atomic<bool> setupPortalActive{false};

namespace {
constexpr char Namespace[] = "network";
constexpr uint32_t PortalTimeoutMs = 5 * 60 * 1000;

// Matches the API_TOKEN default in compose.yml.
constexpr char DefaultApiToken[] = "dev-token";

String htmlEscape(const String& value) {
  String escaped;
  escaped.reserve(value.length());
  for (const char c : value) {
    switch (c) {
      case '&': escaped += "&amp;"; break;
      case '<': escaped += "&lt;"; break;
      case '>': escaped += "&gt;"; break;
      case '"': escaped += "&quot;"; break;
      default: escaped += c;
    }
  }
  return escaped;
}

String page(const String& body) {
  return String(
             "<!doctype html><html><head><meta charset='utf-8'>"
             "<meta name='viewport' content='width=device-width,initial-scale=1'>"
             "<title>WallAce</title><style>"
             "body{font-family:system-ui,sans-serif;background:#101511;color:#eff3ec;"
             "max-width:420px;margin:0 auto;padding:24px}"
             "h1{font-size:24px}label{display:block;margin:16px 0 6px}"
             "input{width:100%;box-sizing:border-box;padding:12px;border-radius:8px;"
             "border:1px solid #3a443c;background:#1d231e;color:#eff3ec;font-size:16px}"
             "small{color:#89948c}button{margin-top:24px;width:100%;padding:14px;border:0;"
             "border-radius:8px;background:#b8f28b;color:#121712;font-size:17px;font-weight:600}"
             "</style></head><body>") +
         body + "</body></html>";
}
}  // namespace

NetworkSettings loadNetworkSettings() {
  NetworkSettings settings{"", "", "", DefaultApiToken};
  Preferences preferences;
  if (preferences.begin(Namespace, true)) {
    if (preferences.isKey("ssid")) {
      settings.ssid = preferences.getString("ssid");
      settings.password = preferences.getString("pass");
      settings.apiUrl = preferences.getString("api");
      settings.token = preferences.getString("token", DefaultApiToken);
    }
    preferences.end();
  }
  return settings;
}

String normalizeApiUrl(String input) {
  input.trim();
  while (input.endsWith("/")) {
    input.remove(input.length() - 1);
  }
  if (input.isEmpty()) {
    return input;
  }
  if (!input.startsWith("http://")) {
    input = "http://" + input;
  }
  if (input.indexOf(':', 7) < 0) {
    input += ":8080";
  }
  return input;
}

void runSetupPortal(const NetworkSettings& current) {
  setupPortalActive = true;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  const int found = WiFi.scanNetworks();
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  const String apName = "WallAce-Setup-" + mac.substring(8);
  WiFi.softAP(apName.c_str());
  const IPAddress apIp = WiFi.softAPIP();
  Serial.printf("Setup portal: join %s and open http://%s\n", apName.c_str(),
                apIp.toString().c_str());

  DNSServer dns;
  dns.start(53, "*", apIp);
  WebServer server(80);

  String options;
  for (int i = 0; i < found; ++i) {
    options += "<option value=\"" + htmlEscape(WiFi.SSID(i)) + "\">";
  }

  server.on("/", HTTP_GET, [&]() {
    String apiHost = current.apiUrl;
    apiHost.replace("http://", "");
    server.send(200, "text/html",
                page("<h1>WallAce</h1><p>Connect WallAce to Wi-Fi and to the computer running the dashboard.</p>" +
                     (current.ssid.isEmpty()
                          ? String("<p><small>No settings saved yet.</small></p>")
                          : "<p><small>Current: network <b>" + htmlEscape(current.ssid) +
                                "</b>, server <b>" + htmlEscape(current.apiUrl) +
                                "</b></small></p>") +
                     "<form method='post' action='/save'>"
                     "<label>Wi-Fi network (2.4 GHz)</label>"
                     "<input name='ssid' list='networks' required value=\"" +
                     htmlEscape(current.ssid) + "\"><datalist id='networks'>" + options +
                     "</datalist>"
                     "<label>Password</label><input name='pass' type='password' "
                     "placeholder='leave empty to keep the current password'>"
                     "<label>Computer address</label><input name='api' required value=\"" +
                     htmlEscape(apiHost) +
                     "\"><small>The IP on the \"API (ESP32)\" line of <code>make up</code> "
                     "(or <code>make ip</code>), for example 192.168.43.10</small>"
                     "<label>API token</label><input name='token' value=\"" +
                     htmlEscape(current.token) +
                     "\"><button type='submit'>Save and restart</button></form>"));
  });

  server.on("/save", HTTP_POST, [&]() {
    const String ssid = server.arg("ssid");
    const String api = normalizeApiUrl(server.arg("api"));
    if (ssid.isEmpty() || api.isEmpty()) {
      server.send(400, "text/html", page("<h1>Enter the network and the computer address.</h1>"));
      return;
    }
    Preferences preferences;
    if (!preferences.begin(Namespace, false)) {
      server.send(500, "text/html", page("<h1>Could not save the settings.</h1>"));
      return;
    }
    preferences.putString("ssid", ssid);
    if (!server.arg("pass").isEmpty() || ssid != current.ssid) {
      preferences.putString("pass", server.arg("pass"));
    } else {
      preferences.putString("pass", current.password);
    }
    preferences.putString("api", api);
    preferences.putString("token", server.arg("token"));
    preferences.end();
    server.send(200, "text/html",
                page("<h1>Saved</h1><p>WallAce is restarting and will connect to " +
                     htmlEscape(ssid) + ".</p>"));
    Serial.printf("Setup portal saved: %s, %s\n", ssid.c_str(), api.c_str());
    delay(1500);
    ESP.restart();
  });

  server.onNotFound([&]() {
    server.sendHeader("Location", "http://" + apIp.toString() + "/", true);
    server.send(302, "text/plain", "");
  });
  server.begin();

  const uint32_t startedAt = millis();
  for (;;) {
    dns.processNextRequest();
    server.handleClient();
    if (millis() - startedAt > PortalTimeoutMs && WiFi.softAPgetStationNum() == 0) {
      Serial.println("Setup portal timed out; restarting");
      ESP.restart();
    }
    delay(2);
  }
}
