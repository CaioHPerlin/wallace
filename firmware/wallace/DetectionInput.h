#pragma once

#include <stdint.h>

class DetectionInput {
 public:
  explicit DetectionInput(bool activeHigh) : activeHigh_(activeHigh) {}

  bool update(bool levelHigh, int64_t nowMs) {
    const bool active = (levelHigh == activeHigh_);
    if (active != rawActive_) {
      rawActive_ = active;
      changedAtMs_ = nowMs;
    }
    if (rawActive_ == stableActive_ || nowMs - changedAtMs_ < 50) {
      return false;
    }
    stableActive_ = rawActive_;
    return stableActive_;
  }

  bool active() const { return stableActive_; }

 private:
  const bool activeHigh_;
  bool rawActive_ = false;
  bool stableActive_ = false;
  int64_t changedAtMs_ = 0;
};
