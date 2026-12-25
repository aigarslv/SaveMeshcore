#include "cli_harness.h"

using cli_test::Node;

// Same arithmetic as the firmware: the revert time is a signed 32-bit difference from now.
static bool revertsLater(int mins) {
  int64_t ms = 2000 + (int64_t)mins * 60 * 1000;
  return ms > 0 && ms <= INT32_MAX;
}

TEST(TempRadioLimit, AcceptsTimesTheTimerCanHold) {
  Node node;
  EXPECT_EQ(node.run("tempradio 869.618,62.5,8,5,1"), "OK - temp params for 1 mins");
  EXPECT_EQ(node.run("tempradio 869.618,62.5,8,5,35791"), "OK - temp params for 35791 mins");
  EXPECT_EQ(node.temp_radio_mins, 35791);
  EXPECT_TRUE(revertsLater(35791));
  EXPECT_FALSE(revertsLater(35792));
}

TEST(TempRadioLimit, RejectsLongerTimes) {
  const char* too_long[] = { "35792", "71582", "2147483647", "4294967297", "99999999999999999999" };
  for (const char* mins : too_long) {
    Node node;
    EXPECT_EQ(node.run(std::string("tempradio 869.618,62.5,8,5,") + mins), "Error, max 35791 mins") << mins;
    EXPECT_EQ(node.temp_radio_mins, 0) << mins;
  }
}

TEST(TempRadioLimit, RejectsZeroAndNegativeTimes) {
  const char* bad[] = { "0", "-1", "-4294967295", "x" };
  for (const char* mins : bad) {
    Node node;
    EXPECT_EQ(node.run(std::string("tempradio 869.618,62.5,8,5,") + mins), "Error, invalid params") << mins;
    EXPECT_EQ(node.temp_radio_mins, 0) << mins;
  }
}
