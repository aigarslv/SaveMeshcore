#pragma once

#include <stdint.h>

// Accumulates a wrapping 32-bit counter without assuming that one tick is one millisecond.
class MonotonicCounter {
  uint64_t _elapsed_ticks;
  uint32_t _previous_tick;

public:
  explicit MonotonicCounter(uint32_t initial_tick = 0)
    : _elapsed_ticks(0), _previous_tick(initial_tick) { }

  void reset(uint32_t current_tick) {
    _elapsed_ticks = 0;
    _previous_tick = current_tick;
  }

  void update(uint32_t current_tick) {
    _elapsed_ticks += (uint32_t)(current_tick - _previous_tick);
    _previous_tick = current_tick;
  }

  uint64_t getTicks() const { return _elapsed_ticks; }

  uint64_t getMillis(uint32_t ticks_per_second) const {
    return (_elapsed_ticks / ticks_per_second) * 1000
        + ((_elapsed_ticks % ticks_per_second) * 1000) / ticks_per_second;
  }
};
