#pragma once

#include <RadioLib.h>

// Full receiver reset for LR11x0-family chips (LR1110, LR1120, LR1121).
// Warm sleep powers down analog, calibrate(0x3F) refreshes all calibration blocks,
// then re-applies RX settings that calibration may reset. Every step is attempted so a
// transient earlier failure cannot prevent restoration of the requested boosted-gain mode.
inline bool lr11x0ResetAGC(LR11x0* radio, float freqMHz, bool rx_boost_gain) {
  bool success = true;
  if (radio->sleep(true, 0) != RADIOLIB_ERR_NONE) success = false;
  if (radio->standby(RADIOLIB_LR11X0_STANDBY_RC, true) != RADIOLIB_ERR_NONE) success = false;
  if (radio->calibrate(RADIOLIB_LR11X0_CALIBRATE_ALL) != RADIOLIB_ERR_NONE) success = false;

  // calibrate(0x3F) defaults image calibration to the 902-928MHz band.
  // Re-calibrate for the actual operating frequency (band=4MHz matches RadioLib default).
  if (radio->calibrateImageRejection(freqMHz - 4.0f, freqMHz + 4.0f)
      != RADIOLIB_ERR_NONE) {
    success = false;
  }

  // Always attempt this even after an earlier failure; calibration may have reset the gain.
  if (radio->setRxBoostedGainMode(rx_boost_gain) != RADIOLIB_ERR_NONE) success = false;
  return success;
}
