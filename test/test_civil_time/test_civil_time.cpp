#include <gtest/gtest.h>
#include <helpers/ui/CivilTime.h>

TEST(CivilTime, CivilDates) {
  localtime_ui::Civil c = localtime_ui::civil(0, 0);
  EXPECT_EQ(c.year, 1970); EXPECT_EQ(c.month, 1); EXPECT_EQ(c.day, 1); EXPECT_EQ(c.weekday, 4);
  c = localtime_ui::civil(1709208000, 0);  // 2024-02-29 12:00 UTC, a Thursday
  EXPECT_EQ(c.month, 2); EXPECT_EQ(c.day, 29); EXPECT_EQ(c.weekday, 4); EXPECT_EQ(c.hour, 12);
  c = localtime_ui::civil(0, -60);
  EXPECT_EQ(c.year, 1969); EXPECT_EQ(c.day, 31); EXPECT_EQ(c.hour, 23); EXPECT_EQ(c.weekday, 3);
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
