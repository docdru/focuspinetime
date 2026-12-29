# FocusPineTime

A smartwatch for small children on the open [PineTime](https://pine64.org/devices/pinetime/) hardware: a simple
clock and a morning routine in pictures that follows [MorningRoutine](https://github.com/docdru/MorningRoutine), set up on the same
server's admin page and kept up to date by an Android phone or tablet nearby.

| | |
|---|---|
| ![Routine](docs/screens/step.png) | The steps ahead are a ring around the clock, each at its real minutes. The picture beside the hands is the step to do now. A tap marks it as done. |
| ![Question](docs/screens/question.png) | The watch asks: is it done? Yes, or "not yet, ask me again". |
| ![Late](docs/screens/late.png) | After leave time it counts the minutes and shows the steps still open. The door ends the routine. |
| ![Checklist](docs/screens/checklist.png) | Other times of the day can have routines too, such as the evening, and checklists such as packing the school bag. A checklist is a ring with one part for each thing. A tap goes through what is still missing, in any order. Done in time, each earns a star too. |
| ![Star](docs/screens/star.png) | Out of the door in time earns a star, and enough stars a treat. |
| ![Clock](docs/screens/clock.png) | Otherwise it's just a clock to learn the time on. |
| ![Parent gate](docs/screens/gate.png) | There is nothing else: no other apps, no notifications, no menus. Settings are behind a sum: hold the button for a second. Sleep locks the watch again. |

The server works out weekdays and holidays and makes a plan for two weeks. Until it runs out, the watch needs nothing else.

## How changes get to the watch

The watch has no Wi-Fi. The bridge app connects it with the
[MorningRoutine server](https://github.com/docdru/MorningRoutine), which has the admin page. Set it up once:

1. Install the app on a phone or tablet that is often near the watch.
2. On the admin page, open the child's devices, add the phone, and type the address and code into the app.
3. In the app, connect the watch. It shows a code of its own.
4. Allow the app to run in the background when it asks.

From then on it works by itself. While the watch is near, a change on the admin page is on the watch within seconds, and
finished mornings and stars go back. Otherwise both happen the next time the watch comes near.

The app also brings the watch's own software along and offers to install it when the watch has an older one. The watch
only takes it from a phone that was paired with the code on its display, checks it before it starts it, and goes back
to the old one if the new one can't talk to the phone.

**State:** runs in the simulator and builds for the watch. Not yet tried on a real watch or over real Bluetooth.

## What is where

| Path | What | License |
|---|---|---|
| `firmware/` | Watch firmware, a fork of [InfiniTime](https://github.com/InfiniTimeOrg/InfiniTime) 1.16.1 | GPL-3.0 |
| `companion/` | The bridge: Android app (13 or newer), English and German | |
| `protocol/` | What the watch understands: [description](protocol/PROTOCOL.md), pictures, test data | |
| `simulator/` | The watch on a PC, with [InfiniSim](https://github.com/InfiniTimeOrg/InfiniSim) | |
| `docs/preview/` | Clickable previews for the browser: `watch.html` and `admin.html` (built by `build.py`), hand-written copies of the screens and rules | |
| `tools/` | Firmware build, signing key, sample plans, picture font | |

GitHub builds the firmware update file and the app on every push: *Actions*, then *Build*, then *Artifacts*. From
`main` they are also published as the release *latest*, once the repository has a signing key
(`tools/make_signing_key.sh`). Without that key every build has to be installed anew.

## Build and try

```sh
git submodule update --init firmware/src/libs simulator/InfiniSim
git -C simulator/InfiniSim submodule update --init lv_drivers

tests/firmware/run.sh                  # routine engine tests
tools/build_firmware.sh                # watch firmware, needs Docker
(cd companion && ./gradlew :core:test :app:assembleDebug)

# Watch on the PC. Needs CMake, Ninja, SDL2, libpng, Pillow and lv_font_conv (npm)
cmake -G Ninja -S simulator -B simulator/build && cmake --build simulator/build
mkdir -p run/src && cd run
python3 ../tools/make_plan.py now 4 src/plan.dat     # a morning that began 4 minutes ago
../simulator/build/InfiniSim/littlefs-do mkdir /routine
../simulator/build/InfiniSim/littlefs-do cp src/plan.dat /routine/
../simulator/build/InfiniSim/infinisim               # left mouse button = finger, right = watch button
```
