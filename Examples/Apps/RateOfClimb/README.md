# Rate of Climb

An app for the UNA watch that counts the metres you climb on foot, all day, with no start and no stop. The metres add up towards 15 real peaks, from Rangitoto (260 m) to Olympus Mons on Mars (21,287 m). The dial is a hut plate with a needle that shows how fast you climb. Version 0.1.0. It is tested in the simulator and with host tests only, not on a watch.

## How it counts

The service reads air pressure and steps. The rules and their numbers are in `Software/Libs/Header/Climb.hpp`.

| Item | Rule |
|---|---|
| Height | the median of each 10 s of air pressure, judged 10 s later |
| Smallest climb | 2 m; more in wind (5 times the scatter of the pressure) |
| On foot | at most 0.35 m for each step |
| Lift | more metres than the steps explain, or faster than 0.9 m/s for 4 s. It is listed, but not counted |
| Slow weather | the low point rises by 1 m a minute, so a slow change of pressure is not a climb |
| Fast weather | 5 m or more of drift in 10 minutes at rest puts the count on hold. The metres are kept, and they count when the weather is quiet again |

You can take a climb off, or count a lift, in the list of the day.

## What the count gets wrong

`Tests/climb_test.cpp` makes 200 random versions of each case. The noise in it is an assumption, not a recording from a watch.

| Case | True | Counted |
|---|---|---|
| One storey of stairs | 2.9 m | 3.1 m |
| Four storeys | 12 m | 12.2 m |
| A hill at 8 % | 194 m | 194.5 m |
| A hill at 1.5 % | 36 m | 32 m |
| A mixed day | 41.7 m | 45.8 m |
| One storey up and down, again and again, with no rest | 15 m | 0.7 m |
| An hour of flat walking in wind | 0 m | 5 m |
| An hour of flat walking in a gale | 0 m | 29 m, at worst 55 m |
| An hour of flat walking in a violent front (9 hPa an hour) | 0 m | 76 m |
| A lift for one storey | 0 m | about 3 m |

- A climb by car or bike is listed as a lift.
- Doors and air conditioning that change the pressure of a building can add about 6 m a day.
- The metres that you climb while the watch restarts are lost. A crash can cost the last minute.

## The service

- It starts with the watch (`APP_AUTOSTART`) and goes on when the app closes.
- With the app closed, it asks for a sample each 2 s, in groups of 20 s. In the host test it wakes 164 times in an hour at rest. A sample each 5 s would wake it less, but the errors in wind are then much larger.
- With the app open, it asks for a sample each second.
- The log is one file, `Data/log.bin`. A new file replaces the old one only when it is complete.
- At a peak, the watch buzzes two times and the app comes to the front. This also happens if another app is on the screen.

## Buttons

| Screen | L1 | L2 | R1 | R2 |
|---|---|---|---|---|
| First open | - | - | go on | exit |
| Dial, On hold | - | days | peaks | exit |
| Peaks | next | previous | - | back |
| Days | newer | older | the day | back |
| A day | newer | older | take off, or count | back |
| Peak reached, lap done | - | - | go on | exit |

The app closes after 60 s with no button, or after 10 minutes during a climb. The count goes on.

## Code

- `Software/Libs/Sources/Climb.cpp`: from pressure and steps to climbs. No SDK includes.
- `Software/Libs/Sources/Log.cpp`: the total, the peaks and the last 7 days. No SDK includes.
- `Software/Libs/Sources/Service.cpp`: sensors, saves and the cue at a peak.
- `Software/Apps/LVGL-GUI/gui/src/Screens.cpp`: paints each screen into one image, with no LVGL.
- `Software/Apps/LVGL-GUI/gui/src/GuiApp.cpp`: buttons, and which screen shows.
- `glyphs.cpp` and `outlines.cpp` in `assets/images` are generated: the letters from Oswald, and the outlines of the peaks from elevation data.

Tests: `Tests/build.sh <folder>` builds and runs all of them in about 20 s. `Tests/compare.py` holds the drawn screens against the design. `Tests/seed.cpp` writes a log to start the simulator from. `Tests/icon.cpp` draws the icons.

Simulator: set `UNA_SDK`, then `cmake -S Software/Apps/LVGL-GUI/simulator -B Software/Apps/LVGL-GUI/simulator/build`, build it, and run `RateOfClimbSimulator` from `build/bin`. `ROC_SIM_TIME=<unix seconds>` sets the date. The simulator has steps only when its GPS has a fix.

Watch: put the ARM toolchain on `PATH`, then `cmake -S Software/Apps/RateOfClimb-CMake -B build -DUNA_PYTHON_EXECUTABLE=<python 3.10 or later, with pyelftools>`, and build it.

## Before a release

- Replace the placeholder App ID in `Software/Apps/RateOfClimb-CMake/CMakeLists.txt` and `Output/app-manifest.json`.
- Test on a watch: battery use, the noise of the pressure sensor, the delay of the step counter, the start after a reboot, and the groups of 20 s.
- Oswald has the SIL Open Font License 1.1. The app contains pictures of the letters, not the font file.
- The peak outlines come from AWS Terrain Tiles (Earth), MOLA (Mars) and Magellan (Venus), stretched upward. Check which credit lines they ask for, and put them in the store text.
