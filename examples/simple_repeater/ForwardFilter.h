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
//
// Floods: Mesh::sendFlood encodes the sender's hash size at zero hops
// (setPathHashSizeAndCount(size, 0)), so a 2-byte zero-hop flood has path_len
// 0x40 and a 3-byte one 0x80. Only a 1-byte sender produces path_len 0x00.
// getPathHashSize() == 1 is therefore reliable at any hop count, including
// zero, and 1-byte floods are dropped immediately.
//
// Direct: Mesh::sendZeroHop always writes path_len 0, whatever the sender's
// hash mode, so a zero-hop direct packet carries no size information (and is
// never forwarded anyway). It is not judged. For a direct packet with hops the
// path is the remaining route, so count > 0 with size 1 means it still has
// hops to travel in 1-byte hashes.
//
// TRACE is never dropped. A direct TRACE appends SNR bytes to its path
// (src/Mesh.cpp:42-64), so its path-length bits do not describe hash size,
// and dropping traces would break traceroutes. No other type is exempt.
//
// Floods with 1-byte hashes are also dropped on receive (see
// shouldDropOnReceive) before local processing, including logins (ANON_REQ).
// Only zero-hop DIRECT packets (path_len 0, written by sendZeroHop regardless
// of mode) are not judged, so a 1-byte client reaches this repeater only via a
// known zero-hop direct route.
inline bool shouldDropOneByte(const mesh::Packet* packet, bool enabled) {
  if (!enabled) return false;
  if (packet->getPayloadType() == PAYLOAD_TYPE_TRACE) return false;
  if (packet->isRouteFlood()) return packet->getPathHashSize() == 1;
  return packet->getPathHashCount() > 0 && packet->getPathHashSize() == 1;
}

inline bool shouldDropData(const mesh::Packet* packet, bool enabled) {
  if (!enabled) return false;
  uint8_t type = packet->getPayloadType();
  // getPayloadType() is a 4-bit value, so this covers reserved 0x0C-0x0E
  // and RAW_CUSTOM 0x0F.
  return type == PAYLOAD_TYPE_GRP_DATA || type >= 0x0C;
}

// Receive-side check, run at the top of MyMesh::onRecvPacket before any local
// processing. The repeater answers a flood request using the request's hash
// size (sendFloodReply with getPathHashSize()), and floods it originates do not
// pass through allowPacketForward, so without this a 1-byte flood login or
// status request makes the repeater send a 1-byte flood reply. Floods with 1-byte
// hashes are therefore dropped before local processing, including logins. Only
// zero-hop DIRECT packets (path_len 0, written by sendZeroHop regardless of
// mode) are not judged, so a 1-byte client reaches this repeater only via a
// known zero-hop direct route. TRACE always passes the 1-byte part.
inline bool shouldDropOnReceive(const mesh::Packet* packet, bool filter_1byte, bool filter_data) {
  return shouldDropOneByte(packet, filter_1byte) || shouldDropData(packet, filter_data);
}

// Hash size for a flood reply. A zero-hop direct request always reads as
// 1-byte (sendZeroHop writes path_len 0), so replying with the request's size
// would send a 1-byte flood. Use at least the repeater's own size
// (own_mode + 1, mode 0..2); a larger requested size is kept. Result is 1..3.
inline uint8_t replyHashSize(uint8_t requested, uint8_t own_mode) {
  uint8_t own = own_mode > 2 ? 3 : own_mode + 1;
  uint8_t size = requested > own ? requested : own;
  if (size < 1) size = 1;
  return size > 3 ? 3 : size;
}

}
