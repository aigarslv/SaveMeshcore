# SaveMeshcore repeater CLI reference

This page documents the commands and limits SaveMeshcore adds to MeshCore repeater
firmware. Everything else is in the upstream [CLI Commands](./cli_commands.md)
reference, which this fork leaves unchanged so official releases merge cleanly.
Where the two disagree, this page applies to SaveMeshcore repeaters.

## Enforced repeater settings

At every boot, out-of-policy values are repaired and saved before the radio and
advert timers start. CLI values outside these limits are rejected without
changing anything.

| Setting | Allowed | Default | Boot repair |
| --- | --- | --- | --- |
| `path.hash.mode` | `1` (2-byte) or `2` (3-byte) | `1` | `0` (1-byte) becomes `1`; `2` is kept |
| `multi.acks` | `1` | `1` | any other value becomes `1` |
| `loop.detect` | `minimal`, `moderate`, `strict` | `minimal` | `off` becomes `minimal` |
| `advert.interval` | `0` | `0` | any non-zero value becomes `0` |
| `flood.advert.interval` | `0`, or `47`-`168` hours | `47` | `1`-`46` becomes `47`; `0` is kept |

These settings keep their upstream meaning:

- `path.hash.mode` sets the path hash size the repeater uses for its own adverts.
  It does not change which hash sizes it forwards.
- `multi.acks 1` sends one extra multi-ACK in addition to the normal ACK.
- `loop.detect` thresholds are described in the upstream reference.

## Packet filters

#### View all repeater filters
**Usage:**
- `filter`

**Example reply:** `> 1byte on, data on, public off`

**Note:** Shows the state of every SaveMeshcore filter in one reply, so all of them can be checked with a single remote request.

---

#### Filter packets with 1-byte path hashes
**Usage:**
- `filter 1byte`
- `filter 1byte on`
- `filter 1byte off`

**Default:** `on`

**Why:** A 1-byte hash is the first byte of a repeater's public key, so about 1 repeater in 256 shares any given value. With 200 repeaters in range, a given hash is shared by 0.8 other repeaters on average; with 2-byte hashes that falls to 0.003. A 1-byte path entry therefore cannot identify which repeater a packet went through, and an advert's 1-byte path matches several repeaters. With 2-byte or 3-byte hashes a repeater in a path can be pinpointed. That is what path-based decisions need, such as blocking one upstream repeater or tracing a route. Dropping 1-byte traffic is meant to improve overall mesh health and trackability: with unambiguous paths, a flooding or misbehaving node can be traced to the repeaters it travels through. The effect grows as more repeaters drop 1-byte traffic. Airtime is a secondary reason: 1-byte packets are slightly shorter, not longer.

**Note:** When `on`, the repeater does not forward any packet, flood or direct, whose path uses 1-byte hashes and has at least one hop. These are exceptions that are still forwarded:

- Zero-hop packets (no path yet). A packet with no path reports a hash size of 1, so the hop count is checked as well.
- Packets with 2-byte or 3-byte path hashes.

No payload type is exempt. Two cases need explanation:

- `ANON_REQ` (0x07), the repeater login. A login addressed to this repeater is delivered to it before forwarding is considered, so logging in to a repeater you reach directly still works. A 1-byte login that has to be forwarded to another repeater is dropped. A legacy 1-byte client can therefore no longer log in to a repeater through a SaveMeshcore repeater, only to one it reaches directly or over 2-byte or 3-byte paths.
- `TRACE` (0x09). Its path holds appended SNR bytes, not hashes, so the path length bits are always 0 and the packet would look like a 1-byte path from the second hop, even on a 2-byte or 3-byte network. The real hash size is in the payload (flags byte at offset 8, hash size = 1 << (flags & 0x03)). A TRACE is dropped only if it declares 1-byte hashes and already has hops. A TRACE too short to contain the flags byte is forwarded.

Before this release the filter covered only flood packets. It now also covers direct-routed packets. Existing devices keep a saved `filter 1byte off`. The first boot of an earlier release forced `on` once, and this release does not do that again. Packets are never modified: the filter only decides whether this repeater forwards a packet.

---

#### Filter data payload types
**Usage:**
- `filter data`
- `filter data on`
- `filter data off`

**Default:** `on`

**Note:** When `on`, the repeater does not forward packets with payload type 0x06 (GRP_DATA), 0x0C to 0x0E (unsigned), or 0x0F (RAW_CUSTOM), in flood or direct routing, at any hash size. In Latvia the main source of GRP_DATA is the Nelos app, which sends GPS positions and other tracker data (for example real-time pet tracking), so a few trackers can flood the whole mesh. This filter stops repeaters carrying it. The saving depends on the network: one 24 h measurement of an Austrian network found GRP_DATA at only about 0.1% of flood airtime, and the Latvian share has not been measured.

---

#### Filter the Public channel
**Usage:**
- `filter public`
- `filter public on`
- `filter public off`

**Default:** `off`

**Note:** When `on`, the repeater does not forward group messages (GRP_TXT and GRP_DATA) on the default Public channel. The repeater checks the packet's MAC with the published Public channel key without decrypting the message. MeshCore uses a 16-bit channel MAC, so a non-Public channel that also uses hash byte `0x11` has a 1-in-65,536 false-match probability per candidate packet.

On/off arguments are case-insensitive and ignore trailing spaces, so
`filter data ON` and `filter data on ` both work.
