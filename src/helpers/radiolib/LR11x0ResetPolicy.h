#pragma once

#include "LR11x0Reset.h"

inline bool resetLR11x0AGC(LR11x0* radio, float freq_mhz, bool rx_boost_gain) {
  lr11x0ResetAGC(radio, freq_mhz, rx_boost_gain);
  return true;
}
