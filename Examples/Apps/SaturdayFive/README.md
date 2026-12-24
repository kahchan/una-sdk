# Saturday Five

Run 5 km every Saturday. The route of each run is inked into a rosette, one line for each Saturday of the year. The
design is in `design/SPEC.md` at the top of this project.

Version 0.2.0. It was tested in the simulator only. No watch has run it.

## How it is built

- **Service** (`Software/Libs`): GPS, the clock, the state of the run, the buzz, and all writes to files.
  `Run.cpp` holds the distance and the GPS gaps. `Route.cpp` makes a line of the rosette from a track. Neither one includes
  the SDK.
- **GUI** (`Software/Apps/LVGL-GUI`): one 240 × 240 picture. `Screens.cpp` paints each screen from plain values.
  `GuiApp.cpp` holds the buttons and the screens between two runs. It only reads the files, and only after a snapshot says
  that they changed.

Files, in `Data/`: `state.bin` (ID, names, rival, last run), `courses.bin`, `y2026.bin` (the lines of one year),
`t2026_49.bin` (the track of one week), `going.bin` (the run on its way, saved each 30 s), `pending.bin` (a finished run
that is not inked yet), `others.bin` (the list of the newest 20 kept runs), `k*.bin` (the track of a kept run).

## Things to change easily

- `kOtherDaysCount` in `Service.hpp`: `false` means that only a run on a Saturday is inked.
- `kSaveMs` and `kAwayMs` in `Service.cpp`: how often a run is saved, and how long the watch can be off before the app asks.
- `kFinishM`, `kNearlyM`, `kAskFromMs`, `kLostMs` in `Run.hpp`: the limits for the finish and for a lost GPS.

## Test

```
Tests/build.sh /tmp/saturdayfive-tests
```

This runs three programs: the run logic on two GPX tracks, the service through a year of cases with a virtual clock, and
each screen (saved as pictures, with a count of the instructions).

## Simulator

`FIVE_SIM_TIME=<unix seconds>` sets the date. `FIVE_SIM_SPEED=<n>` makes the service's clock n times faster.
`tools/replay.py` makes a replay file from a GPX track, with the same speed.
`seed_year` (from `Tests/build.sh`) writes the files of a full year.

## Before a release

- Get a real App ID. `0000000000000005` is a placeholder.
- The two tracks in `design/gpx` come from OpenStreetMap (© OpenStreetMap contributors). They are not in the app.
- The typeface is Abril Fatface (SIL Open Font License 1.1).
