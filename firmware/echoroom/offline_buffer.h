#pragma once
#include <Arduino.h>
#include "config.h"
#include "types.h"

class OfflineBuffer {
public:
  OfflineBuffer();
  bool begin();

  void push(const TelemetryRecord& rec);
  bool peekOldest(TelemetryRecord& outRec) const;
  void popOldest();

  size_t count() const { return count_; }
  bool empty() const { return count_ == 0; }
  bool fsMounted() const { return fsReady_; }

private:
  void loadFromFlash();
  void saveToFlash();

  TelemetryRecord ring_[OFFLINE_BUFFER_CAPACITY];
  size_t head_;  // oldest index
  size_t count_; // active items (0..OFFLINE_BUFFER_CAPACITY)
  bool   fsReady_;
};
