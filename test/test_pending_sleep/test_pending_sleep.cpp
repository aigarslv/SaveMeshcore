#include <gtest/gtest.h>

#include "../../examples/simple_repeater/SleepPolicy.h"
#include "helpers/StaticPoolPacketManager.cpp"

using savemesh::dueBeforeNextWake;

TEST(PendingSleep, StaysAwakeOnlyNearADeadline) {
  EXPECT_FALSE(dueBeforeNextWake(0, 5000));        // timer off
  EXPECT_TRUE(dueBeforeNextWake(7000, 5000));      // tempradio starts in 2 s
  EXPECT_TRUE(dueBeforeNextWake(4000, 5000));      // overdue, the radio was busy
  EXPECT_TRUE(dueBeforeNextWake(35000, 5000));
  EXPECT_FALSE(dueBeforeNextWake(35001, 5000));    // one more full sleep fits
}

TEST(PendingSleep, WorksAcrossTheMillisWrap) {
  EXPECT_TRUE(dueBeforeNextWake(1000, 0xFFFFFF00u));
  EXPECT_FALSE(dueBeforeNextWake(60000, 0xFFFFFF00u));
}

TEST(PendingSleep, DelayedInboundPacketCountsAsWork) {
  StaticPoolPacketManager manager(2);
  EXPECT_EQ(manager.getInboundTotal(), 0);

  manager.queueInbound(manager.allocNew(), 100);
  EXPECT_EQ(manager.getNextInbound(99), nullptr);
  EXPECT_EQ(manager.getInboundTotal(), 1);

  EXPECT_NE(manager.getNextInbound(100), nullptr);
  EXPECT_EQ(manager.getInboundTotal(), 0);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
