#pragma once

#include <stdint.h>

#include "DetectionInput.h"

// Arduino IDE: uncomment to use an HC-SR501 PIR instead of the IR obstacle sensor.
// PlatformIO: select an environment ending in -pir instead.
// #define WALLACE_SENSOR_PIR

namespace hardware {
constexpr uint8_t SensorPin = 27;
constexpr uint8_t BuzzerPin = 25;
constexpr uint8_t LedPin = 26;
constexpr uint8_t OledSda = 21;
constexpr uint8_t OledScl = 22;
constexpr uint8_t OledWidth = 128;
constexpr uint8_t OledHeight = 64;
#ifdef WALLACE_SENSOR_PIR
// HC-SR501: HIGH on motion. Ignore the first minute, require 400 ms of HIGH,
// and report at most one detection every 3 s.
constexpr bool SensorActiveHigh = true;
constexpr SensorFilter SensorFiltering = {60000, 400, 50, 3000};
#else
// IR obstacle sensor: LOW while an object is in range.
constexpr bool SensorActiveHigh = false;
constexpr SensorFilter SensorFiltering = DefaultSensorFilter;
#endif
// Set to false for actuators that turn on when the pin is LOW, such as
// three-pin buzzer modules with a PNP driver or an LED wired from 3V3 to the pin.
#ifdef WALLACE_LED_ACTIVE_LOW
constexpr bool LedActiveHigh = false;
#else
constexpr bool LedActiveHigh = true;
#endif

#ifdef WALLACE_BUZZER_ACTIVE_LOW
constexpr bool BuzzerActiveHigh = false;
constexpr bool BuzzerOpenDrain = true;
#else
constexpr bool BuzzerActiveHigh = true;
constexpr bool BuzzerOpenDrain = false;
#endif

// A passive buzzer has no oscillator, so the firmware drives it with a PWM tone
// and plays the sound preset chosen on the dashboard. Wire GPIO 25 to its + leg
// through a 100–220 Ω resistor and its − leg to GND.
#ifdef WALLACE_BUZZER_PASSIVE
constexpr bool BuzzerPassive = true;
#else
constexpr bool BuzzerPassive = false;
#endif
}  // namespace hardware
