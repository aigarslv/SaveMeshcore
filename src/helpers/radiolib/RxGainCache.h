#pragma once

class RxGainCache {
public:
  void record(bool, bool) { }
  bool isKnown() const { return false; }
  bool requestedOr(bool hardware_value) const { return hardware_value; }
};
