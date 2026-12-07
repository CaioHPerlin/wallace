#pragma once

#include <stdint.h>

struct SensorFilter {
  // Activations before this time since boot only update the state; PIR modules
  // fire spuriously while they settle after power-on.
  int64_t warmupMs;
  // Noise spikes are shorter than a real detection, which a PIR holds for its
  // whole hold time (at least ~3 s on an HC-SR501).
  int64_t minActiveMs;
  int64_t minClearMs;
  // Activations within this time of the last reported detection are dropped.
  int64_t cooldownMs;
};

constexpr SensorFilter DefaultSensorFilter = {0, 50, 50, 0};

class DetectionInput {
 public:
  explicit DetectionInput(bool activeHigh, SensorFilter filter = DefaultSensorFilter)
      : activeHigh_(activeHigh), filter_(filter) {}

  bool update(bool levelHigh, int64_t nowMs) {
    const bool active = (levelHigh == activeHigh_);
    if (active != rawActive_) {
      rawActive_ = active;
      changedAtMs_ = nowMs;
    }
    if (rawActive_ == stableActive_) {
      return false;
    }
    const int64_t requiredMs = rawActive_ ? filter_.minActiveMs : filter_.minClearMs;
    if (nowMs - changedAtMs_ < requiredMs) {
      return false;
    }
    stableActive_ = rawActive_;
    if (!stableActive_ || warmingUp(nowMs) ||
        (lastDetectionMs_ >= 0 && nowMs - lastDetectionMs_ < filter_.cooldownMs)) {
      return false;
    }
    lastDetectionMs_ = nowMs;
    return true;
  }

  bool active() const { return stableActive_; }
  // The warm-up is measured from boot, so a new filter keeps the elapsed time.
  void setFilter(const SensorFilter& filter) { filter_ = filter; }
  // Replaces the boot warm-up with a new countdown from `nowMs`; 0 arms at once.
  void armAfter(int64_t nowMs, int64_t delayMs) {
    bootWarmupDone_ = true;
    armAtMs_ = nowMs + delayMs;
  }
  bool warmingUp(int64_t nowMs) const { return warmupRemainingMs(nowMs) > 0; }
  int64_t warmupRemainingMs(int64_t nowMs) const {
    const int64_t until = bootWarmupDone_ ? armAtMs_ : filter_.warmupMs;
    return until > nowMs ? until - nowMs : 0;
  }

 private:
  const bool activeHigh_;
  SensorFilter filter_;
  bool bootWarmupDone_ = false;
  int64_t armAtMs_ = 0;
  bool rawActive_ = false;
  bool stableActive_ = false;
  int64_t changedAtMs_ = 0;
  int64_t lastDetectionMs_ = -1;
};
