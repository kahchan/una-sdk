# Shuttle

The 20 m beep test (Leger multistage shuttle run) for the UNA watch. Phase 6a: service, the five-screen GUI, result history, peak heart rate and store packaging. See `/PLAN.md` in the repo root.

- `Software/Libs/Header/Schedule.hpp`: the Leger table and beep times.
- `Software/Libs/Header/History.hpp`: the last 10 results and their 63-byte file format (version, count, slots, sum). No SDK includes.
- `Software/Libs/Header/Test.hpp`: the test logic. It has no SDK includes, and it takes the clock from the caller.
- `Software/Libs/Sources/Service.cpp`: sleeps until the next beep, plays buzzer and vibration, logs lateness. Connects the heart rate sensor from the count-in until the test ends and keeps the highest valid bpm (`Snapshot.peakHr`; 0 means no reading). Saves each finished test, with that peak in `Result.hr`, to `Data/history.bin` in the app's folder (the simulator keeps it in `Software/Output/Data/`). A bad or missing file is an empty history.
- `Software/Apps/LVGL-GUI/gui/src/`: `GuiApp.cpp` (buttons, snapshots, hands) and `DialPainter.cpp` (paints the exported dial runs and glyphs). `assets/images/shuttle_assets.cpp` is generated: run `tools/export.sh` in the repo root (needs Chrome, node, Python with Pillow, network for the fonts).
- Canvas-match proof: `node tools/frames.js design/canvas refs.html refs`, screenshot it with headless Chrome (240 px wide, 1440 px high), then diff each 240 px band against a simulator `UNA_SIM_DUMP` shot of the same screen (`SHUTTLE_SIM_SHOW=2,7,4,0,25` for run).
- `Tests/`: host tests. The build line is at the top of each file.

The App ID is `E86A7B51729C37DE`, from the store. It is set in `Software/Apps/Shuttle-CMake/CMakeLists.txt` (`APP_ID`) and in `Output/app-manifest.json` (`id`). The simulator reads the CMake value. `tools/package.sh` stops if the two differ. The icons in `Resources/` come from the canvas (`tools/icon.sh`).

The Result screen shows PEAK HR as a third column ("--" with no reading). History has a fourth column, HR.

Simulator (needs SDL2; `simulator/ConfigurationSimulator.hpp` has `HEAT_RATE_SIM_ENABLE 1`, so a test gets a simulated heart rate): `cmake -S Software/Apps/LVGL-GUI/simulator -B Software/Apps/LVGL-GUI/simulator/build && cmake --build Software/Apps/LVGL-GUI/simulator/build`, then run `ShuttleSimulator` from `Software/Apps/LVGL-GUI/simulator/build/bin`. These variables work only in the simulator:

- `SHUTTLE_SIM_START=1`: press R1 after 1 s.
- `SHUTTLE_SIM_MISS=30,31`: press L2 at beep 30 and beep 31.
- `SHUTTLE_SIM_SHOW=state,level,shuttle,warning,percent`: show one frozen screen (state 0 ready, 1 count-in with shuttle as the digit, 2 run, 3 result).
- `SHUTTLE_SIM_SEED=1`: show the canvas's 10 sample rows as the history (in memory, not saved).
- `SHUTTLE_SIM_HISTORY=open_ms[,back_ms]`: press L1 at open_ms, then R2 at back_ms.
- `SHUTTLE_SIM_QUIT_MS=<ms>`: exit after that time.

Device build: set `UNA_SDK`, put the ARM toolchain on `PATH`, then `cmake -S Software/Apps/Shuttle-CMake -B build -DUNA_PYTHON_EXECUTABLE=<python with pyelftools>`.

Store package: build the device `.uapp`, then `tools/previews.sh` (simulator shots into `Output/assets/previews/`) and `tools/package.sh` (writes `Output/Release/Shuttle_<version>.zip`).
