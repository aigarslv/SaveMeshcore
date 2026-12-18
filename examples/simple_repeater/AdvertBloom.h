#pragma once
#include <stdint.h>
#include <string.h>
#include "CliParse.h"

namespace savemesh {

// One byte per Bloom cell. 255 = empty, 0 = written this hour.
// Never refresh a rejected advert. Keep history when the setting changes.
class AdvertBloom {
  static constexpr uint32_t Hour = 3600000UL;
  static constexpr unsigned Cells = 8192;
  static constexpr unsigned Probes = 5;
  uint8_t age[Cells];
  uint32_t last = 0;

  static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    return x ^ (x >> 16);
  }

public:
  static constexpr uint8_t DefaultHours = 40;

  AdvertBloom() { memset(age, 255, sizeof(age)); }

  static bool parseHours(const char* arg, uint16_t* hours) {
    return parseUnsigned(arg, hours) && *hours >= 24 && *hours <= 254;
  }

  // Called in loop even when traffic is quiet. Unsigned subtraction
  // handles millis() rollover. No array scan until an hour elapses.
  void tick(uint32_t now) {
    uint32_t elapsed = now - last;
    if (elapsed < Hour) return;
    uint32_t steps = elapsed / Hour;
    last += steps * Hour;
    for (auto& a : age) {
      uint32_t next = a + steps;
      a = next >= 255 ? 255 : (uint8_t)next;
    }
  }

  // Call once, only for an otherwise eligible flood ADVERT.
  bool admit(const uint8_t* key, const uint8_t* localKey,
             uint8_t hours, uint32_t now) {
    tick(now);
    // Salt per repeater so neighbouring repeaters need not share collisions.
    uint32_t hash = 2166136261U;
    for (unsigned i = 0; i < 32; ++i) {
      hash = (hash ^ localKey[i]) * 16777619U;
      hash = (hash ^ key[i]) * 16777619U;
    }
    uint16_t pos[Probes];
    bool seen = true;
    for (unsigned i = 0; i < Probes; ++i) {
      pos[i] = mix(hash + i * 0x9e3779b9U) & (Cells - 1);
      // The first hour boundary may arrive immediately after insertion.
      if (age[pos[i]] > hours) seen = false;
    }
    if (seen) return false;
    for (auto p : pos) age[p] = 0;
    return true;
  }
};
} // namespace savemesh
