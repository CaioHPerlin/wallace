#pragma once

#include <stdint.h>

namespace hardware {
constexpr uint8_t SensorPin = 27;
constexpr uint8_t BuzzerPin = 25;
constexpr uint8_t LedPin = 26;
constexpr uint8_t OledSda = 21;
constexpr uint8_t OledScl = 22;
constexpr uint8_t OledWidth = 128;
constexpr uint8_t OledHeight = 64;
constexpr bool SensorActiveHigh = false;
// Set to false for actuators that turn on when the pin is LOW, such as
// three-pin buzzer modules with a PNP driver or an LED wired from 3V3 to the pin.
constexpr bool LedActiveHigh = true;
constexpr bool BuzzerActiveHigh = true;
}  // namespace hardware
