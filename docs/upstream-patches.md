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
- Do not use `drop` for a `manual` row. Test the complete removal in a disposable tree based on the same combined branch, preserve later corrections, run `git diff --cached --check`, and review the resulting code before adding the `Dropped-patch` trailer.
- A review-only upstream mapping means MeshCore has an earlier implementation, but SaveMeshcore added correctness or coverage. It must produce `REVIEW`, not `DROP`.

## Final logical groups

| Name | PR | Removal | What it contains | Upstream status on 25 Dec 2026 |
|---|---|---|---|---|
| `radio-maintenance` | #39 | manual | Receiver recovery and deliberate RX-buffer handling (`76060f71`). The final AGC result correction also edits `RadioLibWrappers.cpp`. | issue/PR 2062 hint; compare manually |
| `safe-agc-reset` | #38 | auto | Safe SX126x and LR11x0 reset policy (`0cf9eea6`). | PRs 3749 and 4068; review another implementation |
| `quiet-agc-reset` | #38 | auto | Quiet-channel AGC deferral (`a7557567`). | PR 3752; review another implementation |
| `agc-reset-result` | #38 | manual | Retry/gain-cache foundation plus the final result, deferred-state, gain-default, and STM32WL corrections (`05817dbb`, `e35a4150`, `121e1d0f`, `722df619`). It shares wrapper and default-policy lines with other groups. | only here |
| `fresh-defaults` | #38 | manual | Fresh repeater radio and power defaults (`d3a7cac7`). `722df619` later corrects the same default policy while also correcting AGC gain/reset behavior. | SaveMeshcore policy choice |
| `rak4631-leds` | #37 | auto | RAK4631 LEDs off after shutdown. | safely mapped upstream |
| `gat562-power` | #37 | auto | GAT562 30S GPS and radio power. | safely mapped upstream |
| `retune` | #37 | auto | Runtime radio reservation (`c93f9990`). The earlier upstream retune commits do not include the final reservation behavior. | earlier version on `dev`; review-only mapping |
| `nrf52-timers` | #37 | manual | Monotonic nRF52 timers (`bd8138d4`). The earlier upstream clock fix is review-only, and the combined PR35 merge resolution shares repeater timing lines. | earlier version on `dev`; review-only mapping |
| `airtime-refill` | #37 | manual | Fractional airtime-budget refill. Its exact revert applies but recreates trailing whitespace, so it fails the required staged-diff check. | upstream commit is review-only until manually cleaned |
| `agc-bit-sx1262` | #37 | auto | Final SX1262 0x8B5 implementation (`4fd1e7c8`). | earlier SX1262 version on `dev`; review-only mapping |
| `agc-bit-sx1268-llcc68` | #37 | auto | 0x8B5 support for SX1268 and LLCC68 (`8096cb75`). | only here; related to issue/PR 3824 |
| `nrf52-watchdog` | #37 | auto | nRF52 90 s watchdog and larger serial buffer. | safely mapped upstream |
| `acl-telemetry-bloom` | #35 | manual | The final ACL-write, telemetry-read/expiry, and Bloom-allocation behavior (`a8b66ff1` through `d3f1543d`). The foundation commit mixes ACL and telemetry, and the combined timer merge shares `MyMesh.cpp`. | issue 4165 covers the RTC portion; the rest are SaveMeshcore choices |
| `esp32-sleep` | #36 | auto | ESP32 powersaving after 24.9 days. | only here |
| `sensecap-boot-lock` | #40 | auto | SenseCAP Solar power management, low-voltage boot lock, and radio shutdown. | safely mapped upstream from PR 4004 |
| `cryptocell-sleep` | #41 | auto | Clear the nRF52 CryptoCell interrupt before sleep. | only here |

The `agc-reset-result` search hint matches the final `AGCResetResult::SUCCEEDED` branch in `src/Dispatcher.cpp`; it does not use the obsolete over-escaped `if (_radio->resetAGC())` expression.

`bin/upstream-patches.txt` is the source of commit IDs and detection hints. Add only final logical commits to its SaveMeshcore commit column. Put an upstream commit in the safe mapping only after the row's complete independent removal and staged-diff check pass. Put an earlier implementation in the review-only mapping.

## Known conflict

`variants/thinknode_m1/ThinkNodeM1Board.h` will conflict once a release contains MeshCore's LED change for the ThinkNode M1. This comes from an older SaveMeshcore LED setting rather than a registry row. Preserve this line when resolving the upstream merge:

```cpp
digitalWrite(P_LORA_TX_LED, ledsEnabled() ? LED_STATE_ON : !LED_STATE_ON);   // turn TX LED on
```
