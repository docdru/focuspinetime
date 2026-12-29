# AGENTS.md

## Rules

- **Public repository.** No private information in code, tests, commits or screenshots: names, addresses, real
  schedules, device addresses, keys. Use placeholders (alice, example.org).
- **The child's screens have no words**, only pictures and numbers. Nothing on them can be broken by tapping around.
- **No distractions.** The watch has a clock and the routines, and no other app, game, notification or menu, not even
  behind the parent gate.
- **The watch must work without the phone.** The server plans, the watch plays, the bridge app only carries.
- **The protocol is shared by devices that update separately.** Never renumber icon ids or colors. A change to the
  format needs a new version number, `protocol/PROTOCOL.md`, and new test data in `protocol/vectors/`.
  The server in docdru/MorningRoutine has a copy of the icons and test data (`server/`), which needs the same change.
- **The watch's software can always be replaced.** The update service (`DfuService`) only needs a paired phone. A new
  firmware confirms itself at the first contact with one (`RoutineService::OnAccess`); without that the watch goes back
  to the old one at the next restart. Don't break either.
- `firmware/` follows InfiniTime (git subtree). Keep changes to its files small, and put new things in new files, so
  that a newer InfiniTime can be merged.

## Checks

| Part | Command |
|---|---|
| Routine engine | `tests/firmware/run.sh` |
| Firmware | `tools/build_firmware.sh` |
| Bridge app | `cd companion && ./gradlew :core:test :app:lintDebug :app:assembleDebug` |

The routine rules live in `firmware/src/components/routine/Routine.cpp`, the calendar rules on
the server. Both have tests; new rules need a new case.
