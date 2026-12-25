#include <gtest/gtest.h>
#include <algorithm>
#include <random>
#include <vector>
#include "../../examples/companion_radio/HistoryWindow.h"

namespace {

struct Message {
  enum Status { NONE, PENDING, DELIVERED, UNCONFIRMED } status;
  uint32_t deadline_ms;
};

TEST(History, LateAckCannotOverwriteANewerFlashSlot) {
  // The same slot stores seq 7 and then seq 39. An ACK arrives for 7 after
  // 39 was saved. Only the newest 32 messages are still on disk.
  EXPECT_FALSE(history::inFlashWindow(7, 39, 32));
  EXPECT_TRUE(history::inFlashWindow(8, 39, 32));
  EXPECT_TRUE(history::inFlashWindow(39, 39, 32));
  EXPECT_FALSE(history::inFlashWindow(39, 39, 0));
}

TEST(History, WrappedRingOnlyExpiresPendingMessagesOnce) {
  Message ring[] = {{Message::DELIVERED, 1}, {Message::PENDING, 10},
                    {Message::PENDING, 2}, {Message::PENDING, 5}};
  int changes = 0;
  auto changed = [&](Message*) { ++changes; };
  EXPECT_TRUE(history::expirePending(ring, 3, 3, 4, 5, changed));
  EXPECT_EQ(1, changes);
  EXPECT_EQ(Message::UNCONFIRMED, ring[3].status);
  EXPECT_EQ(Message::DELIVERED, ring[0].status);
  EXPECT_FALSE(history::expirePending(ring, 3, 3, 4, 10, changed));
  EXPECT_EQ(2, changes);
  EXPECT_EQ(Message::PENDING, ring[2].status);  // outside the live portion
}

TEST(History, DeadlineAcrossMillisRollover) {
  Message m{Message::PENDING, 10};
  auto changed = [](Message*) {};
  EXPECT_TRUE(history::expirePending(&m, 0, 1, 1, UINT32_MAX - 1, changed));
  EXPECT_FALSE(history::expirePending(&m, 0, 1, 1, 10, changed));
  EXPECT_EQ(Message::UNCONFIRMED, m.status);
}

struct Change { uint32_t rev; };

std::vector<uint32_t> readAll(const std::vector<Change>& ring, int head, int count, uint32_t cursor, int max) {
  std::vector<uint32_t> revs;
  std::vector<const Change*> batch(max);
  while (int n = history::changedAfter(ring.data(), head, count, (int) ring.size(), cursor, batch.data(), max)) {
    for (int i = 0; i < n; i++) revs.push_back(batch[i]->rev);
    cursor = revs.back();
  }
  return revs;
}

TEST(History, ChangesComeInOrderAcrossBatches) {
  std::mt19937 rng(7);
  for (int round = 0; round < 200; round++) {
    std::vector<Change> ring(1 + rng() % 90);
    for (size_t i = 0; i < ring.size(); i++) ring[i].rev = i + 1;
    // a new message, a late ACK, a cleared conversation: any order must do
    if (round % 2) std::shuffle(ring.begin(), ring.end(), rng);
    const int head = rng() % ring.size(), count = rng() % (ring.size() + 1);
    const uint32_t cursor = rng() % (ring.size() + 2);
    std::vector<uint32_t> expected;
    for (int i = 0; i < count; i++) {
      uint32_t rev = ring[(head + i) % ring.size()].rev;
      if (rev > cursor) expected.push_back(rev);
    }
    std::sort(expected.begin(), expected.end());
    EXPECT_EQ(expected, readAll(ring, head, count, cursor, 1 + rng() % 40));
  }
}

}  // namespace

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
