#include <gtest/gtest.h>

#include "helpers/radiolib/SX126xAgcLockupFix.h"

// SX1268 and LLCC68 share this helper.

TEST(AgcLockupSX1268, SetsOnlyBitZero) {
  SX126x radio;
  radio.registers[0x8B5] = 0x94;

  EXPECT_TRUE(sx126xApplyAgcLockupFix(&radio));
  EXPECT_EQ(radio.registers[0x8B5], 0x95);
}

TEST(AgcLockupSX1268, FailedReadWritesNothing) {
  SX126x radio;
  radio.registers[0x8B5] = 0x94;
  radio.read_result = RADIOLIB_ERR_SPI_CMD_TIMEOUT;

  EXPECT_FALSE(sx126xApplyAgcLockupFix(&radio));
  EXPECT_EQ(radio.register_writes, 0);
  EXPECT_EQ(radio.registers[0x8B5], 0x94);
}

TEST(AgcLockupSX1268, FailedWriteIsReported) {
  SX126x radio;
  radio.write_result = RADIOLIB_ERR_SPI_CMD_FAILED;

  EXPECT_FALSE(sx126xApplyAgcLockupFix(&radio));
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
