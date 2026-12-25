#include <gtest/gtest.h>

#include "helpers/radiolib/RxGainCache.h"

TEST(RxGainCache, FallsBackToHardwareUntilARequestSucceeds) {
  RxGainCache cache;

  EXPECT_FALSE(cache.isKnown());
  EXPECT_FALSE(cache.requestedOr(false));
  EXPECT_TRUE(cache.requestedOr(true));

  cache.record(true, false);
  EXPECT_FALSE(cache.isKnown());
  EXPECT_FALSE(cache.requestedOr(false));
  EXPECT_TRUE(cache.requestedOr(true));
}

TEST(RxGainCache, FailedRequestDoesNotReplaceLastSuccessfulRequest) {
  RxGainCache cache;
  cache.record(true, true);
  ASSERT_TRUE(cache.isKnown());
  EXPECT_TRUE(cache.requestedOr(false));

  cache.record(false, false);
  EXPECT_TRUE(cache.requestedOr(false));
  EXPECT_TRUE(cache.requestedOr(true));

  cache.record(false, true);
  EXPECT_FALSE(cache.requestedOr(false));
  EXPECT_FALSE(cache.requestedOr(true));
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
