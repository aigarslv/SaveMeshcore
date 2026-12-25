#pragma once

#include "SX126xSafeResetAGC.h"

inline bool resetSX126xAGC(SX126x* radio, bool rx_boost_gain, bool agc_lockup_bit) {
  return sx126xSafeResetAGC(radio, rx_boost_gain, agc_lockup_bit);
}
