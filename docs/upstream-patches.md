# Patches that may also arrive with MeshCore

SaveMeshcore carries fixes and local policy choices before an official MeshCore release has them. The registry records the final logical commits that produce those changes. A registry row is a review unit, not a promise that its commits can always be reverted in isolation.

Each row has a removal mode:

- `auto`: the row has been reverted independently from the combined open-PR tree. The script may drop it when a release contains every safely equivalent upstream commit.
- `manual`: later corrections or merge resolutions share its lines. The script never drops it. A matching upstream issue, commit, or code hint stops the sync for review.

## At the next MeshCore release

1. Run the **Sync upstream repeater release** workflow.
2. It checks every installed registry row before merging the release.
3. It atomically removes `auto` rows only when the release contains all commits in their safe upstream mapping.
4. It stops before changing anything when a row needs review. Compare the implementations:
   - For an `auto` row, remove ours with `bin/upstream-patches.sh drop <name>` if MeshCore's implementation replaces it.
   - For a `manual` row, prepare and review a manual removal that preserves the dependent groups. Add `Dropped-patch: <name>` as a separate commit-message paragraph only after the code has been removed and checked.
   - If ours is still needed, run the workflow again with the name in the **keep** field.

To see the table at any time:

```bash
git fetch https://github.com/meshcore-dev/MeshCore.git tag repeater-v1.20.0
bin/upstream-patches.sh check repeater-v1.20.0
```

| Action | Meaning |
|---|---|
| `DROP` | The release contains every safely equivalent upstream commit for an `auto` row. |
| `REVIEW` | The release has an earlier version, mentions the same issue or PR, changed the hinted code, or contains only part of a group. |
| `KEEP` | The release did not match this row. |
| `-` | Nothing to do. The reason is in the last column. |

The check uses safe commit mappings, review-only commit mappings, issue and pull request numbers, and targeted code hints. It cannot recognise an independently written fix that has none of those signals.

## Removal safety

- Merge these pull requests with **Create a merge commit**. Squash and rebase merges replace the registered commit IDs, so the script reports the rows as absent.
- Remove a patch before merging the upstream release. After the merge, a revert can remove MeshCore's copy too.
- `drop` validates every requested row before editing, stages all requested reverts before committing, and runs `git diff --cached --check`. A conflict or whitespace error restores the starting tree, so a multi-row drop cannot leave an earlier row committed.
- All current rows have clean final boundaries. If a future row must be marked `manual`, test its complete removal in a disposable tree, preserve later corrections, run `git diff --cached --check`, and review the resulting code before adding the `Dropped-patch` trailer.
- A review-only upstream mapping means MeshCore has an earlier implementation, but SaveMeshcore added correctness or coverage. It must produce `REVIEW`, not `DROP`.

## Final logical groups

| Name | PR | Removal | What it contains | Upstream status on 25 Dec 2026 |
|---|---|---|---|---|
| `radio-maintenance` | #39 | auto | Final receiver recovery and deliberate RX-buffer handling (`c759b290`). | issue/PR 2062 hint |
| `safe-agc-reset` | #38 | auto | Safe SX126x and LR11x0 reset policy (`0cf9eea6`). | PRs 3749 and 4068; review another implementation |
| `quiet-agc-reset` | #38 | auto | Quiet-channel AGC deferral (`a7557567`). | PR 3752; review another implementation |
| `agc-reset-result` | #39 | auto | Final bounded retry, explicit result, gain-cache, and STM32WL migration policy (`6bea8982`), and no sleep during a quick retry (`bfff82dc`, #49). | only here |
| `fresh-defaults` | #39 | auto | Final fresh repeater radio and power defaults (`23ac5cb7`) and their guide text (`61437d14`, #49). | SaveMeshcore policy choice |
| `rak4631-leds` | #37 | auto | RAK4631 LEDs off after shutdown. | safely mapped upstream |
| `gat562-power` | #37 | auto | GAT562 30S GPS and radio power. | safely mapped upstream |
| `retune` | #37 | auto | Runtime radio reservation (`c93f9990`) and tempradio timers that always end on the saved preset (`149c2bea`, #49). The earlier upstream retune commits do not include the final reservation behavior. | earlier version on `dev`; review-only mapping |
| `nrf52-timers` | #39 | auto | Final monotonic nRF52 timers and bridge scheduling (`dd5df293`). | earlier version on `dev`; review-only mapping |
| `airtime-refill` | #39 | auto | Final whitespace-clean fractional airtime-budget refill (`1091af7b`). | upstream commit is review-only |
| `agc-bit-sx1262` | #37 | auto | Final SX1262 0x8B5 implementation (`4fd1e7c8`) with a checked register read (`bfbb1469`, #49). | earlier SX1262 version on `dev`; review-only mapping |
| `agc-bit-sx1268-llcc68` | #37 | auto | 0x8B5 support for SX1268 and LLCC68 (`8096cb75`) with a checked register read (`bd4a4a8d`, #49). | only here; related to issue/PR 3824 |
| `nrf52-watchdog` | #37 | auto | nRF52 90 s watchdog and larger serial buffer. | safely mapped upstream, but with 30 s: [set 90 s again](#keep-the-watchdog-at-90-seconds) |
| `acl-telemetry-bloom` | #39 | auto | Final ACL-write, subscription-gated telemetry, expiry, and Bloom-allocation behavior (`ef80972a`) and its CI tests (`1560a24d`, #49). | issue 4165 covers the RTC portion; the rest are SaveMeshcore choices |
| `esp32-sleep` | #36 | auto | ESP32 powersaving after 24.9 days. | only here |
| `sensecap-boot-lock` | #40 | auto | SenseCAP Solar power management, low-voltage boot lock, and radio shutdown. | safely mapped upstream from PR 4004 |
| `cryptocell-sleep` | #41 | auto | Clear the nRF52 CryptoCell interrupt before sleep. | only here |
| `safe-node-prefs` | #49 | auto | Verified, power-safe saving of `/prefs.json`, a CLI error and an undone command when a save fails, no automatic saves after a failed read, and no write when nothing changed. | PR 3763 is open and covers more files; review another implementation |
| `timed-work-sleep` | #49 | auto | Stay awake for a tempradio change or a delayed received packet that is due within one sleep period. | only here |
| `rxgain-save` | #49 | auto | Save `radio.rxgain` only when the radio accepts it. | only here |
| `tempradio-limit` | #50 | auto | Reject `tempradio` times above 35791 minutes, which the timer cannot hold. | only here |
| `cli-line-length` | #50 | auto | Reject `tempradio`, `sensor set`, `set radio` and `set extra.sf` lines that are too long to parse. | only here |
| `telemetry-delta-check` | #50 | auto | Check a telemetry subscription's delta list before storing any part of the subscription. | only here |
| `request-length` | #50 | auto | Check request length. | only here |
| `ack-length` | #51 | auto | Check ACK length. | only here |
| `safe-identity-save` | #51 | auto | Verified, power-safe saving of the node identity, and a CLI error when `set prv.key` cannot save. | PR 3763 is open and covers more files; review another implementation |
| `path-length` | #53 | auto | Reject a PATH packet whose path and extra type byte do not fit in the decrypted data, so no old stack bytes are stored or sent. | fixed in upstream `dev` by #1654; `main` still reads it unchecked |

The `agc-reset-result` search hint matches the final `AGCResetResult::SUCCEEDED` branch in `src/Dispatcher.cpp`; it does not use the obsolete over-escaped `if (_radio->resetAGC())` expression.

`bin/upstream-patches.txt` is the source of commit IDs and detection hints. Add only final logical commits to its SaveMeshcore commit column. Put an upstream commit in the safe mapping only after the row's complete independent removal and staged-diff check pass. Put an earlier implementation in the review-only mapping.

## Keep the watchdog at 90 seconds

SaveMeshcore uses a 90 second watchdog on nRF52 boards, to match Meshtastic. MeshCore uses 30 seconds. The sync removes the whole `nrf52-watchdog` row once a release contains MeshCore's watchdog, so the value goes back to 30. After that sync, set it again in the `[nrf52_base]` section of `platformio.ini`:

```ini
  -D WATCHDOG_TIMER_SECONDS=90
```

## Known conflict

`variants/thinknode_m1/ThinkNodeM1Board.h` will conflict once a release contains MeshCore's LED change for the ThinkNode M1. This comes from an older SaveMeshcore LED setting rather than a registry row. Preserve this line when resolving the upstream merge:

```cpp
digitalWrite(P_LORA_TX_LED, ledsEnabled() ? LED_STATE_ON : !LED_STATE_ON);   // turn TX LED on
```
