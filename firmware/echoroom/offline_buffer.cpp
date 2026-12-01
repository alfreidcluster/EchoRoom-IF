#include "offline_buffer.h"
#include <LittleFS.h>

static const char*   RING_FILE_PATH = "/offline_ring.bin";
static const uint32_t RING_MAGIC    = 0x45434831UL; // "ECH1"

struct PersistedHeader {
  uint32_t magic;
  uint16_t capacity;
  uint16_t head;
  uint16_t count;
  uint16_t recordBytes;
};

OfflineBuffer::OfflineBuffer()
  : ring_{}, head_(0), count_(0), fsReady_(false) {}

bool OfflineBuffer::begin() {
  if (!ENABLE_LITTLEFS_BUFFER) {
    return false;
  }
  fsReady_ = LittleFS.begin(true);
  if (fsReady_) {
    loadFromFlash();
  }
  return fsReady_;
}

void OfflineBuffer::push(const TelemetryRecord& rec) {
  if (count_ < OFFLINE_BUFFER_CAPACITY) {
    size_t writeIdx = (head_ + count_) % OFFLINE_BUFFER_CAPACITY;
    ring_[writeIdx] = rec;
    count_++;
  } else {
    // Ring full: overwrite oldest entry and advance head
    ring_[head_] = rec;
    head_ = (head_ + 1) % OFFLINE_BUFFER_CAPACITY;
  }
  saveToFlash();
}

bool OfflineBuffer::peekOldest(TelemetryRecord& outRec) const {
  if (count_ == 0) return false;
  outRec = ring_[head_];
  return true;
}

void OfflineBuffer::popOldest() {
  if (count_ == 0) return;
  head_ = (head_ + 1) % OFFLINE_BUFFER_CAPACITY;
  count_--;
  saveToFlash();
}

void OfflineBuffer::loadFromFlash() {
  if (!fsReady_ || !LittleFS.exists(RING_FILE_PATH)) return;

  File f = LittleFS.open(RING_FILE_PATH, "r");
  if (!f) return;

  PersistedHeader hdr{};
  if (f.read((uint8_t*)&hdr, sizeof(hdr)) != sizeof(hdr)) {
    f.close();
    return;
  }

  if (hdr.magic != RING_MAGIC ||
      hdr.capacity != OFFLINE_BUFFER_CAPACITY ||
      hdr.recordBytes != sizeof(TelemetryRecord) ||
      hdr.head >= OFFLINE_BUFFER_CAPACITY ||
      hdr.count > OFFLINE_BUFFER_CAPACITY) {
    f.close();
    LittleFS.remove(RING_FILE_PATH);
    return;
  }

  size_t expectedBytes = sizeof(TelemetryRecord) * OFFLINE_BUFFER_CAPACITY;
  if (f.read((uint8_t*)ring_, expectedBytes) == expectedBytes) {
    head_ = hdr.head;
    count_ = hdr.count;
  }
  f.close();
}

void OfflineBuffer::saveToFlash() {
  if (!fsReady_) return;

  if (count_ == 0) {
    if (LittleFS.exists(RING_FILE_PATH)) {
      LittleFS.remove(RING_FILE_PATH);
    }
    return;
  }

  File f = LittleFS.open(RING_FILE_PATH, "w");
  if (!f) return;

  PersistedHeader hdr{};
  hdr.magic = RING_MAGIC;
  hdr.capacity = (uint16_t)OFFLINE_BUFFER_CAPACITY;
  hdr.head = (uint16_t)head_;
  hdr.count = (uint16_t)count_;
  hdr.recordBytes = (uint16_t)sizeof(TelemetryRecord);

  f.write((const uint8_t*)&hdr, sizeof(hdr));
  f.write((const uint8_t*)ring_, sizeof(TelemetryRecord) * OFFLINE_BUFFER_CAPACITY);
  f.close();
}
