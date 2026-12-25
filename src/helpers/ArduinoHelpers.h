#pragma once

#include <Mesh.h>
#include <Arduino.h>
#include "MonotonicCounter.h"

/**
 * Monotonic elapsed-time accumulator that is wrap-safe on every platform.
 *
 * On the Adafruit nRF52 core, millis() is tick2ms(xTaskGetTickCount()): a 32-bit
 * FreeRTOS tick counter at configTICK_RATE_HZ (1024 Hz) scaled by 1000/1024. So
 * millis() wraps at 2^32 * 1000 / 1024 = 4,194,304,000 ms (48.544 days), NOT at
 * 2^32 ms. A uint32 subtraction across that wrap yields a phantom
 * 2^32 - 4,194,304,000 = 100,663,296 ms (27 h 57 m 43 s) of elapsed time.
 * Measuring in raw ticks, which really do wrap at 2^32, is exact.
 */
class MonotonicMillis {
  MonotonicCounter _elapsed;

  static uint32_t currentTick() {
#if defined(NRF52_PLATFORM)
    return xTaskGetTickCount();
#else
    return millis();
#endif
  }

public:
  MonotonicMillis() : _elapsed(currentTick()) { }

  void reset() { _elapsed.reset(currentTick()); }

  void update() { _elapsed.update(currentTick()); }

  uint64_t getMillis() const {
#if defined(NRF52_PLATFORM)
    return _elapsed.getMillis(configTICK_RATE_HZ);
#else
    return _elapsed.getTicks();
#endif
  }
};

class VolatileRTCClock : public mesh::RTCClock {
  uint32_t base_time;
  MonotonicMillis elapsed;
public:
  VolatileRTCClock() { base_time = 1715770351; }   // 15 May 2024, 8:50pm
  uint32_t getCurrentTime() override { return base_time + elapsed.getMillis() / 1000; }
  void setCurrentTime(uint32_t time) override { base_time = time; elapsed.reset(); }

  void tick() override { elapsed.update(); }
};

class ArduinoMillis : public mesh::MillisecondClock {
#if defined(NRF52_PLATFORM)
  MonotonicMillis elapsed;
#endif
public:
  unsigned long getMillis() override {
#if defined(NRF52_PLATFORM)
    elapsed.update();
    return (unsigned long)elapsed.getMillis();
#else
    return millis();
#endif
  }
};

class StdRNG : public mesh::RNG {
public:
  void begin(long seed) { randomSeed(seed); }
  void random(uint8_t* dest, size_t sz) override {
    for (int i = 0; i < sz; i++) {
      dest[i] = (::random(0, 256) & 0xFF);
    }
  }
};
