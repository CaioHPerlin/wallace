#pragma once

#include <Arduino.h>

#include <atomic>

// Wi-Fi and API settings. The setup portal is their only source: they live in
// flash, so the board can move between networks without reflashing.
struct NetworkSettings {
  String ssid;
  String password;
  String apiUrl;
  String token;
};

extern std::atomic<bool> setupPortalActive;

NetworkSettings loadNetworkSettings();

// Accepts "192.168.0.10", "192.168.0.10:8080", or a full http:// URL.
String normalizeApiUrl(String input);

// Opens the "WallAce-Setup-XXXX" access point with a captive configuration page.
// Restarts the board after the settings are saved, or after a few minutes
// without a save so it retries the existing network.
[[noreturn]] void runSetupPortal(const NetworkSettings& current);
