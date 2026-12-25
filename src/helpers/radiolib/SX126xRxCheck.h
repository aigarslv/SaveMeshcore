#pragma once

#include <RadioLib.h>

// SaveMeshcore: true if an SX126x that should be receiving reports standby or synthesizer mode.
// Any other answer, including a garbled one, counts as "still receiving".
inline bool sx126xRxStopped(SX126x* radio) {
  switch (radio->getStatus() & 0x70) {   // bits 6:4 = chip mode
    case RADIOLIB_SX126X_STATUS_MODE_STDBY_RC:
    case RADIOLIB_SX126X_STATUS_MODE_STDBY_XOSC:
    case RADIOLIB_SX126X_STATUS_MODE_FS:
      return true;
    default:
      return false;
  }
}
