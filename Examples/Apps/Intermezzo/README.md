# Intermezzo

A micro-break app for the UNA watch (December 2026 competition entry). After about 30 min of sitting it asks for a 2-minute walk (or any other real movement). Your day shows as 144 pins, one for each 10 minutes. The showcase is in [`Output/assets/README.md`](Output/assets/README.md).

- `Software/Libs/Header/Day.hpp`: the rules (sit clock, snap to :20/:50, burst, snooze, 144-cell log). It has no SDK includes, and it takes the clock from the caller.
- `Software/Libs/Sources/Service.cpp`: the resident autostart service. It reads activity, steps and touch (and the accelerometer in a break), vibrates, takes the screen on Due and saves `intermezzo.bin`, `look.bin` and `window.bin`.
- `Software/Apps/LVGL-GUI/gui/src/`: `GuiApp.cpp` (keys, snapshots) and `DayPainter.cpp` (the one painter for the day, numbers, HOURS, prompt and walk pages in both looks). `glyphs.cpp` is generated.
- `Tests/day_test.cpp`: the host test for `Day.hpp`. From this folder, run `c++ -std=c++17 -ISoftware/Libs/Header Tests/day_test.cpp -o /tmp/day_test && /tmp/day_test`.

The App ID is `5961B0B24EE509D1`, from the store. It is set in `Software/Apps/Intermezzo-CMake/CMakeLists.txt` (`APP_ID`) and in `Output/app-manifest.json` (`id`).

Device build: set `UNA_SDK`, put the ARM toolchain on `PATH`, then `cmake -S Software/Apps/Intermezzo-CMake -B build -DUNA_PYTHON_EXECUTABLE=<python with pyelftools>` and `cmake --build build`. The output is `Output/Intermezzo_0.2.0.uapp`.

Simulator (needs SDL2): `cmake -S Software/Apps/LVGL-GUI/simulator -B Software/Apps/LVGL-GUI/simulator/build && cmake --build Software/Apps/LVGL-GUI/simulator/build`, then run `IntermezzoSimulator` from `Software/Apps/LVGL-GUI/simulator/build/bin`. These variables work only in the simulator:

- `INTERMEZZO_SIM_DAY=1`: plays the sample day as activity (Monday).
- `INTERMEZZO_SIM_TIME=HH:MM`: the start time. `INTERMEZZO_SIM_SPEED=n`: the clock runs n times faster.
- `INTERMEZZO_SIM_BACKFILL=1`: plays the sample day up to the start time first.
- `INTERMEZZO_SIM_CREDIT=0|1`: turns the lunch credit off or on.
- `INTERMEZZO_SIM_COMPLY_DELAY=s`: the sample person walks s seconds after a Due.
- `INTERMEZZO_SIM_KEY=1|2`: presses R1 (go) or R2 (later) on every prompt.
- `INTERMEZZO_SIM_FAULT=dead|steps|jumps|stuck`: no sensor reports; only steps report; only the accelerometer sees the break; always "walking" with no steps.
- `INTERMEZZO_SIM_R2=ms`: presses R2 after ms. `INTERMEZZO_SIM_SUSPEND=ms`: suspends the GUI after ms.
- `INTERMEZZO_SIM_NUMBERS=1`: presses R1 on the day page. `INTERMEZZO_SIM_SWAP=1`: presses R1, then L1 (swaps the look). `INTERMEZZO_SIM_HOURS=row`: opens the HOURS page on that row (0 DAYS, 1 FROM, 2 TO). `INTERMEZZO_SIM_WINDOW=from,to,every`: sets the prompt window at start, in quarter-hours (`28,70,1` = 07:00–17:30, every day); not saved.

The store package is `Output/Release/Intermezzo_0.2.0.zip`: the manifest, the `.uapp`, the icons and the store previews. Built and tested in the simulator on a Mac; 0.2.0 is not yet checked on a watch.
