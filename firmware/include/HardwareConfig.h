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
}  // namespace hardware
