#include <gtest/gtest.h>

#include "../../examples/simple_repeater/TempRadioTimer.h"

namespace {

struct FakeRadio {
  int busy_attempts = 0;   // this many reservations are refused first
  int reserved = 0;
  bool tryBeginMaintenance() {
    if (busy_attempts > 0) { busy_attempts--; return false; }
    reserved++;
    return true;
  }
  void endMaintenancePreservingRx() { reserved--; }
};

struct Node {
  FakeRadio radio;
  unsigned long now = 1;
  unsigned long apply_at = 0, restore_at = 0;
  int sf = 8;   // saved preset SF8, temporary preset SF6

  void tempRadio(unsigned long duration) {
    apply_at = now + 2000;
    restore_at = now + 2000 + duration;
  }
  void loop() {
    savemesh::runTempRadioTimers(apply_at, restore_at, radio,
      [this](unsigned long at) { return (long)(now - at) >= 0; },
      [this]() { sf = 6; }, [this]() { sf = 8; });
  }
};

TEST(TempRadioTimer, AppliesAndRestoresOnTime) {
  Node node;
  node.tempRadio(60000);
  node.now += 1999;
  node.loop();
  EXPECT_EQ(node.sf, 8);
  node.now += 1;
  node.loop();
  EXPECT_EQ(node.sf, 6);
  node.now += 59999;
  node.loop();
  EXPECT_EQ(node.sf, 6);
  node.now += 1;
  node.loop();
  EXPECT_EQ(node.sf, 8);
  EXPECT_EQ(node.apply_at, 0u);
  EXPECT_EQ(node.restore_at, 0u);
  EXPECT_EQ(node.radio.reserved, 0);
}

TEST(TempRadioTimer, ExpiredChangeIsNeverApplied) {
  // Both deadlines passed while the radio was busy, for any number of refused reservations.
  for (int busy = 0; busy < 5; busy++) {
    Node node;
    node.tempRadio(60000);
    node.now += 62000;
    node.radio.busy_attempts = busy;
    for (int i = 0; i < 10; i++) {
      node.loop();
      EXPECT_EQ(node.sf, 8) << busy;
    }
    EXPECT_EQ(node.apply_at, 0u);
    EXPECT_EQ(node.restore_at, 0u);
  }
}

TEST(TempRadioTimer, BusyRadioOnlyDelaysEachStep) {
  Node node;
  node.tempRadio(60000);
  node.now += 2000;
  node.radio.busy_attempts = 1;
  node.loop();
  EXPECT_EQ(node.sf, 8);
  node.loop();
  EXPECT_EQ(node.sf, 6);
  node.now += 60000;
  node.radio.busy_attempts = 1;
  node.loop();
  EXPECT_EQ(node.sf, 6);
  EXPECT_NE(node.restore_at, 0u);
  node.loop();
  EXPECT_EQ(node.sf, 8);
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
