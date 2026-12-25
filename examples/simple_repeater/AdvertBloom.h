#pragma once
#include <stdint.h>
#include <string.h>
#include <new>
#include "CliParse.h"

namespace savemesh {

// One byte per Bloom cell. 255 = empty, 0 = written this hour.
// Never refresh a rejected advert. Keep history when the setting changes.
// The cell table is allocated once by allocate() (from MyMesh::begin, only when
// the relay interval is enabled) and freed by release(). Without a table,
// admit() lets every advert through and tick() does nothing.
class AdvertBloom {
  static constexpr uint32_t Hour = 3600000UL;
  static constexpr unsigned Cells = 8192;
  static constexpr unsigned Probes = 5;
  uint8_t* age = nullptr;
  uint32_t last = 0;
  bool allocation_failed = false;

  static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    return x ^ (x >> 16);
  }

public:
  static constexpr uint8_t DefaultHours = 40;

  AdvertBloom() = default;
  AdvertBloom(const AdvertBloom&) = delete;
  AdvertBloom& operator=(const AdvertBloom&) = delete;
  ~AdvertBloom() { release(); }

  // Allocates the empty table. Returns false if memory is not available.
  // Does nothing and returns true when already allocated.
  bool allocate(uint32_t now = 0) {
    if (age) return true;
    age = new (std::nothrow) uint8_t[Cells];
    if (!age) {
      allocation_failed = true;
      return false;
    }
    allocation_failed = false;
    memset(age, 255, Cells);
    last = now;
    return true;
  }

  void release() {
    delete[] age;
    age = nullptr;
    allocation_failed = false;
  }

  bool active() const { return age != nullptr; }
  bool allocationFailed() const { return allocation_failed; }

#ifdef SAVEMESH_ADVERT_BLOOM_TEST
  void simulateAllocationFailure() {
    release();
    allocation_failed = true;
  }
#endif

  // 0 or "off" (any case) disables the relay interval, otherwise 23-254 hours.
  static bool parseHours(const char* arg, uint16_t* hours) {
    uint8_t off;
    if (parseOnOff(arg, &off) && off == 0) { *hours = 0; return true; }
    return parseUnsigned(arg, hours) && (*hours == 0 || (*hours >= 23 && *hours <= 254));
  }

  // Called in loop even when traffic is quiet. Unsigned subtraction
  // handles millis() rollover. No array scan until an hour elapses.
  void tick(uint32_t now) {
    if (!age) return;
    uint32_t elapsed = now - last;
    if (elapsed < Hour) return;
    uint32_t steps = elapsed / Hour;
    last += steps * Hour;
    for (unsigned i = 0; i < Cells; ++i) {
      uint32_t next = age[i] + steps;
      age[i] = next >= 255 ? 255 : (uint8_t)next;
    }
  }

  // Call once, only for an otherwise eligible flood ADVERT.
  bool admit(const uint8_t* key, const uint8_t* localKey,
             uint8_t hours, uint32_t now) {
    if (!age) return true;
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
