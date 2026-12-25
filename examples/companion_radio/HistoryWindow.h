#pragma once

#include <stdint.h>

namespace history {

// Flash can be smaller than the RAM ring. Once a sequence has fallen out of
// the flash window its slot belongs to a newer message, even after a late ACK.
inline bool inFlashWindow(uint32_t seq, uint32_t latest, uint32_t slots) {
  return latest - seq < slots;
}

// Only run again if at least one message is still waiting for an ACK.
template <typename Message, typename Changed>
bool expirePending(Message* ring, int head, int count, int capacity, uint32_t now, Changed changed) {
  bool waiting = false;
  for (int i = 0; i < count; i++) {
    Message& m = ring[(head + i) % capacity];
    if (m.status != Message::PENDING) continue;
    if (static_cast<int32_t>(now - m.deadline_ms) < 0) {
      waiting = true;
    } else {
      m.status = Message::UNCONFIRMED;
      changed(&m);
    }
  }
  return waiting;
}

// Collects up to `max` messages changed after `cursor`, oldest change first, in one pass over the ring.
// The ring is nearly in change order already, so almost every message is a plain append or a skip.
template <typename Message>
int changedAfter(const Message* ring, int head, int count, int capacity, uint32_t cursor, const Message** out,
                 int max) {
  int n = 0;
  int at = head;
  for (int i = 0; i < count; i++) {
    const Message* m = &ring[at];
    if (++at == capacity) at = 0;
    if (m->rev <= cursor || (n == max && m->rev > out[n - 1]->rev)) continue;
    int pos = n < max ? n++ : n - 1;  // when full, the newest change makes room
    for (; pos > 0 && out[pos - 1]->rev > m->rev; pos--) out[pos] = out[pos - 1];
    out[pos] = m;
  }
  return n;
}

}  // namespace history
