#pragma once
#include <stdint.h>

// Main-loop only. Never retain payloads, path hashes, addresses or identities.
struct MeshDiagnostics {
  enum Direction { RX, TX, FAILED };
  struct Event {
    uint32_t seconds;
    int16_t rssi, snr4;
    uint16_t bytes;
    uint8_t direction, type;
    int8_t hops;  // direct routes carry remaining path, not distance travelled
  };
  static constexpr unsigned capacity = 16;
  Event events[capacity] = {};
  unsigned count = 0, next = 0;
  int16_t lastRssi = 0;
  uint32_t failures = 0;
  void record(uint32_t seconds, Direction dir, uint8_t type, int hops, int bytes,
              int rssi = 0, int snr4 = 0) {
    events[next] = {seconds, int16_t(rssi), int16_t(snr4), uint16_t(bytes),
                    uint8_t(dir), type, int8_t(hops)};
    next = (next + 1) % capacity;
    if (count < capacity) ++count;
    if (dir == FAILED) ++failures;
  }
  const Event& newest(unsigned i) const { return events[(next + capacity - 1 - i) % capacity]; }
};
