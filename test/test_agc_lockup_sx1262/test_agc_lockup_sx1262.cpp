#include <gtest/gtest.h>

#include <Arduino.h>
#include <RadioLib.h>

struct MockSerial : public Stream {
  template<class T> void println(T) { }
} Serial;

#define LORA_FREQ 869.618f
#define LORA_BW 62.5f
#define LORA_SF 8
#define LORA_TX_POWER 22

#include "helpers/radiolib/CustomSX1262.h"

TEST(AgcLockupSX1262, SetsOnlyBitZero) {
  CustomSX1262 radio(nullptr);
  radio.registers[0x8B5] = 0x94;

  EXPECT_TRUE(radio.applyAgcLockupFix());
  EXPECT_EQ(radio.registers[0x8B5], 0x95);
}

TEST(AgcLockupSX1262, FailedReadWritesNothing) {
  CustomSX1262 radio(nullptr);
  radio.registers[0x8B5] = 0x94;
  radio.read_result = RADIOLIB_ERR_SPI_CMD_TIMEOUT;

  EXPECT_FALSE(radio.applyAgcLockupFix());
  EXPECT_EQ(radio.register_writes, 0);
  EXPECT_EQ(radio.registers[0x8B5], 0x94);
}

TEST(AgcLockupSX1262, FailedWriteIsReported) {
  CustomSX1262 radio(nullptr);
  radio.write_result = RADIOLIB_ERR_SPI_CMD_FAILED;

  EXPECT_FALSE(radio.applyAgcLockupFix());
}

TEST(AgcLockupSX1262, StartupSurvivesAFailedRead) {
  CustomSX1262 radio(nullptr);
  radio.read_result = RADIOLIB_ERR_SPI_CMD_TIMEOUT;

  EXPECT_TRUE(radio.std_init());   // the periodic AGC reset applies the bit later
  EXPECT_EQ(radio.register_writes, 0);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
