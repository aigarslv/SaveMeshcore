#pragma once

#include <stdint.h>

// Stand-in for a board's target.h: only what helpers/CommonRadioPrefs.cpp uses.

struct MockRadioDriver {
  bool accept_rx_gain = true;
  int rx_gain_calls = 0;

  bool setRxBoostedGainMode(bool) {
    rx_gain_calls++;
    return accept_rx_gain;
  }
  void setTxPower(int8_t) { }
};

extern MockRadioDriver radio_driver;
