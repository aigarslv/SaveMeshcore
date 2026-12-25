#pragma once

#include <RadioLib.h>

// SaveMeshcore: sx126xResetAGC() from SX126xReset.h plus the fixes of two MeshCore pull requests
// that were still open when this was added:
//   meshcore-dev/MeshCore#4068 (Marcel Verdult): make sure the chip woke up after SetSleep
//   meshcore-dev/MeshCore#3749 (Olexandr Tyshchenko): let calibration finish before writing registers
// It is a separate copy on purpose: SX126xReset.h stays identical to upstream, so a MeshCore sync
// does not conflict and this file can be dropped once upstream has both fixes.
// See docs/upstream-patches.md

// After SetSleep the SX126x does not react to an NSS edge for a short time (about 135 us measured, the datasheet 13.1.1
// gives about 500 us). An edge in that window is lost: the chip then finishes going to sleep and keeps BUSY high, and
// every following command runs into the 1 s BUSY timeout (6 s for the whole reset). RadioLib waits delay(1) after
// SetSleep, which on tick based cores (Adafruit nRF52, 1024 Hz) can return after any time from 0 to 977 us.
// So wait a fixed time after SetSleep, then wake the chip and check BUSY; try again with a new NSS edge if it did not come up.
inline bool sx126xSafeWakeUp(SX126x* radio) {
  for (int attempt = 0; attempt < 3; attempt++) {
    radio->mod->SPIwriteStream(RADIOLIB_SX126X_CMD_NOP, NULL, 0, false, false);   // the NSS edge wakes the chip
    for (int i = 0; i < 60; i++) {   // warm start takes about 340 us, allow 3 ms
      if (!radio->mod->hal->digitalRead(radio->mod->getGpio())) return true;
      radio->mod->hal->delayMicroseconds(50);
    }
  }
  return false;
}

// agc_lockup_bit: set the 0x8B5 bit again after calibration (SX1262, SX1268, LLCC68).
// If the chip did not wake up or calibration did not finish, the registers are left alone;
// the next startReceive() wakes the chip and the next reset retries.
inline void sx126xSafeResetAGC(SX126x* radio, bool rx_boost_gain, bool agc_lockup_bit) {
  radio->sleep(true);
  radio->mod->hal->delayMicroseconds(1000);   // delay(1) in sleep() can be much shorter than 1 ms
  if (!sx126xSafeWakeUp(radio)) return;
  radio->standby(RADIOLIB_SX126X_STANDBY_RC, false);   // already awake

  uint8_t calData = RADIOLIB_SX126X_CALIBRATE_ALL;
  radio->mod->SPIwriteStream(RADIOLIB_SX126X_CMD_CALIBRATE, &calData, 1, true, false);
  radio->mod->hal->delay(5);
  uint32_t start = millis();
  while (radio->mod->hal->digitalRead(radio->mod->getGpio())) {
    if (millis() - start > 50) return;
    radio->mod->hal->yield();
  }

  // Calibrate(0x7F) defaults image calibration to 902-928MHz band.
  // Re-calibrate for the actual operating frequency.
  radio->calibrateImage(radio->freqMHz);
  // image calibration keeps running after BUSY drops; a register write in that
  // window can fail and stall the chip (same 50 ms wait as in Meshtastic)
  radio->mod->hal->delay(50);

#ifdef SX126X_DIO2_AS_RF_SWITCH
  radio->setDio2AsRfSwitch(SX126X_DIO2_AS_RF_SWITCH);
#endif
  // always reapply: the gain may have been changed at runtime even when no build default is set
  radio->setRxBoostedGainMode(rx_boost_gain);

#if !defined(SX126X_REGISTER_PATCH) || SX126X_REGISTER_PATCH
  if (agc_lockup_bit) {
    uint8_t r_data = 0;
    radio->readRegister(0x8B5, &r_data, 1);
    r_data |= 0x01;
    radio->writeRegister(0x8B5, &r_data, 1);
  }
#endif
}
