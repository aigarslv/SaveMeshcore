#pragma once

#include <Packet.h>

// Forwarding filters. These are local drop decisions only: nothing is added to
// or changed in a packet. Each filter is on by default and the operator can
// turn it off (filter 1byte off, filter data off).

namespace savemesh {

static_assert(PAYLOAD_TYPE_GRP_DATA == 0x06, "Review the data filter for the new GRP_DATA value");
static_assert(PAYLOAD_TYPE_TRACE == 0x09, "Review the TRACE exemption for the new TRACE value");
static_assert(PAYLOAD_TYPE_RAW_CUSTOM == 0x0F, "Review the data filter for the new RAW_CUSTOM value");

// When enabled, drops any packet, flood or direct, whose path uses 1-byte
// hashes. There is no exemption by payload type, only hash size detection.
// getPathHashSize() reports 1 for path_len == 0, so a zero-hop packet looks
// like a 1-byte packet. Requiring getPathHashCount() > 0 keeps zero-hop
// packets (including all 2-byte-mode neighbour traffic) forwardable. For a
// direct packet the path is the remaining route, so count > 0 means it still
// has hops to travel in 1-byte hashes.
//
// TRACE is never dropped. A direct TRACE appends SNR bytes to its path
// (src/Mesh.cpp:42-64), so its path-length bits do not describe hash size,
// and dropping traces would break traceroutes. No other type is exempt.
//
// A login (ANON_REQ) addressed to this repeater is delivered before
// forwarding is considered, so it is unaffected. Only forwarding a 1-byte
// login toward another repeater is dropped.
inline bool shouldDropOneByte(const mesh::Packet* packet, bool enabled) {
  if (!enabled) return false;
  if (packet->getPayloadType() == PAYLOAD_TYPE_TRACE) return false;
  if (packet->getPathHashCount() == 0) return false;
  return packet->getPathHashSize() == 1;
}

inline bool shouldDropData(const mesh::Packet* packet, bool enabled) {
  if (!enabled) return false;
  uint8_t type = packet->getPayloadType();
  // getPayloadType() is a 4-bit value, so this covers reserved 0x0C-0x0E
  // and RAW_CUSTOM 0x0F.
  return type == PAYLOAD_TYPE_GRP_DATA || type >= 0x0C;
}

}
