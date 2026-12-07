#pragma once

#include <stdint.h>

#include "DetectionInput.h"

// WallAce has one hardware build: an HC-SR501 PIR on GPIO 27 (powered from 5V),
// an LED from GPIO 26 through 220 Ω to GND, and a passive buzzer from GPIO 25
// through a 100–220 Ω resistor to GND.
namespace hardware {
constexpr uint8_t SensorPin = 27;
constexpr uint8_t BuzzerPin = 25;
constexpr uint8_t LedPin = 26;
constexpr uint8_t OledSda = 21;
constexpr uint8_t OledScl = 22;
constexpr uint8_t OledWidth = 128;
constexpr uint8_t OledHeight = 64;

// The PIR output is HIGH on motion. These board defaults ignore the first minute
// after boot, require 400 ms of HIGH, and report at most one detection every 3 s.
// The dashboard can override them without reflashing.
constexpr SensorFilter SensorFiltering = {60000, 400, 50, 3000};
}  // namespace hardware
