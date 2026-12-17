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

## One-time defaults

These values are set once and can be changed afterwards. They are not enforced at boot.

#### Limit how far adverts are relayed
**Usage:**
- `get flood.max.advert`
- `set flood.max.advert <0-64>`

**Default:** `3`, applied once on a fresh install and on the first boot after updating to this firmware.

**Note:** The one-time step is lower-only. A stored value above `3` (including the upstream default `8`) becomes `3`. A stored `0`, `1` or `2` is kept, because a stricter value reduces mesh load. After that, `set flood.max.advert` is saved and survives reboots and later updates of the same version. `N` means an advert is relayed by at most `N` repeaters. `0` stops relaying adverts entirely (it is not unlimited). Each repeater applies its own cap, so stock repeaters nearby still relay adverts further.

**Rationale:** Latvian packet data collected over 91 days (user-provided) showed that a 3-hop cap keeps about 74% of repeaters visible to observers while cutting advert airtime by about 63%.

---

## Packet filters

#### View all repeater filters
**Usage:**
- `filter`

**Example reply:** `> 1byte on, data on, public off`

**Note:** Shows the state of every SaveMeshcore filter in one reply, so all of them can be checked with a single remote request.

---

#### Filter flood packets with 1-byte path hashes
**Usage:**
- `filter 1byte`
- `filter 1byte on`
- `filter 1byte off`

**Default:** `on`

**Note:** The first boot after updating to this firmware turns this filter on, even if it was saved as `off` before. After that, `filter 1byte off` is saved and stays off across reboots. When `on`, the repeater does not forward flood packets that use 1-byte path hashes and have already traversed at least one hop. Flood packets with 2-byte or 3-byte path hashes, zero-hop packets (no path yet), and direct-routed packets are still forwarded.

---

#### Filter data payload types
**Usage:**
- `filter data`
- `filter data on`
- `filter data off`

**Default:** `on`

**Note:** When `on`, the repeater does not forward packets with payload type 0x06 (GRP_DATA), 0x0C to 0x0E (unsigned), or 0x0F (RAW_CUSTOM).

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
