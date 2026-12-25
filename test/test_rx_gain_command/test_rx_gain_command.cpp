#include <gtest/gtest.h>

#include <stdio.h>
#include <stdlib.h>
#include <string>

// Arduino core functions that the native mocks do not have.
static char* ltoa(long value, char* out, int) { sprintf(out, "%ld", value); return out; }
#define constrain(v, low, high) ((v) < (low) ? (low) : ((v) > (high) ? (high) : (v)))

#include "helpers/TxtDataHelpers.cpp"
#include "helpers/CommonRadioPrefs.cpp"

MockRadioDriver radio_driver;

namespace {

class TestRadioPrefs : public CommonRadioPrefs {
public:
  uint8_t gain = 1;

  uint8_t getRxGain() const override { return gain; }
  void setRxGain(uint8_t g) override { gain = g; markDirty(); }

  float getFreq() const override { return 0; }
  void setFreq(float) override { }
  float getBandwidth() const override { return 0; }
  void setBandwidth(float) override { }
  uint8_t getSpreadFactor() const override { return 0; }
  void setSpreadFactor(uint8_t) override { }
  uint8_t getCodingRate() const override { return 0; }
  void setCodingRate(uint8_t) override { }
  float getAirtimeFactor() const override { return 0; }
  void setAirtimeFactor(float) override { }
  bool isCadEnabled() const override { return false; }
  void setCadEnabled(bool) override { }
  uint8_t getIntThresh() const override { return 0; }
  void setIntThresh(uint8_t) override { }
  int8_t getTxPower() const override { return 0; }
  void setTxPower(int8_t) override { }
  float getRxDelay() const override { return 0; }
  void setRxDelay(float) override { }
  uint16_t getAgcResetInt() const override { return 0; }
  void setAgcResetInt(uint16_t) override { }
  uint8_t getHashMode() const override { return 0; }
  void setHashMode(uint8_t) override { }
  uint8_t getMultiAcks() const override { return 0; }
  void setMultiAcks(uint8_t) override { }
  float getFloodTxDelay() const override { return 0; }
  void setFloodTxDelay(float) override { }
  float getDirectTxDelay() const override { return 0; }
  void setDirectTxDelay(float) override { }
  uint8_t getFEMRxGain() const override { return 0; }
  void setFEMRxGain(uint8_t) override { }
  uint8_t getFEMTxGain() const override { return 0; }
  void setFEMTxGain(uint8_t) override { }

protected:
  void structure() override { }
};

class RxGainCommand : public ::testing::Test {
protected:
  void SetUp() override { radio_driver = MockRadioDriver(); }
  std::string run(const char* command) {
    char reply[160] = "";
    EXPECT_TRUE(prefs.handleCommand(command, 0, reply));
    return reply;
  }
  TestRadioPrefs prefs;
};

TEST_F(RxGainCommand, RefusedChangeIsNotSaved) {
  radio_driver.accept_rx_gain = false;
  EXPECT_EQ(run("set radio.rxgain off"), "Error: unsupported");
  EXPECT_EQ(prefs.gain, 1);
  EXPECT_FALSE(prefs.isDirty());
}

TEST_F(RxGainCommand, AcceptedChangeIsSaved) {
  EXPECT_EQ(run("set radio.rxgain off"), "OK");
  EXPECT_EQ(prefs.gain, 0);
  EXPECT_TRUE(prefs.isDirty());
}

TEST_F(RxGainCommand, UnchangedValueReachesTheRadioWithoutASave) {
  EXPECT_EQ(run("set radio.rxgain on"), "OK");
  EXPECT_EQ(radio_driver.rx_gain_calls, 1);
  EXPECT_FALSE(prefs.isDirty());
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
