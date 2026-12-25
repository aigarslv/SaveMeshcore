#pragma once

#include <RadioLib.h>

// SaveMeshcore: sx126xResetAGC() from SX126xReset.h plus the fixes of two MeshCore pull requests
// that were still open when this was added:
//   meshcore-dev/MeshCore#4068 (Marcel Verdult): make sure the chip woke up after SetSleep
//   meshcore-dev/MeshCore#3749 (Olexandr Tyshchenko): let calibration finish before writing registers
// It is a separate copy on purpose: SX126xReset.h stays identical to upstream, so a MeshCore sync
// does not conflict and this file can be dropped once upstream has both fixes.
// See docs/upstream-patches.md

inline bool sx126xIsResponsive(SX126x* radio) {
  return !radio->mod->hal->digitalRead(radio->mod->getGpio());
}

// After SetSleep the SX126x does not react to an NSS edge for a short time (about 135 us measured,
// while datasheet 13.1.1 gives about 500 us). An edge in that window is lost: the chip then finishes
// going to sleep and keeps BUSY high, and every following command runs into the 1 s BUSY timeout
// (6 s for the whole reset). RadioLib waits delay(1) after SetSleep, which on tick based cores
// (Adafruit nRF52, 1024 Hz) can return after any time from 0 to 977 us. So wait a fixed time after
// SetSleep, then wake the chip and check BUSY; try again with a new NSS edge if it did not come up.
inline bool sx126xSafeWakeUp(SX126x* radio) {
  for (int attempt = 0; attempt < 3; attempt++) {
    // The response to the wake-up NOP is not reliable while the chip is leaving sleep. BUSY is the
    // confirmation that matters here, matching RadioLib's own standby wake-up sequence.
    (void)radio->mod->SPIwriteStream(RADIOLIB_SX126X_CMD_NOP, NULL, 0, false, false);
    for (int i = 0; i < 60; i++) {   // warm start takes about 340 us, allow 3 ms
      if (sx126xIsResponsive(radio)) return true;
      radio->mod->hal->delayMicroseconds(50);
    }
  }
  return false;
}

// Calibration can reset both settings. Attempt every restoration that is safe while BUSY is low.
inline bool sx126xRestoreReceiverSettings(SX126x* radio, bool rx_boost_gain,
                                          bool agc_lockup_bit) {
  if (!sx126xIsResponsive(radio)) return false;

  bool success = true;
  if (radio->setRxBoostedGainMode(rx_boost_gain) != RADIOLIB_ERR_NONE) success = false;

#if !defined(SX126X_REGISTER_PATCH) || SX126X_REGISTER_PATCH
  if (agc_lockup_bit) {
    if (!sx126xIsResponsive(radio)) return false;
    uint8_t r_data = 0;
    if (radio->readRegister(0x8B5, &r_data, 1) != RADIOLIB_ERR_NONE) {
      success = false;
    } else {
      r_data |= 0x01;
      if (radio->writeRegister(0x8B5, &r_data, 1) != RADIOLIB_ERR_NONE) success = false;
    }
  }
#else
  (void)agc_lockup_bit;
#endif
  return success;
}

inline bool sx126xResetFailedAfterCalibration(SX126x* radio, bool rx_boost_gain,
                                              bool agc_lockup_bit) {
  (void)sx126xRestoreReceiverSettings(radio, rx_boost_gain, agc_lockup_bit);
  return false;
}

// agc_lockup_bit reapplies the 0x8B5 patch after calibration on discrete SX1262, SX1268 and LLCC68
// chips. STM32WL callers pass false. A failure after calibration best-effort restores the requested
// gain and register patch before startReceive() recovers reception. A wake failure returns directly:
// calibration has not changed either setting, and doomed register writes each carry a long timeout.
inline bool sx126xSafeResetAGC(SX126x* radio, bool rx_boost_gain, bool agc_lockup_bit) {
  if (radio->sleep(true) != RADIOLIB_ERR_NONE) return false;
  radio->mod->hal->delayMicroseconds(1000);   // delay(1) in sleep() can be much shorter than 1 ms
  if (!sx126xSafeWakeUp(radio)) return false;
  if (radio->standby(RADIOLIB_SX126X_STANDBY_RC, false) != RADIOLIB_ERR_NONE) return false;

  uint8_t calData = RADIOLIB_SX126X_CALIBRATE_ALL;
  if (radio->mod->SPIwriteStream(RADIOLIB_SX126X_CMD_CALIBRATE, &calData, 1, true, false)
      != RADIOLIB_ERR_NONE) {
    return sx126xResetFailedAfterCalibration(radio, rx_boost_gain, agc_lockup_bit);
  }
  radio->mod->hal->delay(5);
  for (int i = 0; i < 1000 && !sx126xIsResponsive(radio); i++) {
    radio->mod->hal->delayMicroseconds(50);   // allow calibration up to another 50 ms
    radio->mod->hal->yield();
  }
  if (!sx126xIsResponsive(radio)) {
    return sx126xResetFailedAfterCalibration(radio, rx_boost_gain, agc_lockup_bit);
  }

  // Calibrate(0x7F) defaults image calibration to the 902-928MHz band.
  // Re-calibrate for the actual operating frequency.
  int16_t image_status = radio->calibrateImage(radio->freqMHz);
  // Image calibration keeps running after BUSY drops. Wait before any restoration, including on an
  // error response because the command may still have started calibration.
  radio->mod->hal->delay(50);
  if (image_status != RADIOLIB_ERR_NONE) {
    return sx126xResetFailedAfterCalibration(radio, rx_boost_gain, agc_lockup_bit);
  }

#ifdef SX126X_DIO2_AS_RF_SWITCH
  if (radio->setDio2AsRfSwitch(SX126X_DIO2_AS_RF_SWITCH) != RADIOLIB_ERR_NONE) {
    return sx126xResetFailedAfterCalibration(radio, rx_boost_gain, agc_lockup_bit);
  }
#endif

  return sx126xRestoreReceiverSettings(radio, rx_boost_gain, agc_lockup_bit);
}
