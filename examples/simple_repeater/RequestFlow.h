#pragma once

// Adapted from the PQ-mesh flow limiter by PQ (perquna), MIT licence; see licenses/PQ-mesh-license.txt and licenses/README.md.
// https://github.com/perquna/pq-mesh/blob/pqmesh-pq3.1/examples/simple_repeater/FlowLimiter.h
// SaveMeshcore adaptation: flood REQ and ANON_REQ only, optional autoflow,
// compact RAM-only state. No ACL bonuses, reporting or packet modifications.
// The cross-destination login sweep cap for ANON_REQ follows the concept of the
// "filter flow sweep" setting in PQ-mesh by PQ (perquna).
#include <stdint.h>
#include <string.h>
#include "CliParse.h"

namespace savemesh {

struct FlowSettings {
  uint8_t enabled = 1, automatic = 1;
  uint8_t reqBurst = 3, anonBurst = 4;
  uint16_t reqSeconds = 60, anonSeconds = 150;
  // Login sweep: one claimed sender key may reach at most sweepTargets
  // different destinations per sweepMinutes window. 0 targets = off.
  uint8_t sweepTargets = 10;
  uint16_t sweepMinutes = 60;

  // "<targets 0-16> <minutes 1-1440>"; "off" sets targets 0 and keeps minutes.
  bool setSweep(const char* text) {
    if (matchesValue(text, "off")) { sweepTargets = 0; return true; }
    unsigned targets = 0;
    if (*text < '0' || *text > '9') return false;
    while (*text >= '0' && *text <= '9') {
      targets = targets * 10 + (*text++ - '0');
      if (targets > 16) return false;
    }
    if (*text != ' ') return false;
    while (*text == ' ') ++text;
    uint16_t minutes;
    if (!parseUnsigned(text, &minutes) || !minutes || minutes > 1440) return false;
    sweepTargets = (uint8_t)targets;
    sweepMinutes = minutes;
    return true;
  }

  // A zero burst disables only this class, as in PQ-mesh.
  bool setRate(bool anon, const char* text) {
    unsigned burst = 0;
    if (*text < '0' || *text > '9') return false;
    while (*text >= '0' && *text <= '9') {
      burst = burst * 10 + (*text++ - '0');
      if (burst > 255) return false;
    }
    if (*text != ' ') return false;
    while (*text == ' ') ++text;
    uint16_t seconds;
    if (!parseUnsigned(text, &seconds) || !seconds || seconds > 3600) return false;
    (anon ? anonBurst : reqBurst) = (uint8_t)burst;
    (anon ? anonSeconds : reqSeconds) = seconds;
    return true;
  }
};

class RequestFlow {
public:
#if defined(STM32_PLATFORM) || defined(ARDUINO_ARCH_STM32)
  static constexpr unsigned Slots = 32;
  static constexpr unsigned SweepSlots = 16;
#else
  static constexpr unsigned Slots = 256;
  static constexpr unsigned SweepSlots = 64;
#endif
private:
  // payload starts with destination, followed by source byte or sender key.
  struct Entry {
    uint32_t due, last, mean, deviation;
    uint8_t id[7];
    uint8_t flags; // occupied, anonymous, then six bits for timing warmup
  };
  static_assert(sizeof(Entry) == 24, "Check flow memory budget");
  Entry table[Slots]{};
  // Login sweep: claimed sender key prefix and the distinct destinations seen
  // in its current window. count 0 = empty entry.
  struct Sweep {
    uint32_t start;
    uint8_t key[6];
    uint8_t count;
    uint8_t dest[16];
  };
  static_assert(sizeof(Sweep) == 28, "Check sweep memory budget");
  Sweep sweep[SweepSlots]{};
  enum : uint8_t { Used = 128, Anonymous = 64, Samples = 63 };
  // Kept shorter than the 0x40000000 ms gap after which gcra() restarts a flow.
  static constexpr uint32_t IdleMillis = 24UL * 60 * 60 * 1000;
  static constexpr uint32_t SweepMaxMillis = 1440UL * 60 * 1000;

  static bool regular(Entry& e, uint32_t gap) {
    unsigned n = e.flags & Samples;
    if (!n) {
      if (!gap) return false;
      e.mean = gap;
      e.deviation = gap / 2;
    } else {
      int32_t delta = (int32_t)gap - (int32_t)e.mean;
      e.mean += delta / 4;
      int32_t distance = delta < 0 ? -delta : delta;
      e.deviation += (distance - (int32_t)e.deviation) / 4;
    }
    if (n < 6) ++e.flags;
    return (e.flags & Samples) >= 6 && e.mean &&
           uint64_t(e.deviation) * 20 < uint64_t(e.mean) * 3;
  }

public:
  void clear() { memset(table, 0, sizeof(table)); memset(sweep, 0, sizeof(sweep)); }

  // Occupied flow entries and login sweep rows, for tests and diagnostics.
  unsigned flowsInUse() const { unsigned n = 0; for (auto& r : table) n += r.flags != 0; return n; }
  unsigned sweepRowsInUse() const { unsigned n = 0; for (auto& r : sweep) n += r.count != 0; return n; }

  // Housekeeping, about once an hour. Frees flow entries that carry no debt and
  // have been idle for a day, and login sweep rows whose window cannot still be
  // open (the longest window is 1440 minutes). Freed entries behave like new
  // ones, so this never changes what is forwarded. Elapsed time uses uint32
  // subtraction, so it is safe across the millis() rollover.
  void expire(uint32_t now) {
    for (auto& row : table) {
      if (!row.flags) continue;
      if ((int32_t)(row.due - now) <= 0 && now - row.last >= IdleMillis) row = Entry{};
    }
    for (auto& row : sweep) {
      if (row.count && now - row.start >= SweepMaxMillis) row = Sweep{};
    }
  }

  // Call once per distinct eligible request at the final forwarding gate.
  template<class PacketT>
  bool allow(const PacketT* packet, const FlowSettings& cfg, uint32_t now) {
    if (!cfg.enabled || !packet->isRouteFlood()) return true;
    const uint8_t type = packet->getPayloadType();
    const bool anon = type == 0x07; // ANON_REQ
    if (!anon && type != 0x00) return true; // REQ
    const uint8_t burst = anon ? cfg.anonBurst : cfg.reqBurst;
    if (!burst) return true;
    const unsigned len = anon ? 7 : 2;
    if (packet->payload_len < len) return false;
    // Sweep first, so a rejected login spends no GCRA budget. The destination
    // is recorded only after the GCRA check admits the packet.
    const uint8_t* key = packet->payload + 1;
    const uint8_t dest = packet->payload[0];
    const bool sweepOn = anon && cfg.sweepTargets;
    Sweep* hit = nullptr;
    if (sweepOn && !sweepAllows(key, dest, cfg, now, &hit)) return false;
    if (!gcra(packet, cfg, now, anon, burst, len)) return false;
    if (sweepOn) sweepRecord(hit, key, dest, cfg, now);
    return true;
  }

private:
  // True if the login may proceed. *hit is the key's entry, or null if none.
  bool sweepAllows(const uint8_t* key, uint8_t dest, const FlowSettings& cfg,
                   uint32_t now, Sweep** hit) {
    for (auto& row : sweep) {
      if (!row.count || memcmp(row.key, key, 6) != 0) continue;
      *hit = &row;
      if (sweepExpired(row, cfg, now)) return true;
      for (unsigned i = 0; i < row.count; i++)
        if (row.dest[i] == dest) return true;
      return row.count < cfg.sweepTargets;
    }
    return true;
  }

  static bool sweepExpired(const Sweep& row, const FlowSettings& cfg, uint32_t now) {
    return now - row.start >= uint32_t(cfg.sweepMinutes) * 60000U;
  }

  void sweepRecord(Sweep* row, const uint8_t* key, uint8_t dest,
                   const FlowSettings& cfg, uint32_t now) {
    if (!row) {
      // Free entry, else the one with the oldest window start.
      uint32_t oldest = 0;
      row = sweep;
      for (auto& r : sweep) {
        if (!r.count) { row = &r; break; }
        const uint32_t age = now - r.start;
        if (age > oldest) { oldest = age; row = &r; }
      }
      memcpy(row->key, key, 6);
      row->count = 0;
      row->start = now;
    } else if (sweepExpired(*row, cfg, now)) {
      row->count = 0;
      row->start = now;
    }
    for (unsigned i = 0; i < row->count; i++)
      if (row->dest[i] == dest) return;
    if (row->count < sizeof(row->dest)) row->dest[row->count++] = dest;
  }

  template<class PacketT>
  bool gcra(const PacketT* packet, const FlowSettings& cfg, uint32_t now,
            bool anon, uint8_t burst, unsigned len) {
    const uint8_t kind = Used | (anon ? Anonymous : 0);
    Entry* slot = nullptr;       // existing flow, else the free or evicted slot
    Entry* idle = nullptr;       // oldest entry that is not throttled
    Entry* any = table;          // oldest entry overall
    uint32_t idleAge = 0, anyAge = 0;
    bool found = false;
    for (auto& row : table) {
      // expire() can leave gaps, so keep scanning for an existing flow.
      if (!row.flags) { if (!slot) slot = &row; continue; }
      if ((row.flags & (Used | Anonymous)) == kind &&
          memcmp(row.id, packet->payload, len) == 0) {
        slot = &row;
        found = true;
        break;
      }
      // Full table: keep entries that carry debt, evict the oldest without.
      const uint32_t age = now - row.last;
      if (age > anyAge) { anyAge = age; any = &row; }
      if ((int32_t)(row.due - now) <= 0 && (!idle || age > idleAge)) { idleAge = age; idle = &row; }
    }
    if (!slot) slot = idle ? idle : any;

    Entry& e = *slot;
    uint32_t gap = now - e.last;
    if (!found || gap > 0x40000000UL) {
      e = Entry{};
      e.flags = kind;
      memcpy(e.id, packet->payload, len);
      e.due = now;
      gap = 0;
    }
    e.last = now;
    const bool slow = cfg.automatic && regular(e, gap);
    // GCRA: the base period sets burst tolerance. Automated traffic
    // advances the virtual schedule by twice that period per admission.
    const uint32_t period = uint32_t(anon ? cfg.anonSeconds : cfg.reqSeconds) * 1000U;
    const int32_t ahead = (int32_t)(e.due - now);
    if (ahead > 0 && uint32_t(ahead) > (burst - 1U) * period) return false;
    e.due = (ahead > 0 ? e.due : now) + (slow ? 2U : 1U) * period;
    return true;
  }
};
} // namespace savemesh
