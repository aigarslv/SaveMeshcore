#include <gtest/gtest.h>

#include "helpers/MonotonicCounter.h"

#include <limits>

TEST(MonotonicCounter, AccumulatesAcrossRawTickWrap) {
  constexpr uint32_t ticks_per_second = 1024;
  MonotonicCounter counter(std::numeric_limits<uint32_t>::max() - 1023);

  counter.update(0);     // 1024 ticks across the 32-bit wrap
  EXPECT_EQ(counter.getTicks(), 1024u);
  EXPECT_EQ(counter.getMillis(ticks_per_second), 1000u);

  counter.update(1024);
  EXPECT_EQ(counter.getTicks(), 2048u);
  EXPECT_EQ(counter.getMillis(ticks_per_second), 2000u);
}

TEST(MonotonicCounter, AvoidsScaledMillisPhantomElapsedTime) {
  constexpr uint32_t ticks_per_second = 1024;
  constexpr uint32_t before_ticks = std::numeric_limits<uint32_t>::max() - 511;
  constexpr uint32_t after_ticks = 512;

  // This is how the Adafruit nRF52 core scales each raw tick reading before its wrap.
  uint32_t before_millis = (uint64_t)before_ticks * 1000 / ticks_per_second;
  uint32_t after_millis = (uint64_t)after_ticks * 1000 / ticks_per_second;
  uint32_t phantom_elapsed = after_millis - before_millis;
  ASSERT_GT(phantom_elapsed, 100000000u);   // about 27 h 58 m, despite only one second passing

  MonotonicCounter counter(before_ticks);
  counter.update(after_ticks);
  EXPECT_EQ(counter.getTicks(), 1024u);
  EXPECT_EQ(counter.getMillis(ticks_per_second), 1000u);
}

TEST(MonotonicCounter, PreservesFractional1024HzTicks) {
  MonotonicCounter counter(100);
  counter.update(101);
  EXPECT_EQ(counter.getMillis(1024), 0u);

  counter.update(1124);
  EXPECT_EQ(counter.getMillis(1024), 1000u);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
