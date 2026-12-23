#include <gtest/gtest.h>
#include "../../examples/companion_radio/MeshDiagnostics.h"

TEST(MeshDiagnostics, WrapsNewestFirstAndKeepsFailureTotal) {
  MeshDiagnostics log;
  EXPECT_EQ(log.count, 0u);
  log.record(1, MeshDiagnostics::FAILED, 4, -1, 12);
  for (unsigned i = 2; i <= 40; ++i) log.record(i, MeshDiagnostics::RX, 2, 63, 255, -118, -25);
  EXPECT_EQ(log.count, 16u);
  EXPECT_EQ(log.failures, 1u);
  for (unsigned i = 0; i < log.count; ++i) {
    const auto& e = log.newest(i);
    EXPECT_EQ(e.seconds, 40u-i);
    EXPECT_EQ(e.hops, 63);
    EXPECT_EQ(e.rssi, -118);
    EXPECT_EQ(e.snr4, -25);
  }
  log.record(41, MeshDiagnostics::TX, 3, -1, 6);
  EXPECT_EQ(log.newest(0).hops, -1);
  EXPECT_EQ(log.newest(0).rssi, 0);
  EXPECT_EQ(log.newest(0).snr4, 0);
  EXPECT_EQ(log.newest(0).direction, MeshDiagnostics::TX);
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
