#pragma once

#include <stdint.h>

// How long a Test-mode alert lasts. The dashboard highlights a detection for the
// same time (detectionAlertMs in web/src/alerts.ts), so keep the two in sync.
constexpr int64_t TestAlertMs = 3000;

class AlarmState {
 public:
  bool update(int64_t now, bool continuous, uint32_t revision, bool beamClear, bool detected) {
    if (!beamClear) {
      clearSince_ = -1;
    } else if (clearSince_ < 0) {
      clearSince_ = now;
    }

    if (continuous != continuous_ || revision != revision_) {
      continuous_ = continuous;
      revision_ = revision;
      startedAt_ = -1;
      normalUntil_ = 0;
      ready_ = false;
    }

    if (!continuous_) {
      if (detected) normalUntil_ = now + TestAlertMs;
      return detected;
    }

    if (clearSince_ >= 0 && now - clearSince_ >= 50) ready_ = true;
    if (detected && ready_ && !active()) startedAt_ = now;
    return detected && active();
  }

  bool active() const { return startedAt_ >= 0; }
  bool normalAlert(int64_t now) const { return !continuous_ && now < normalUntil_; }
  bool buzzerPulse(int64_t now) const { return active() && (now - startedAt_) % 400 < 200; }

  // Milliseconds since the current alert started, or -1 while silent.
  int64_t alertElapsed(int64_t now) const {
    if (active()) return now - startedAt_;
    if (normalAlert(now)) return now - (normalUntil_ - TestAlertMs);
    return -1;
  }

 private:
  bool continuous_ = false;
  bool ready_ = false;
  uint32_t revision_ = 0;
  int64_t clearSince_ = -1;
  int64_t startedAt_ = -1;
  int64_t normalUntil_ = 0;
};

class AlarmReports {
 public:
  bool due(int64_t now, bool active, uint32_t revision) {
    if (!active) {
      reset();
      return false;
    }
    if (next_ < 0 || revision != revision_) {
      revision_ = revision;
      next_ = now + 5000;
      return false;
    }
    if (now < next_) return false;
    next_ = now + 5000;
    return true;
  }

  void reset() { next_ = -1; }

 private:
  uint32_t revision_ = 0;
  int64_t next_ = -1;
};
