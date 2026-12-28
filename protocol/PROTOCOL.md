# Watch protocol, version 1

The phone does the planning and sends finished timelines; the watch plays them and works without the phone.
All numbers are little endian. Dates are days since 1970-01-01, times are minutes after local midnight.

## Plan (phone to watch, at most 1024 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | `FP` |
| 2 | 1 | format version, 1 |
| 3 | 1 | number of entries, 0 to 28 |
| 4 | 4 | plan id, chosen by the phone; lets it check which plan the watch has |
| 8 | … | entries |
| end | 4 | CRC-32 (IEEE, as in zlib) of everything before it |

An entry is one routine on one day:

| Size | Field |
|---|---|
| 2 | date |
| 2 | start |
| 1 | kind: 0 = morning. Others are reserved; the watch treats them alike |
| 1 | number of steps, 1 to 12 |
| 4 × steps | icon id ([icons.json](icons.json)), color 0 to 7, minutes 1 to 120, reminders 0 to 5 |

Entries are in time order, don't overlap, and end before midnight. The end of the last step is leave time.
The watch rejects a plan that breaks any rule and keeps the old one.

Colors, in order: `B79CF0` `F59A4A` `6DB3F2` `8BD16A` `4CC9B0` `F2766B` `F48FB1` `F5C542` (as in MorningRoutine).

## Results (watch to phone)

The last 16 routines, oldest first, 10 bytes each:

| Size | Field |
|---|---|
| 2 | date |
| 2 | start |
| 1 | number of steps |
| 1 | flags: bit 0 = star (all done by leave time), bit 1 = all done |
| 2 | done steps, bit 0 = first step |
| 2 | finished at, `0xFFFF` = not finished |

A routine that the watch was switched off for has no record.

## Bluetooth

Service `7a1c0000-5f3e-4d2b-9c86-e0b4a1d7f250`. Every characteristic needs an encrypted link that was paired
with the six-digit code shown on the watch.

| Characteristic | Access | Content |
|---|---|---|
| `7a1c0001-…` | write with response | a command, see below |
| `7a1c0002-…` | read | version (1), number of entries (1), plan id (4), number of results (1) |
| `7a1c0003-…` | read | results |

| Command | Bytes after the command byte |
|---|---|
| `01` begin | total size (2). Discards an unfinished transfer |
| `02` data | offset (2), bytes. Offsets have no gaps |
| `03` commit | none. The write fails with an error if the plan is not valid |

Errors are ATT application errors: `0x90` + 1 size, 2 magic, 3 version, 4 checksum, 5 entry, 6 order,
and `0x9F` for a command out of sequence. (`0x80` to `0x8F` would mix with Android's own error numbers.)

The phone sets the time with the standard Current Time Service (`1805`/`2a2b`), which needs the same
encrypted link on this firmware.

## Test data

[vectors/](vectors/) holds plans as JSON with their bytes. The firmware and the phone app both test against
them, so the two sides can't drift apart. `tools/make_plan.py` writes them.
