#pragma once

#include <RadioLib.h>

#ifndef SX126X_REGISTER_PATCH
  #define SX126X_REGISTER_PATCH 1
#endif

// SaveMeshcore: the same register bit that CustomSX1262::applyAgcLockupFix() sets, for the
// other discrete SX126x chips (SX1268, LLCC68). Only the SX1262 has been measured upstream.
// Needed after every init and after every Calibrate(0x7F), which can clear the bit.
// Build with -D SX126X_REGISTER_PATCH=0 to disable.
inline void sx126xApplyAgcLockupFix(SX126x* radio) {
#if SX126X_REGISTER_PATCH
  uint8_t r_data = 0;
  radio->readRegister(0x8B5, &r_data, 1);
  r_data |= 0x01;
  radio->writeRegister(0x8B5, &r_data, 1);
#endif
}
