#pragma once

#include <stdint.h>

class RxGainCache {
  int8_t _requested;

public:
  RxGainCache() : _requested(-1) { }

  void record(bool requested, bool succeeded) {
    if (succeeded) _requested = requested ? 1 : 0;
  }

  bool isKnown() const { return _requested >= 0; }

  bool requestedOr(bool hardware_value) const {
    return isKnown() ? _requested != 0 : hardware_value;
  }
};
