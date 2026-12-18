#pragma once

// Adapted from the PQ-mesh flow limiter by PQ (perquna), MIT licence; see licenses/PQ-mesh-license.txt and licenses/README.md.
// https://github.com/perquna/pq-mesh/blob/pqmesh-pq3.1/examples/simple_repeater/FlowLimiter.h
// SaveMeshcore adaptation: flood REQ and ANON_REQ only, optional autoflow,
// compact RAM-only state. No ACL bonuses, reporting or packet modifications.
#include <stdint.h>
#include <string.h>
#include "CliParse.h"

namespace savemesh {

struct FlowSettings {
  uint8_t enabled = 1, automatic = 1;
  uint8_t reqBurst = 3, anonBurst = 4;
  uint16_t reqSeconds = 60, anonSeconds = 150;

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
#else
  static constexpr unsigned Slots = 128;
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
  enum : uint8_t { Used = 128, Anonymous = 64, Samples = 63 };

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
  void clear() { memset(table, 0, sizeof(table)); }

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
    const uint8_t kind = Used | (anon ? Anonymous : 0);
    Entry* slot = table;
    uint32_t oldest = 0;
    bool found = false;
    for (auto& row : table) {
      // Only a full clear creates empty slots. Entries are never deleted.
      if (!row.flags) { slot = &row; break; }
      if ((row.flags & (Used | Anonymous)) == kind &&
          memcmp(row.id, packet->payload, len) == 0) {
        slot = &row;
        found = true;
        break;
      }
      const uint32_t age = now - row.last;
      if (age > oldest) { oldest = age; slot = &row; }
    }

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
