# Patches that may also arrive with MeshCore

SaveMeshcore carries some fixes before an official MeshCore release has them. When a release does contain one, our copy should go, so the two versions do not clash. Each fix is a separate patch and can be removed without touching the others.

## At the next MeshCore release

1. Run the **Sync upstream repeater release** workflow (Actions tab).
2. It removes every patch that the release contains as the same commits, then merges the release.
3. It stops and prints a table if the release may contain its *own version* of one of our patches, marked `REVIEW`. Compare the two:
   - MeshCore's version is good: remove ours with `bin/upstream-patches.sh drop <name>`.
   - Ours is still needed: run the workflow again with the name in the **keep** field.

To see the table at any time:

```bash
git fetch https://github.com/meshcore-dev/MeshCore.git tag repeater-v1.20.0
bin/upstream-patches.sh check repeater-v1.20.0
```

| Action | Meaning |
|---|---|
| `DROP` | The release contains the same commits. The sync removes ours first. |
| `REVIEW` | The release mentions the same issue, or changed the same spot. Someone has to look. |
| `KEEP` | Not found in the release. Ours stays. |
| `-` | Nothing to do. The reason is in the last column. |

The check finds the same commits, issue and pull request numbers, and a few known code changes. It cannot recognise a fix that upstream wrote differently without mentioning any of them.

## Rules

- **Merge pull requests with "Create a merge commit".** Squash and rebase merges give the commits new ids, and the patches can then no longer be found or removed one by one.
- **Remove a patch before the sync, not after.** After the sync MeshCore's own copy is in the same lines, and a revert would delete that too. The script refuses to do this for patches with the same commits.
- **If the sync has already happened,** leave the patches with the same commits alone: the code is MeshCore's now. Only patches that live in separate code can still be removed, with `drop`.

## The patches

| Name | PR | What it does | Upstream on 25 Dec 2026 |
|---|---|---|---|
| `nrf52-watchdog` | #37 | nRF52 30 s watchdog, larger nRF52 serial buffer | on `dev` |
| `agc-bit-sx1262` | #37 | 0x8B5 receiver fix on SX1262 | on `dev` |
| `airtime-refill` | #37 | Transmit airtime budget refills fully | on `dev` |
| `nrf52-clock` | #37 | nRF52 clock no longer jumps 28 h | on `dev` |
| `retune` | #37 | Restart receive after a radio setting change | on `dev` |
| `gat562-power` | #37 | GAT562 30S GPS and radio power | on `dev` |
| `rak4631-leds` | #37 | RAK4631 LEDs off after shutdown | on `dev` |
| `quiet-agc-reset` | #38 | AGC reset only on a quiet channel | MeshCore PR 3752, manual review required |
| `agc-reset-result` | #38 | Record AGC maintenance only after a completed reset | only here |
| `safe-agc-reset` | #38 | AGC reset checks wake-up and waits for calibration | MeshCore PRs 3749 and 4068, manual review required |
| `radio-maintenance` | #39 | Catch missed radio interrupts; same-wake ESP32 stopped-RX confirmation | only here |
| `rtc-reads` | #35 | Read the RTC only when periodic telemetry has a subscriber | issue 4165 |
| `esp32-sleep` | #36 | ESP32 powersaving keeps working after 24.9 days | only here |
| `sensecap-boot-lock` | #40 | SenseCAP Solar low-voltage boot lock | MeshCore PR 4004, not merged |
| `cryptocell-sleep` | #41 | nRF52 clears the CryptoCell interrupt before sleep | only here |

The other changes in these pull requests are SaveMeshcore's own choices, such as the default settings in #38 and the flash and sensor savings in #35. They are not expected from upstream and are not in the list.

`bin/upstream-patches.txt` holds the commit ids. When you add a patch that may arrive from upstream, keep it in its own commit and add a line there.

## Known conflict

`variants/thinknode_m1/ThinkNodeM1Board.h` will conflict once a release contains MeshCore's LED change for the ThinkNode M1, and the sync stops there. It comes from the LED setting that was already in SaveMeshcore, not from these patches. Use this line:

```cpp
digitalWrite(P_LORA_TX_LED, ledsEnabled() ? LED_STATE_ON : !LED_STATE_ON);   // turn TX LED on
```
