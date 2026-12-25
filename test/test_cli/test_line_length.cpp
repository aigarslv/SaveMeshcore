#include "cli_harness.h"

using cli_test::Node;

// Pads the last argument with spaces, which the number parsing ignores.
static std::string withArgs(const char* command, std::string args, size_t len) {
  args.resize(len, ' ');
  return command + args;
}

TEST(CliLineLength, AcceptsTheLongestArguments) {
  Node node;
  EXPECT_EQ(node.run(withArgs("set radio ", "869.618,62.5,8,8", 131)), "OK - reboot to apply");
  EXPECT_EQ(node.run(withArgs("tempradio ", "869.618,62.5,8,5,60", 131)), "OK - temp params for 60 mins");
  EXPECT_EQ(node.run(withArgs("sensor set ", "gps on", 131)), "ok");
  EXPECT_EQ(node.sensors.changes, 1);
}

TEST(CliLineLength, RejectsLongerArguments) {
  Node node;
  float freq = node.prefs.freq;
  for (size_t len : { 132, 133, 149 }) {
    EXPECT_EQ(node.run(withArgs("set radio ", "869.618,62.5,8,8", len)), "Error, line too long");
    EXPECT_EQ(node.run(withArgs("tempradio ", "869.618,62.5,8,5,60", len)), "Error, line too long");
    EXPECT_EQ(node.run(withArgs("sensor set ", "gps on", len)), "Error, line too long");
  }
  EXPECT_EQ(node.prefs.freq, freq);
  EXPECT_EQ(node.saves, 0);
  EXPECT_EQ(node.temp_radio_mins, 0);
  EXPECT_EQ(node.sensors.changes, 0);
}
