#include <gtest/gtest.h>

#include <vector>

#include "../../examples/simple_repeater/TelemetryDeltas.h"

static bool complete(std::vector<uint8_t> list) {
  return savemesh::isCompleteDeltaList(list.data(), list.size());
}

TEST(TelemetryDeltas, AcceptsCompleteLists) {
  EXPECT_TRUE(complete({ 1, LPP_DIGITAL_INPUT, 1 }));
  EXPECT_TRUE(complete({ 1, LPP_VOLTAGE, 0, 10 }));
  EXPECT_TRUE(complete({ 1, LPP_VOLTAGE, 0, 10, 2, LPP_TEMPERATURE, 0, 5, 3, LPP_ENERGY, 0, 0, 0, 1 }));
  EXPECT_TRUE(complete({ 1, LPP_GPS, 0, 0, 1, 0, 0, 1, 0, 0, 1 }));
}

TEST(TelemetryDeltas, RejectsAValueThatIsCutOff) {
  EXPECT_FALSE(complete({ 1, LPP_VOLTAGE, 0 }));
  EXPECT_FALSE(complete({ 1, LPP_GPS, 0 }));
  EXPECT_FALSE(complete({ 1, LPP_GPS, 0, 0, 1, 0, 0, 1, 0, 0 }));
  // the last entry starts inside the 14 bytes that are stored, but ends after them
  EXPECT_FALSE(complete({ 1, LPP_VOLTAGE, 0, 10, 2, LPP_VOLTAGE, 0, 10, 3, LPP_GPS, 0, 0, 1, 0 }));
}

TEST(TelemetryDeltas, RejectsAnEmptyList) {
  EXPECT_FALSE(complete({}));
  EXPECT_FALSE(complete({ 1, LPP_VOLTAGE }));
}

TEST(TelemetryDeltas, RejectsAPartialEntryAfterACompleteOne) {
  EXPECT_FALSE(complete({ 1, LPP_DIGITAL_INPUT, 1, 2 }));
  EXPECT_FALSE(complete({ 1, LPP_DIGITAL_INPUT, 1, 2, LPP_VOLTAGE }));
  EXPECT_TRUE(complete({ 1, LPP_DIGITAL_INPUT, 1, 2, LPP_VOLTAGE, 0, 10 }));
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
