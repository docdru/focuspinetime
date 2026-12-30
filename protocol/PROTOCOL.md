# Watch protocol, version 3

The server does the planning and a phone nearby hands over finished timelines.
The watch plays them and works without the phone.
All numbers are little endian. Dates are days since 1970-01-01, times are minutes after local midnight.

## Plan (to the watch, at most 2560 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | `FP` |
| 2 | 1 | format version, 3 |
| 3 | 1 | number of entries, 0 to 56 |
| 4 | 4 | plan id, chosen by the server; lets it check which plan the watch has |
| 8 | 1 | flags: bit 0 = reminders spread evenly instead of closer together towards the end of a step |
| 9 | 1 | minutes of sunrise after wake time, 0 to 60 |
| 10 | 1 | minutes until a question is asked again after "not yet", 1 to 60 |
| 11 | 1 | how often a question is asked at most, 0 to 10 (0 also means once) |
| 12 | 1 | minutes that the late screen stays after leave time, 1 to 60 |
| 13 | 1 | stars for a treat, 1 to 30 |
| 14 | 1 | icon id of the treat |
| 15 | 1 | reserved, 0 |
| 16 | … | entries |
| end | 4 | CRC-32 (IEEE, as in zlib) of everything before it |

An entry is one routine on one day:

| Size | Field |
|---|---|
| 2 | date |
| 2 | wake time |
| 2 | leave time |
| 1 | number of steps, 1 to 12 |
| 1 | number of questions, 0 to 8 |
| 1 | kind: 0 morning, 1 other routine, 2 checklist |
| 1 | checklist: a reminder every so many minutes until all is done, 0 to 120 (0 = never) |
| 5 × steps | icon id ([icons.json](icons.json)), color 0 to 7, minutes 1 to 120, reminders 0 to 6, minutes until "is it done?" 0 to 120 (0 = never) |
| 3 × questions | icon id (1), time (2) between wake and leave time |

The steps lie back to back and the last one ends at leave time. What would begin before wake time is cut off. The
last step is the way out of the door: completing it ends the routine.
A *morning* begins with the sunrise. An *other routine* has none, otherwise it is the same.
Each routine that ends by its leave time earns a star, and each checklist that is done. The streak only counts mornings:
leaving late ends it, a morning that nobody finished (a sick day) neither counts nor ends it.

A *checklist* is there from wake time to leave time. Its steps can be done in any order and it ends when all of them are
done, or at leave time. It has no questions, and minutes, reminders and "is it done?" of its steps mean nothing.

Entries are in time order, don't overlap, and end before midnight.
The watch rejects a plan that breaks any rule and keeps the old one. That includes other flags, a reserved byte that
is not 0, and icon id 0. It accepts icon ids that it doesn't know, because it may be older than the server.

Colors, in order: `B79CF0` `F59A4A` `6DB3F2` `8BD16A` `4CC9B0` `F2766B` `F48FB1` `F5C542` (as in MorningRoutine).

## Results (from the watch)

The last 16 routines, oldest first, 10 bytes each. Mornings are kept longer than the others:

| Size | Field |
|---|---|
| 2 | date |
| 2 | wake time |
| 1 | number of steps |
| 1 | flags: bit 0 = star (finished by leave time), bit 1 = finished, bit 2 = not a morning |
| 2 | done steps, bit 0 = first step |
| 2 | finished at, `0xFFFF` = not finished |

A routine that the watch was switched off for has no record.

## Bluetooth

Service `7a1c0000-5f3e-4d2b-9c86-e0b4a1d7f250`. Every characteristic needs an encrypted link that was paired
with the six-digit code shown on the watch.

| Characteristic | Access | Content |
|---|---|---|
| `7a1c0001-…` | write with response | a command, see below |
| `7a1c0002-…` | read | version (1), number of entries (1), plan id (4), number of results (1), stars (2), streak (2), best streak (2) |
| `7a1c0003-…` | read | results |
| `7a1c0004-…` | read, notify | the running routine: date (2), wake time (2), done (4), being asked (1), flags (1): bit 0 = on the charger, bits 1 and 2 = kind |

| Command | Bytes after the command byte |
|---|---|
| `01` begin | total size (2). Discards an unfinished transfer |
| `02` data | offset (2), bytes. Offsets have no gaps |
| `03` commit | none. The write fails with an error if the plan is not valid |
| `04` stars | new number of stars (2), 1 = also end the streak (1) |
| `05` done | date (2), wake time (2), done (4): what was tapped on the tablet. Never undoes a tap; ignored if that routine doesn't run |

In *done*, bit 0 is the first step and bit 12 the first question of the plan. *Being asked* is the number of such a
bit, `FF` = nothing. Without a running routine, date, wake time and done are 0. The watch notifies after each change.

Errors are ATT application errors: `0x90` + 1 size, 2 magic, 3 version, 4 checksum, 5 entry, 6 order,
and `0x9F` for a command out of sequence. (`0x80` to `0x8F` would mix with Android's own error numbers.)

The phone sets the time with the standard Current Time Service (`1805`/`2a2b`), which needs the same
encrypted link on this firmware.

## Test data

[vectors/](vectors/) holds plans as JSON with their bytes. The firmware, the server and the bridge app test against
them, so the two sides can't drift apart. `tools/make_plan.py` writes them.
