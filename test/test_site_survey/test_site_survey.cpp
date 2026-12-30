#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "../../src/helpers/SiteSurvey.h"

namespace {
using S = SiteSurvey;

struct FakeHost : S::Host {
  std::vector<uint32_t> discovers, pings;
  std::vector<std::string> keys;
  std::vector<S::Point> saved;
  bool queue = true, room = true;
  bool sendDiscover(uint32_t tag) override { if (queue) discovers.push_back(tag); return queue; }
  bool sendPing(uint32_t tag, const uint8_t* key) override {
    if (queue) { pings.push_back(tag); keys.push_back(std::string((const char*)key, 8)); }
    return queue;
  }
  uint32_t discoverWindowMs() override { return 5000; }
  uint32_t pingTimeoutMs() override { return 1000; }
  uint32_t randomTag() override { return 0xFFFFFFFF; }  // tags must not wrap
  void describe(S::Point& p) override { p.sf = 10; p.time = 7; }
  bool save(const S::Point& p) override { if (room) saved.push_back(p); return room; }
};

struct Survey : ::testing::Test {
  FakeHost host;
  S s;
  uint32_t now = 1000;
  void SetUp() override { s.begin(&host); }
  const uint8_t* key(char c) { static uint8_t k[8]; memset(k, c, 8); return k; }
  void discovered(char c, int out, int in, int type = 2) { s.onDiscovered(host.discovers.back(), key(c), type, out, in, -100); }
  void sent() { s.onSent(s.pingsDone() ? host.pings.back() : host.discovers.back(), true, now); }
  void window() { now += 5000; s.loop(now); }
  void pong(int out, int in, int rssi = -100) { s.onPong(host.pings.back(), out, in, rssi); s.afterReceive(now); }
};

TEST_F(Survey, MeasuresEachRepeaterBothWays) {
  s.pings = 2;
  ASSERT_TRUE(s.start(now, "Roof"));
  EXPECT_FALSE(s.start(now));
  sent();
  discovered('A', 20, 8);
  discovered('A', 99, 99);  // a repeat is ignored
  discovered('B', -40, -44);
  window();
  ASSERT_EQ(s.phase(), S::Pinging);
  EXPECT_EQ(s.pingsTotal(), 4u);
  sent(); pong(10, 2, -90);   // A
  sent(); now += 1000; s.loop(now);  // B: lost
  sent(); pong(0, 2, -80);    // A
  sent(); pong(-48, -40);     // B
  ASSERT_EQ(host.saved.size(), 1u);
  const auto& p = host.saved[0];
  EXPECT_STREQ(p.label, "Roof");
  EXPECT_FALSE(p.hasPosition());
  ASSERT_EQ(p.nodeCount, 2);
  EXPECT_EQ(p.nodes[0].outAvg, 10); EXPECT_EQ(p.nodes[0].outMin, 0);
  EXPECT_EQ(p.nodes[0].inAvg, 4); EXPECT_EQ(p.nodes[0].inMin, 2);
  EXPECT_EQ(p.nodes[0].rssi, -90);
  EXPECT_EQ(p.nodes[0].sent, 2); EXPECT_EQ(p.nodes[0].got, 2);
  EXPECT_EQ(p.nodes[1].sent, 2); EXPECT_EQ(p.nodes[1].got, 1);
  EXPECT_EQ(S::best(p), 0);
  EXPECT_EQ(S::grade(p), S::Good);
  EXPECT_TRUE(s.hasPoint);
}

TEST_F(Survey, SavesADeadSpot) {
  s.start(now); sent(); window();
  ASSERT_EQ(host.saved.size(), 1u);
  EXPECT_EQ(host.saved[0].nodeCount, 0);
  EXPECT_EQ(S::grade(host.saved[0]), S::NoLink);
  EXPECT_TRUE(host.pings.empty());
}

TEST_F(Survey, LateAndDuplicateAnswersCountOnce) {
  s.hasTarget = true; memset(s.target, 'T', 8); s.pings = 3;
  s.start(now);
  EXPECT_TRUE(host.discovers.empty());
  s.onPong(host.pings[0], 4, 4, -100);  // not on the air yet: not ours
  sent(); now += 1000; s.loop(now);
  sent();
  s.onPong(host.pings[0], 4, 4, -100); s.afterReceive(now);  // late
  s.onPong(host.pings[0], 4, 4, -100); s.afterReceive(now);  // twice
  EXPECT_EQ(host.pings.size(), 2u);  // still waiting for the second
  pong(4, 4);
  sent(); now += 1000; s.loop(now);
  ASSERT_EQ(host.saved.size(), 1u);
  EXPECT_EQ(host.saved[0].nodes[0].sent, 3);
  EXPECT_EQ(host.saved[0].nodes[0].got, 2);
  EXPECT_EQ(host.keys[0], std::string(8, 'T'));
}

TEST_F(Survey, UnansweredTargetIsNoLink) {
  s.hasTarget = true; s.pings = 0;
  s.start(now); sent(); now += 1000; s.loop(now);
  ASSERT_EQ(host.saved.size(), 1u);
  EXPECT_EQ(host.saved[0].nodes[0].outAvg, S::kNoSnr);
  EXPECT_EQ(S::grade(host.saved[0]), S::NoLink);
}

TEST_F(Survey, TransmitTroubleIsNotSavedAsLoss) {
  s.start(now); now += S::kSendWaitMs; s.loop(now);
  EXPECT_FALSE(s.active());
  EXPECT_STRNE(s.error, "");
  s.start(now); s.onSent(host.discovers.back(), false, now);
  EXPECT_FALSE(s.active());
  host.queue = false;
  EXPECT_FALSE(s.start(now));
  EXPECT_TRUE(host.saved.empty());
}

TEST_F(Survey, KeepsTheBestWhenFullAndPingsOnlyRepeaters) {
  s.pings = 1;
  s.start(now); sent();
  for (int i = 0; i < 6; ++i) discovered('a' + i, i * 4, 40, i == 5 ? 4 : 2);
  discovered('x', 30, 30);   // replaces 'a'
  discovered('y', -60, 30);  // too weak
  window();
  EXPECT_EQ(s.point.nodeCount, 6);
  EXPECT_EQ(s.point.nodes[0].key[0], 'x');
  EXPECT_EQ(s.point.nodes[0].outAvg, 30);
  EXPECT_EQ(s.pingsTotal(), 5u);  // not the sensor
}

TEST_F(Survey, HoldsToTheRepeatersDiscoveryLimit) {
  s.pings = 0;
  for (int round = 0; round < 3; ++round) {
    for (int i = 0; i < 4; ++i) { ASSERT_TRUE(s.start(now)) << round << i; sent(); window(); }
    EXPECT_EQ(s.waitSecs(now), 101u);  // the first of the four was 20 seconds ago
    EXPECT_FALSE(s.start(now));
    s.hasTarget = true;
    EXPECT_EQ(s.waitSecs(now), 0u);
    s.hasTarget = false;
    now += S::kDiscoverPeriodMs;
  }
}

TEST_F(Survey, AutomaticReadingsRepeatAndStopWhenFull) {
  s.setAuto(5, now);
  EXPECT_EQ(s.autoSecs, S::kMinAutoSecs);
  s.loop(now); sent(); window();
  EXPECT_EQ(host.saved.size(), 1u);
  EXPECT_STREQ(host.saved[0].label, "Auto");
  s.loop(now);
  EXPECT_FALSE(s.active());
  host.room = false;
  now += 60000; s.loop(now); EXPECT_TRUE(s.active());
  sent(); window();
  EXPECT_EQ(s.autoSecs, 0);
  EXPECT_STRNE(s.error, "");
  s.setAuto(60, now); s.loop(now); s.stop();
  EXPECT_FALSE(s.active());
  EXPECT_EQ(s.autoSecs, 0);
}

TEST(SurveyGrade, FollowsMarginAndLoss) {
  EXPECT_EQ(S::floor4(7), -30); EXPECT_EQ(S::floor4(10), -60); EXPECT_EQ(S::floor4(12), -80);
  S::Node n = {};
  n.outAvg = -20; n.inAvg = 20;   // 10 dB over SF10's floor in the weaker direction
  EXPECT_EQ(S::grade(n, 10), S::Good);
  EXPECT_EQ(S::grade(n, 7), S::Weak);
  n.sent = 5; n.got = 4; EXPECT_EQ(S::grade(n, 10), S::Usable);
  n.got = 2; EXPECT_EQ(S::grade(n, 10), S::Weak);
  n.got = 0; EXPECT_EQ(S::grade(n, 10), S::Weak);  // it did answer discovery
  n.outAvg = S::kNoSnr; EXPECT_EQ(S::grade(n, 10), S::NoLink);
}

TEST(SurveyText, LabelsAndPositions) {
  char label[S::kLabelSize];
  S::copyLabel(label, "a\nb");
  EXPECT_STREQ(label, "ab");
  S::copyLabel(label, "1234567890123456789012\xC3\xA9");  // é would need bytes 23 and 24
  EXPECT_STREQ(label, "1234567890123456789012");
  S::copyLabel(label, "123456789012345678901\xC3\xA9");
  EXPECT_STREQ(label, "123456789012345678901\xC3\xA9");
  int32_t lat = 0, lon = 0;
  EXPECT_TRUE(S::parsePosition("-33.8568, 151.2153", lat, lon));
  EXPECT_EQ(lat, -33856800); EXPECT_EQ(lon, 151215300);
  EXPECT_TRUE(S::parsePosition(" 90 -180.0000009", lat, lon));
  EXPECT_EQ(lon, -180000000);
  for (const char* bad : {"", "12", "91,0", "0,181", "90.1,0", "1,2,3", "a,b", "1;2", "99999999999,1"})
    EXPECT_FALSE(S::parsePosition(bad, lat, lon)) << bad;
}
}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
