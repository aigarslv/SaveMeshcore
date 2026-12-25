#include <gtest/gtest.h>

#include "AgcQuietPolicy.h"

TEST(AgcQuietPolicy, DefersOnlyNormalResetAfterRecentReceive) {
  EXPECT_TRUE(agc_quiet::shouldDefer(true, false, false));
  EXPECT_FALSE(agc_quiet::shouldDefer(false, false, false));
  EXPECT_FALSE(agc_quiet::shouldDefer(true, true, false));
  EXPECT_FALSE(agc_quiet::shouldDefer(true, false, true));
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
