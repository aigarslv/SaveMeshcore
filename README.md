# Official MeshCore repeater firmware with the SaveMeshcore filters (1-byte and GRP_DATA, advert limiting, request flow limiting, LED control).

This fork follows the latest official MeshCore repeater release and adds configurable packet filtering and LED control to repeater firmware, to cut mesh airtime and save battery. LEDs are off by default (`filter led off`) to save power; `filter led on` restores stock behaviour. See [the LED filter docs](docs/savemeshcore_cli.md#filter-the-leds). It does not follow the upstream development branches. 
SaveMeshcore is for **repeater firmware only**. Most changes are in `examples/simple_repeater`; LED control also adds small hooks to the core radio and board code. This fork builds and checks only repeater targets. For companion, room server, or sensor firmware, use official MeshCore.

The filter commands are available only in repeater firmware. Changes are saved immediately and remain active after reboot; the one exception is turning `filter advert` back on after `0`, which takes effect after a reboot. Run a command without a value to show its current state.

### Enforced repeater settings

SaveMeshcore keeps these safety settings within fixed limits. On every boot, an older or manually edited value outside the policy is repaired and saved before the radio and advertisement timers start. A CLI command outside the allowed range is rejected without changing the setting.

| MeshCore setting | SaveMeshcore policy |
| --- | --- |
| `path.hash.mode` | `1` (2-byte paths) or `2` (3-byte paths). A saved `0` (1-byte) is changed to `1`; a saved `2` is left unchanged. |
| `multi.acks` | Always `1`: one extra multi-ACK plus the normal ACK. |
| `loop.detect` | `minimal`, `moderate`, or `strict`. A saved `off` is changed to `minimal`. |
| `advert.interval` | Always `0`, disabling periodic zero-hop self-adverts. |
| `flood.advert.interval` | `0` (disabled) or `47` to `168` hours. Saved values from `1` through `46` are changed to `47`. |

Allowed examples:

```text
set path.hash.mode 1
set path.hash.mode 2
set multi.acks 1
set loop.detect minimal
set advert.interval 0
set flood.advert.interval 0    # disable flood adverts
set flood.advert.interval 47   # minimum enabled interval
```

These restrictions apply only to repeater firmware. The corresponding `get` commands remain available.

The full SaveMeshcore command reference is in [docs/savemeshcore_cli.md](./docs/savemeshcore_cli.md). The upstream [CLI reference](./docs/cli_commands.md) is left unchanged so official releases merge cleanly; where they disagree, the SaveMeshcore page applies.

| Command | Default | Behavior |
| --- | --- | --- |
| `filter` | | Shows the state of all filters in one line, for example `> 1byte on, data on, public off, advert 40h, flow on, autoflow on, sweep 10/60m, led off`. |
| `filter 1byte on` | On | Stops forwarding flood packets that use 1-byte hashes, including at zero hops, and direct packets that use 1-byte hashes and have at least one hop. Floods from default-configured 1-byte clients are therefore not relayed at all, so set the client to 2-byte or 3-byte path hashes. `TRACE` is never dropped, so traceroutes keep working. No other payload type is exempt. One-byte floods are also dropped on receipt, before local processing, so a one-byte client can log in only when it already knows a zero-hop direct route. Two-byte and three-byte clients remain unaffected. |
| `filter 1byte off` | | Disables the 1-byte filter. The setting is saved and survives reboots, including firmware updates. |
| `filter 1byte` | | Shows whether the 1-byte filter is on or off. |
| `filter data on` | On | Stops forwarding payload types `0x06` (`GRP_DATA`), `0x0C`–`0x0E` (reserved unsigned types), and `0x0F` (`RAW_CUSTOM`), in flood and direct routing. Matching packets are discarded as soon as they are received, before local processing. |
| `filter data off` | | Disables the data payload filter. |
| `filter data` | | Shows whether the data payload filter is on or off. |
| `filter public on` | Off | Stops forwarding group messages (`GRP_TXT` and `GRP_DATA`) on the default **Public** channel. |
| `filter public off` | | Disables the Public channel filter. |
| `filter public` | | Shows whether the Public channel filter is on or off. |
| `filter led off` | Off | Suppresses the supported TX, status and power-off LEDs. Boot, flash activity and hardware-controlled indicators can still light. New installs and upgrades start with LEDs off, until you run `filter led on`. On T-Beam SX1262, SX1276 and S3 Supreme, off also turns off the PMU charge LED; on every other board the charge LED is wired to the charger chip and lights whenever it charges, whatever the firmware does. See [LED coverage](docs/savemeshcore_cli.md#filter-the-leds) for the boards and LEDs it controls. |
| `filter led on` | | Stock MeshCore LED behavior: the TX LED, the NeoPixel TX LED, and on SenseCAP Solar the white heartbeat. |
| `filter led` | | Shows the LED mode: `off` or `on`. |
| `filter advert <0\|off\|23-254>` | 40 | Minimum hours between forwards of flood adverts from the same public key. Applies to forwarding incoming flood adverts only; the hop cap still applies. `0` or `off` disables the interval, frees about 8 KB of RAM and stops the hourly aging; adverts are then limited only by the hop cap and the other filters. Setting a non-zero value again after `0` takes effect after a reboot. A reboot clears the history. `filter advert` and the bare `filter` status line show the value (`off`, or `40h`, with `(reboot)` while a reboot is pending). |
| `filter flow` | | Shows the flood request limiter setting. |
| `filter flow on` | On | Limits forwarded flood `REQ` and `ANON_REQ` packets per flow. Direct traffic, replies, Public channel and group traffic are unchanged. |
| `filter flow off` | | Disables the limiter, including autoflow. |
| `filter autoflow` | | Shows the automatic polling detection setting. |
| `filter autoflow on` | On | While flow control is on, detects regular polling and halves its rate (one per 120 s for `REQ`, one per 300 s for `ANON_REQ`). |
| `filter autoflow off` | | Keeps the fixed rate limits only. |
| `filter flow req <burst> <secs>` | 3 / 60 | `REQ` burst, then one per refill interval. Burst 0-255 (0 disables the class), refill 1-3600 s. Omit the numbers to show the value. |
| `filter flow anon <burst> <secs>` | 4 / 150 | The same for `ANON_REQ`. |
| `filter flow sweep <targets> <minutes>` | 10 / 60 | Login sweep cap. One claimed sender key may send forwarded `ANON_REQ` logins to at most this many different destinations per window; repeats to a destination already used in the window pass. Targets 0-16, minutes 1-1440. `filter flow sweep off` sets targets to 0. Omit the numbers to show the value. Applies while `filter flow` is on and the `anon` burst is not 0. |

**1-byte filter and login:** A 1-byte client can log in to this repeater only if its login arrives as a zero-hop direct packet, meaning the client already has a known direct path to it. A client with no known path sends the login as a flood (`src/helpers/BaseChatMesh.cpp:642-645`). That flood is now dropped on receipt, before authentication, so a first login from a default-configured (1-byte) client fails even as a neighbour and gets no reply. 2-byte and 3-byte clients are unaffected. The same drop stops the repeater updating its own neighbour and contact view from 1-byte flood adverts. The packet is dropped before local processing because the repeater answers a flood request with a flood reply using the request's hash size, and its own originated floods do not pass through the forwarding check; 1-byte flood replies are avoided both by the receive drop and by `sendFloodReply` using at least the repeater's own hash size. Direct packets that reach this repeater have hop count 0 and pass. To roll back, use the local serial console: `filter 1byte off` and, if needed, `filter data off`.

### One-time default: `flood.max.advert`

This is a default, not an enforced setting. The stock MeshCore default is `8`; SaveMeshcore lowers it to `3` once. On a fresh install and on the first boot after updating, `flood.max.advert` is set to `3` once. The step is lower-only: a stored value above `3` (including the upstream default `8`) becomes `3`, while `0`, `1` and `2` are kept. Afterwards you can change it with `set flood.max.advert <0-64>` over serial or remote admin, and the value persists.

`N` means an advert is relayed by at most `N` repeaters. `0` stops relaying adverts entirely (it is not unlimited). Each repeater applies its own cap, so stock repeaters nearby still relay adverts further. Packet data from the Latvian mesh over 91 days showed a 3-hop cap keeps about 74% of repeaters visible to observers while cutting advert airtime by about 63%.

### CLI examples

Restore the default filters:

```text
filter 1byte on
filter data on
filter advert 40
filter flow on
```

`filter public` stays off by default, so the Public channel is always forwarded. `filter public on` is available for operators who need it.

Turn the filters off:

```text
filter 1byte off
filter data off
filter advert off
filter flow off
```

Check all filters in one request, which is handy over LoRa:

```text
filter
> 1byte on, data on, public off, advert 40h, flow on, autoflow on, sweep 10/60m
```

Check one filter at a time:

```text
filter 1byte
filter data
filter public
```

Example responses:

```text
OK - filter 1byte on
OK - filter data off
OK - filter public on
> filter 1byte on
> filter data off
> filter public on
```

### How the Public channel filter works

Group packets name their channel with a single hash byte, and many channels share each value. The Public channel's byte is `0x11`. Blocking that byte alone would also drop other channels that happen to use `0x11`.

Instead, the repeater checks each packet's 2-byte MAC against the published Public channel key. A matching MAC authenticates the packet as Public with the precision available in MeshCore's 16-bit channel tag. Among non-Public channels that also use hash byte `0x11`, the false-match probability is 1 in 65,536 per candidate packet. The repeater never decrypts the message, so it cannot read Public traffic. The Public key is not a secret: it is published in the MeshCore source and FAQ.

The check runs only for group packets whose hash byte is `0x11`. Every other packet costs a single byte comparison.

> [!IMPORTANT]
> The data filter is enabled by default only when no saved `filter data` setting exists. After `filter data off` is saved, firmware updates from this fork preserve the off state.

### Firmware releases

Ready-to-flash firmware for every repeater board is published on the [Releases page](https://github.com/aigarslv/SaveMeshcore/releases). Release tags have the form `repeater-vX.Y.Z-savemesh`. The version number is SaveMeshcore's own, and the release notes name the official MeshCore version it is based on: for example `repeater-v1.19.1-savemesh` is based on MeshCore v1.19.0. Published tags are never moved.

Releases are made manually. Pushing a release tag builds every repeater target, and the release is published only after all of them build and the files are verified. A failed or interrupted release stays in draft state and can be re-run for the same tag.

There is no scheduled job. When MeshCore publishes a new official repeater release, the maintainer merges it and starts the release. The **Sync upstream repeater release** and **Keepalive** workflows still exist, but they run only when started by hand.

### Firmware upgrade compatibility

The filter settings are stored in their own file, `/savemesh_prefs`, separate from the official `/prefs.json`. Official MeshCore firmware never reads or rewrites that file. You can install clean official firmware without erasing the device: all radio, identity, and region settings carry over, and the filters simply stop being applied. If you later reinstall SaveMeshcore, your saved filter choices, including `filter data off`, come back unchanged.

When migrating from legacy `/prefs.json`, SaveMeshcore reads both filter keys. The version 2 migration keeps the data choice and turns on 1-byte filtering once. A subsequent `filter 1byte off` persists.

When a filesystem cannot rename over an existing file, the previous settings are kept in `/savemesh_prefs.bak` until the new file is in place. Recovery tries the main file, then the backup, then the temporary file. An open failure defers filter changes until a successful reboot. A malformed main file with no usable recovery copy defers the advert hop-cap migration. An explicit setting change can replace the malformed record with the current values.

Settings stored in `/prefs.json`, such as `flood.max.advert 3`, are official MeshCore settings and stay as they are after moving to official firmware.

The upstream sync workflow checks each new release for upstream implementations of the `filter 1byte`, `filter data` or `filter public` settings or commands. It also stops if upstream assigns one of the reserved payload IDs `0x0C`-`0x0E`, because SaveMeshcore currently blocks those IDs. Either condition requires manual review before updating, preventing the fork from silently combining incompatible behavior. You can then review the official implementation and move to clean upstream firmware without erasing the device.

## Credits

The flood request flow limiter (`filter flow`, `filter autoflow`) is adapted from [PQ-mesh](https://github.com/perquna/pq-mesh) by PQ (perquna) ([pq3.1, `examples/simple_repeater/FlowLimiter.h`](https://github.com/perquna/pq-mesh/blob/pqmesh-pq3.1/examples/simple_repeater/FlowLimiter.h)), MIT licence. The login sweep cap (`filter flow sweep`) follows the concept of the sweep setting in PQ-mesh by PQ (perquna). Credit for the original design and implementation goes to PQ. The licence text and attribution are in [`licenses/`](licenses/).

## About MeshCore

MeshCore is a lightweight, portable C++ library that enables multi-hop packet routing for embedded projects using LoRa and other packet radios. It is designed for developers who want to create resilient, decentralized communication networks that work without the internet.

## 🔍 What is MeshCore?

MeshCore now supports a range of LoRa devices, allowing for easy flashing without the need to compile firmware manually. Users can flash a pre-built binary using tools like Adafruit ESPTool and interact with the network through a serial console.
MeshCore provides the ability to create wireless mesh networks, similar to Meshtastic and Reticulum but with a focus on lightweight multi-hop packet routing for embedded projects. Unlike Meshtastic, which is tailored for casual LoRa communication, or Reticulum, which offers advanced networking, MeshCore balances simplicity with scalability, making it ideal for custom embedded solutions, where devices (nodes) can communicate over long distances by relaying messages through intermediate nodes. This is especially useful in off-grid, emergency, or tactical situations where traditional communication infrastructure is unavailable.

## ⚡ Key Features

* Multi-Hop Packet Routing
  * Devices can forward messages across multiple nodes, extending range beyond a single radio's reach.
  * Supports up to a configurable number of hops to balance network efficiency and prevent excessive traffic.
  * Nodes use fixed roles where "Companion" nodes are not repeating messages at all to prevent adverse routing paths from being used.
* Supports LoRa Radios – Works with Heltec, RAK Wireless, and other LoRa-based hardware.
* Decentralized & Resilient – No central server or internet required; the network is self-healing.
* Low Power Consumption – Ideal for battery-powered or solar-powered devices.
* Simple to Deploy – Pre-built example applications make it easy to get started.

## 🎯 What Can You Use MeshCore For?

* Off-Grid Communication: Stay connected even in remote areas.
* Emergency Response & Disaster Recovery: Set up instant networks where infrastructure is down.
* Outdoor Activities: Hiking, camping, and adventure racing communication.
* Tactical & Security Applications: Military, law enforcement, and private security use cases.
* IoT & Sensor Networks: Collect data from remote sensors and relay it back to a central location.

## 🚀 How to Get Started

- Watch the [MeshCore QuickStart Playlist](https://www.youtube.com/watch?v=iaFltojJrAc&list=PLshzThxhw4O4WU_iZo3NmNZOv6KMrUuF9) by The Comms Channel
- Watch the [MeshCore Technical Presentation](https://www.youtube.com/watch?v=OwmkVkZQTf4) by Liam Cottle.
- Read through our [Frequently Asked Questions](./docs/faq.md) and [Documentation](https://docs.meshcore.io).
- Flash the MeshCore firmware on a supported device.
- Connect with a supported client.

For developers:

- Install [PlatformIO](https://docs.platformio.org) in [Visual Studio Code](https://code.visualstudio.com).
- Clone and open the MeshCore repository in Visual Studio Code.
- For the LilyGO T3 STM32, see the [board build and flashing guide](./variants/lilygo_t3_stm32/README.md).
- See the example applications you can modify and run:
  - [Companion Radio](./examples/companion_radio) - For use with an external chat app, over BLE, USB or Wi-Fi.
  - [KISS Modem](./examples/kiss_modem) - Serial KISS protocol bridge for host applications. ([protocol docs](./docs/kiss_modem_protocol.md))
  - [Simple Repeater](./examples/simple_repeater) - Extends network coverage by relaying messages.
  - [Simple Room Server](./examples/simple_room_server) - A simple BBS server for shared Posts.
  - [Simple Secure Chat](./examples/simple_secure_chat) - Secure terminal based text communication between devices.
  - [Simple Sensor](./examples/simple_sensor) - Remote sensor node with telemetry and alerting.

The Simple Secure Chat example can be interacted with through the Serial Monitor in Visual Studio Code, or with a Serial USB Terminal on Android.

## ⚡️ MeshCore Flasher

We have prebuilt firmware ready to flash on supported devices.

- Launch https://meshcore.io/flasher
- Select a supported device
- Flash one of the firmware types:
  - Companion, Repeater or Room Server
- Once flashing is complete, you can connect with one of the MeshCore clients below.

## 📱 MeshCore Clients

**Companion Firmware**

The companion firmware can be connected to via BLE, USB or Wi-Fi depending on the firmware type you flashed.

- Web: https://app.meshcore.nz
- Android: https://play.google.com/store/apps/details?id=com.liamcottle.meshcore.android
- iOS: https://apps.apple.com/us/app/meshcore/id6742354151?platform=iphone
- NodeJS: https://github.com/liamcottle/meshcore.js
- Python: https://github.com/fdlamotte/meshcore-cli

**Repeater and Room Server Firmware**

The repeater and room server firmware can be set up via USB in the web config tool.

- https://config.meshcore.io

They can also be managed via LoRa in the mobile app by using the Remote Management feature.

## 🛠 Hardware Compatibility

MeshCore is designed for devices listed in the [MeshCore Flasher](https://meshcore.io/flasher)

## 📜 License

MeshCore is open-source software released under the MIT License. You are free to use, modify, and distribute it for personal and commercial projects.

## Contributing

Please submit PR's using 'dev' as the base branch!
For minor changes just submit your PR and we'll try to review it, but for anything more 'impactful' please open an Issue first and start a discussion. It is better to sound out what it is you want to achieve first, and try to come to a consensus on what the best approach is, especially when it impacts the structure or architecture of this codebase.

Here are some general principles you should try to adhere to:
* Keep it simple. Please, don't think like a high-level lang programmer. Think embedded, and keep code concise, without any unnecessary layers.
* No dynamic memory allocation, except during setup/begin functions.
* Use the same brace and indenting style that's in the core source modules. (A .clang-format is probably going to be added soon, but please do NOT retroactively re-format existing code. This just creates unnecessary diffs that make finding problems harder)

Help us prioritize! Please react with thumbs-up to issues/PRs you care about most. We look at reaction counts when planning work.

### Running unit tests

To run unit tests, run the following command:

```bash
pio test --environment native --verbose
```

## Road-Map / To-Do

There are a number of fairly major features in the pipeline, with no particular time-frames attached yet. In very rough chronological order:
- [X] Companion radio: UI redesign
- [X] Repeater + Room Server: add ACL's (like Sensor Node has)
- [X] Standardise Bridge mode for repeaters
- [ ] Repeater/Bridge: Standardise the Transport Codes for zoning/filtering
- [X] Core + Repeater: enhanced zero-hop neighbour discovery
- [ ] Core: round-trip manual path support
- [ ] Companion + Apps: support for multiple sub-meshes (and 'off-grid' client repeat mode)
- [ ] Core + Apps: support for LZW message compression
- [ ] Core: dynamic CR (Coding Rate) for weak vs strong hops
- [ ] Core: new framework for hosting multiple virtual nodes on one physical device
- [ ] V2 protocol spec: discussion and consensus around V2 packet protocol, including path hashes, new encryption specs, etc

## 📞 Get Support

- Report bugs and request features on the [GitHub Issues](https://github.com/meshcore-dev/meshcore/issues) page.
- Find additional guides and components on [my site](https://buymeacoffee.com/ripplebiz).
- Join [MeshCore Discord](https://meshcore.gg) to chat with the developers and get help from the community.
