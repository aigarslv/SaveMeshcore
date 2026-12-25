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
| `flood.advert.interval` | `0`, or `47`-`168` hours | `49` | `1`-`46` becomes `47`; `0` is kept |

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

**Default:** The stock MeshCore default is `8`. SaveMeshcore lowers it to `3` once, on a fresh install and on the first boot after updating to this firmware (lower-only).

**Note:** The one-time step is lower-only. A stored value above `3` (including the upstream default `8`) becomes `3`. A stored `0`, `1` or `2` is kept, because a stricter value reduces mesh load. After that, `set flood.max.advert` is saved and survives reboots and later updates of the same version. `N` means an advert is relayed by at most `N` repeaters. `0` stops relaying adverts entirely (it is not unlimited). Each repeater applies its own cap, so stock repeaters nearby still relay adverts further.

**Rationale:** Packet data from the Latvian mesh over 91 days showed that a 3-hop cap keeps about 74% of repeaters visible to observers while cutting advert airtime by about 63%.

---

## Other defaults

These apply to fresh installs. A node that already has saved settings keeps them until you change them.

| Setting | SaveMeshcore default | Stock default |
| --- | --- | --- |
| `radio` | `869.618,62.5,8,8` | `869.618,62.5,8,5` |
| `agc.reset.interval` | `500` | `0` (off) |
| `flood.advert.interval` | `49` | `47` |
| `powersaving` | `on` on nRF52 and ESP32 without a bridge; `off` on bridge and other builds | `off` |

The fresh radio preset is equivalent to `set radio 869.618,62.5,8,8`. Loading saved node settings happens after these defaults are initialized, so an existing radio preset wins. Coding rate 8 adds more error correction than 5 and makes packets longer on air.

## AGC reset

`agc.reset.interval` is `500` seconds by default on every radio family (stock MeshCore: `0`, off). Change it with `set agc.reset.interval <value>`; `0` turns it off. SaveMeshcore resets only on a quiet channel with no queued transmit. A reset deferred by traffic, active radio work or a queued transmit waits for the next full interval. A reset that was tried and failed is retried after about 5 seconds, up to three times. During those retries, recent reception no longer defers the reset, but active RX/TX and queued transmits still do. A successful reset returns to the configured interval.

## Packet filters

#### View all repeater filters
**Usage:**
- `filter`

**Example reply:** `> 1byte on, data on, public off, advert 40h, flow on, autoflow on, sweep 10/60m, led off`

**Note:** Shows the state of every SaveMeshcore filter in one reply, so all of them can be checked with a single remote request.

---

#### Filter packets with 1-byte path hashes
**Usage:**
- `filter 1byte`
- `filter 1byte on`
- `filter 1byte off`

**Default:** `on`

**Why:** A 1-byte hash is the first byte of a repeater's public key, so about 1 repeater in 256 shares any given value. With 200 repeaters in range, a given hash is shared by 0.8 other repeaters on average; with 2-byte hashes that falls to 0.003. A 1-byte path entry therefore cannot identify which repeater a packet went through, and an advert's 1-byte path matches several repeaters. With 2-byte or 3-byte hashes a repeater in a path can be pinpointed. That is what path-based decisions need, such as blocking one upstream repeater or tracing a route. Dropping 1-byte traffic is meant to improve overall mesh health and trackability: with unambiguous paths, a flooding or misbehaving node can be traced to the repeaters it travels through. The effect grows as more repeaters drop 1-byte traffic. Airtime is a secondary reason: 1-byte packets are slightly shorter, not longer.

**Note:** When `on`, the repeater does not forward any direct packet whose path uses 1-byte hashes and has at least one hop, and does not forward any flood that uses 1-byte hashes, even at zero hops. A sender encodes its hash size in a flood from the first transmission, so a 1-byte flood is recognised immediately. Floods from default-configured 1-byte clients (group text, flooded messages, logins, adverts) are therefore not relayed by this repeater. The fix is to set the client to 2-byte or 3-byte path hashes. These are still forwarded:

- Floods and direct packets with 2-byte or 3-byte path hashes, including neighbour traffic at zero hops.
- Zero-hop direct packets. They always carry a path length of 0, so they hold no size information and are not judged. They are never forwarded anyway.

Only `TRACE` is exempt. Two cases need explanation:

- `ANON_REQ` (0x07), the repeater login. A 1-byte flood login is dropped on receive, before local processing, so it fails even at this repeater. One-byte flood packets are dropped before local processing, including login requests. A neighbouring one-byte client can log in only when it already knows a zero-hop direct route. Two-byte and three-byte clients remain unaffected.
- `TRACE` (0x09) is never dropped. A direct TRACE appends SNR bytes to its path, so its path length bits do not describe hash size (`src/Mesh.cpp:42-64`), and dropping traces would break traceroutes. `ANON_REQ` and all other types have no exemption.

**Login and receive-side drop:** A 1-byte client can log in to this repeater only if its login arrives as a zero-hop direct packet, meaning the client already has a known direct path to it. A client with no known path sends the login as a flood (`src/helpers/BaseChatMesh.cpp:642-645`). That flood is now dropped on receipt, before authentication, so a first login from a default-configured (1-byte) client fails even as a neighbour and gets no reply. 2-byte and 3-byte clients are unaffected. The same drop stops the repeater updating its own neighbour and contact view from 1-byte flood adverts. The packet is dropped before local processing because the repeater answers a flood request with a flood reply using the request's hash size, and its own originated floods do not pass through the forwarding check; 1-byte flood replies are avoided both by the receive drop and by `sendFloodReply` using at least the repeater's own hash size. Direct packets that reach this repeater have hop count 0 and pass. To roll back, use the local serial console: `filter 1byte off` and, if needed, `filter data off`.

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

#### Filter the LEDs
**Usage:**
- `filter led`
- `filter led on` (reply: `OK - LEDs enabled`)
- `filter led off` (reply: `OK - LEDs disabled`)

**Default:** `off`, for new installs and for upgrades from builds without this setting. LEDs draw battery, so they stay dark unless you turn them on.

**Modes:**

- `off` suppresses the supported TX, status and shutdown indicators.
- `on`: stock MeshCore behavior.

**Note:** `off` suppresses these LEDs. The radio transmit hooks still run, so fans, front-end modules and boost pins work as before.

- The TX LED on every board that defines `P_LORA_TX_LED` (the generic TX LED path). The board hook writes the inactive level directly. This handles active-high and active-low LEDs without a brief flash at the start of TX.
- The white NeoPixel TX LED on ESP32 boards that define `P_LORA_TX_NEOPIXEL_LED`.
- `lilygo_tbeam_1w` (its own `LED_PIN`), `meshnology_w12` (NeoPixel) and `lilygo_techo_card` (NeoPixel) in their transmit hooks.
- `thinknode_m5` (blue LED on the PCA9557 I/O expander, forced off when LEDs are turned off; the LED power supply (expander pin 2) and red LED (pin 3) are driven LOW as outputs when off and returned to inputs, the stock state, on `on`. The red LED's hardware blink while charging cannot be controlled), `rpi_picow` (`LED_BUILTIN`) and `wio_wm1110` (`LED_RED`) in their transmit hooks.
- `dfrobot_lorawan_esp32s3`: the `PIN_LED` that `begin()` lights is turned off as soon as the saved setting is applied.
- `wio_wm1110`: the green power indicator (`LED_GREEN`) lit at boot is turned off when the saved setting is applied. `on` restores it.
- `minewsemi_me25ls01`: the blue LED (`LED_PIN`) switched on in `initVariant()` is turned off the same way.
- `muzi_base`: the green LED is active-low, and stock `begin()` writes LOW, which lights it. `off` writes HIGH to switch it off. `on` keeps the stock behaviour, so the LED is lit (this looks like an upstream polarity bug and is not changed here).
- `lilygo_tbeam_SX1262`, `lilygo_tbeam_SX1276` and `lilygo_tbeam_supreme_SX1262`: the PMU charge LED is set to off by `filter led off`. `on` restores the stock mode (driven by the charger). On every other board the charge LED is wired to the charger chip and lights whenever it charges, whatever the firmware does.
- SenseCAP Solar: the white heartbeat pulse, the blue TX LED, and the steady white LED during `start ota`. With LEDs off, `start ota` does not light white. The BLE advertisement and the CLI reply still show that OTA started.

The power button and wake configuration still work when indicators are off. T-Echo Lite drives its active-low RGB pins high at shutdown. Reading `filter led` leaves the heartbeat timer alone.

**Not covered:**

| LED | Boards | Reason |
|---|---|---|
| Boot-time LEDs | Boards that switch an LED on in their own `begin()` (except the boards listed above) | They are lit from power-up until the saved setting is read, and stay as stock firmware leaves them unless the board handles it. |
| Flash activity | Some nRF52 boards | The filesystem driver can pulse the built-in LED during a flash write, even with `filter led off`. |
| Hardware-driven LEDs | Charger, solar and USB charging LEDs, Bluetooth or BLE status LEDs wired to the chip | Firmware does not control them. Charging LEDs stay on, which is intended. |
| NeoPixels on `heltec_t114` (pin 14) and `m5stack_unit_c6l` (pin 2) | Repeater firmware | Never driven by repeater firmware (no NeoPixel driver in those builds), and WS2812s start dark. Not changed. |
| Heltec CT62 and Pro Micro LED pins | Those boards | Meshtastic's LED pin is the battery-voltage input or LoRa MISO on MeshCore's wiring. These pins are deliberately not driven. |
| LEDs set by other board hooks | Boards whose hook drives an LED other than `P_LORA_TX_LED` (for example the `LED_BLUE` writes on `ikoka_nano_nrf` and `ikoka_stick_nrf`, which only switch that LED off) | They are not changed by this setting. |

On/off arguments are case-insensitive and ignore trailing spaces, so
`filter data ON` and `filter data on ` both work.

### Flood advert relay interval

Use `filter advert` to read the current value and `filter advert 40` to set it.
The bare `filter` status line also shows it.
Default 40 hours, range 23–254 whole hours. `filter advert 0` or `filter advert off`
(any case) turns the interval off: incoming flood adverts are no longer checked
(only the hop cap and the other filters apply), the hourly aging stops, and the
8 KiB table is freed. The setting is saved as `0` and kept across reboots.
Values 1–22 and above 254 are rejected and leave the setting unchanged.
Re-enabling from `0` needs a reboot, because the table is only allocated at
startup. The reply is `OK - filter advert N (takes effect after reboot)`, and
`filter advert` and the `filter` status line show `(reboot)` until then.
If startup cannot allocate the table, those status lines and the set-command
reply show `(no memory)` instead. `filter advert off` clears that failure state;
a later non-zero setting then shows `(reboot)` until the next startup attempt.
If the table is still allocated (the interval was never off since boot), the
change is immediate and reuses the history.
The interval applies to forwarding incoming flood adverts from the same
public key across all scopes and node types. Local reception and this
repeater's own advert timers are unchanged. The hop cap still applies.

The 8 KiB aging Bloom filter remembers admissions to forwarding, even if a
queued transmission later fails. Repeats do not extend the interval. Hourly
aging adds up to one hour. Bloom collisions can occasionally suppress a new
origin or delay a repeat further. Changes take effect against existing
history. The setting persists across reboots, but history restarts empty.

### Flood request flow control

Original flow limiter author **PQ (perquna)**, [PQ-mesh pq3.1, FlowLimiter.h](https://github.com/perquna/pq-mesh/blob/pqmesh-pq3.1/examples/simple_repeater/FlowLimiter.h), MIT. SaveMeshcore adapts the GCRA timing and flow identification to forwarded flood requests only.

| Command | Effect |
|---|---|
| `filter flow` | Read configuration |
| `filter flow on` or `filter flow off` | Enable or disable the limiter. Default on. |
| `filter autoflow` | Read the saved automatic detection setting |
| `filter autoflow on` or `filter autoflow off` | Detect regular polling while flow control is enabled. Default on. |
| `filter flow req 3 60` | REQ default burst of 3, then one per 60 seconds |
| `filter flow anon 4 150` | ANON_REQ default burst of 4, then one per 150 seconds |
| `filter flow sweep` | Read the login sweep cap |
| `filter flow sweep 10 60` | Default: one sender key may log in to at most 10 different destinations per 60 minutes through this repeater |
| `filter flow sweep off` | Disable the sweep cap (targets 0) |

Omit both numbers to query a class. Accepts burst 0–255 (0 disables the class) and refill 1–3600 seconds. A successful configuration change clears the in-memory flow table. Disabling flow preserves the autoflow preference. Reboot preserves settings only. Failed saves restore the previous in-memory values.

Autoflow requires six or more intervals and smoothed absolute timing deviation below 15% of the smoothed mean. Each new interval has 25% weight after initialisation. It doubles the scheduling step, keeping the base burst tolerance. Sustained regular REQ and ANON_REQ rates become one per 120 and 300 seconds respectively. Irregular traffic can return to normal automatically. Legitimate automated monitoring is subject to the same rule.

This checks eligible scoped and unscoped flood relays only. Direct traffic, locally generated replies, Public channel settings, conversation, group traffic and existing advert controls are unchanged. No ACL boost or reporting. REQ uses the one-byte destination and source fields, so collisions can share a budget. ANON_REQ uses the destination byte and six bytes of the claimed sender key. These identifiers do not authenticate a sender.

The flow table contains 32 entries on STM32 and 256 elsewhere. Each entry uses 24 bytes (768 bytes and 6 KB). When the table is full, a new flow replaces the oldest entry that is not currently throttled. Only if every entry is throttled does it replace the oldest entry overall, so active offenders stay tracked under load, but a very busy repeater can still forget an earlier rate limit.

#### Login sweep cap

Flow limits are per destination and source, so one sender logging in to many different repeaters stays under every flow limit. `filter flow sweep <targets> <minutes>` limits how many different destinations one claimed sender key may reach with forwarded flood `ANON_REQ` per window. Targets accept 0-16 (0 or `off` disables), minutes accept 1-1440. Default 10 targets per 60 minutes. A login to a destination already used in the window passes. The window starts at a key's first counted login and restarts after it expires. A new destination beyond the cap is dropped. The sweep check runs before the flow check, so a rejected login spends no flow budget, and a login rejected by the flow check does not count as a new destination. Changing the setting clears the in-memory table. The state is RAM-only: 16 entries of 28 bytes on STM32 and 64 elsewhere, replacing the entry with the oldest window start when full.

Limits:

- The sender key in `ANON_REQ` is claimed, not verified. A sender that rotates keys evades the cap.
- Only logins relayed through this repeater are seen.
- A legitimate admin or monitoring tool that logs in to many repeaters through one repeater is capped as well (10 per hour by default).
- Logins addressed to this repeater are handled before forwarding and are not affected.
