#pragma once

#include <stdint.h>

class DetectionClock {
 public:
  void synchronize(int64_t unixMs, int64_t monotonicMs);
  int64_t timestampAt(int64_t monotonicMs) const;
  bool ready() const { return ready_; }

 private:
  bool ready_ = false;
  int64_t unixOffsetMs_ = 0;
};

int64_t parseHttpDate(const char* value);
