# FocusPineTime

A smartwatch for small children on the open [PineTime](https://pine64.org/devices/pinetime/) hardware: a simple
clock and a morning routine in pictures, set up from a parent's Android phone.

| | |
|---|---|
| ![Routine](docs/screens/step.png) | The routine is drawn on the clock, each step at its real minutes. The current step is a wedge that the long hand uses up. A tap finishes it. |
| ![Overdue](docs/screens/overdue.png) | A step stays until it's tapped. Overdue time grows in orange behind the long hand. |
| ![Star](docs/screens/star.png) | Everything done by leave time earns a star. |
| ![Clock](docs/screens/clock.png) | The coming routine shows up to an hour ahead. Otherwise it's just a clock to learn the time on. |
| ![Parent gate](docs/screens/gate.png) | There is nothing else: no other apps, no notifications, no menus. Settings are behind a sum: hold the button for a second. Sleep locks the watch again. |

The phone works out weekdays and holidays and sends finished days for two weeks. After that the watch needs no phone.

**State:** runs in the simulator and builds for the watch. Not yet tried on a real watch or over real Bluetooth.

## What is where

| Path | What | License |
|---|---|---|
| `firmware/` | Watch firmware, a fork of [InfiniTime](https://github.com/InfiniTimeOrg/InfiniTime) 1.16.1 | GPL-3.0 |
| `companion/` | Android app (13 or newer), English and German | |
| `protocol/` | What the two say to each other: [description](protocol/PROTOCOL.md), pictures, test data | |
| `simulator/` | The watch on a PC, with [InfiniSim](https://github.com/InfiniTimeOrg/InfiniSim) | |
| `docs/preview/` | Clickable previews for the browser: `watch.html` and `phone.html` (built by `build_phone.py`), hand-written copies of the screens and rules | |
| `tools/` | Firmware build, sample plans, picture font | |

GitHub builds the firmware update file and the app on every push: *Actions*, then *Build*, then *Artifacts*.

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
