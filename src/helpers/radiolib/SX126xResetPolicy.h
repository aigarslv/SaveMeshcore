#pragma once

#include "SX126xReset.h"

inline bool resetSX126xAGC(SX126x* radio, bool rx_boost_gain, bool agc_lockup_bit) {
  sx126xResetAGC(radio, rx_boost_gain, agc_lockup_bit);
  return true;
}
