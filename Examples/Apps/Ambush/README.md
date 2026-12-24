# Ambush

A HIIT timer for the UNA watch that does not tell you when. You set a length and start. After the warm-up the app picks random moments to go hard, and it buzzes and beeps to start and to stop each one. Version 0.1.0. It is tested in the simulator only, not on a watch.

## The dial

The ring is the whole session and the hand moves clockwise from 12. The numerals count the minutes left, so the hand points at the time left. The dial never shows a burst that has not started; `Tests/dial_test.cpp` checks this.

The centre shows the time left, as large as it fits. A run shows no words: the colour of the centre and the place of the hand show the phase. In a burst, red fills the whole inside of the ring and the time becomes much larger. The panel shows red and cobalt at the same brightness, so it is the size, and not the colour, that separates Hard from Easy.

Each burst that has started leaves a red mark. The mark is hollow if your heart rate did not get high enough (see Hits).

Up to 60 minutes, a mark is at the time of its burst, and short bursts are drawn a little wider so that you can see them. Above 60 minutes the marks would blur, so each 5 minutes with a burst becomes one frame. The hollow share of a frame is the share of its bursts that you missed.

## The first-open screen

The first time the app opens, one screen shows what the four colours mean and which buzz starts and stops a burst: orange is warm-up, blue is easy, red is go, pale blue is cool-down. R1 goes on, and the screen does not come again. If you leave with R2, it comes the next time.

## The rules

All the numbers are at the top of `Software/Libs/Header/Session.hpp`.

| Item | Rule |
|---|---|
| Length | 19 steps from 8 to 240 minutes |
| Warm-up | a sixth of the session (12 to 2 o'clock), at least 3 and at most 10 minutes |
| Cool-down | a sixth of the session, at most 10 minutes |
| Burst | 10 to 40 s, 25 s on average |
| Wait between bursts | at least 20 s, at most 90 s up to a 30-minute session; then 1 s more for each minute, up to 5 minutes at 240 |
| Hard share of the middle part | about a third up to 30 minutes, 27 % at 60, 19 % at 120, 12 % at 240 |

Above 60 minutes, warm-up is 10 minutes and thus ends before 2 o'clock.

## Hits

Heart rate gives a score after each burst. It does not control the bursts. The rules are in `Software/Libs/Header/Score.hpp`.

- The target is 85 % of maximum heart rate.
- The app looks from the start of the burst to 20 s after its end, because heart rate is slow to rise.
- A burst under 20 s is not scored, because your heart rate cannot show it in time. It is about 3 in 10 bursts. Its mark stays solid, and it is not in the count.
- Hit: at least 2 trusted readings at the target. Miss: at least 5 trusted readings, and no hit. Other bursts are not judged, and their mark stays solid.
- The end screen shows, for example, `3 OF 4 HIT`. It counts only the judged bursts. If there are none, it shows the number of bursts.
- Maximum heart rate is the last of the 6 zone limits in the watch settings. The SDK does not document this meaning, so check it on a watch.

## Cues

| Moment | Buzz | Beep |
|---|---|---|
| Go | one long | one long, high |
| Ease off | two short | two short, low |
| Cool-down starts | soft bump | one, quiet |
| End, a bell that rings 3 times, 1 s apart | one long for each ring | a fast beat between two high notes |
| Each step when you set the length | sharp tick | very short tick |
| Pause, and each 30 s in a pause | click | two falling notes |

The light comes on for 5 s with each cue. It is not held, because a session can be 4 hours.

## Buttons and exits

| Screen | L1 | L2 | R1 | R2 | No key |
|---|---|---|---|---|---|
| First open | - | - | go on | exit | closes after 60 s |
| Set the length | longer | shorter | start | exit | closes after 30 s |
| Run | pause | pause | pause, but not in the first second | pause | goes on |
| Paused | - | - | resume | end | ends after 10 minutes |
| End | - | - | back to the start | exit | closes after 60 s |

On the length screen, hold L1 or L2 to wind on. A hold stops at 8 or 240 minutes, and a new press goes round. The dial turns with each step and settles in its place. R1 on the end screen stops the bell, but not in the first second, so that a late press to pause does not lose the result.

A black centre means that the clock does not run. Those screens (length, pause, end) and the first-open screen have button marks: a triangle goes on, a square ends, a cross closes the app. A run has none, because every button pauses.

If another screen comes to the front, a session goes on and the cues still come. Without a session, the app closes. The app keeps the last length (`Data/length.bin`) and that the first-open screen was read (`Data/learnt.bin`).

## Code

- `Software/Libs/Header/Session.hpp`: the random plan and the session state. No SDK includes.
- `Software/Libs/Header/Score.hpp`: hit, miss or not judged. No SDK includes.
- `Software/Libs/Sources/Service.cpp`: sleeps until the next event, then gives the cue. It sends the length, the seed and the elapsed time, and the GUI builds the same plan from them.
- `Software/Apps/LVGL-GUI/gui/src/Dial.cpp`: paints the dial into one image, with no LVGL.
- `Software/Apps/LVGL-GUI/gui/src/GuiApp.cpp`: buttons and screens.
- `assets/images/glyphs.cpp` is generated by `una-ambush/tools/glyphs.sh` from Oswald SemiBold. Oswald has the SIL Open Font License 1.1, which permits use in an app. The app contains pictures of the letters, not the font file.
- `Tests/`: host tests. The build line is at the top of each file.

Simulator: set `UNA_SDK`, then `cmake -S Software/Apps/LVGL-GUI/simulator -B Software/Apps/LVGL-GUI/simulator/build`, build it, and run `AmbushSimulator` from `build/bin`. The `AMBUSH_SIM_*` variables are described in `GuiApp.cpp`.

Watch: put the ARM toolchain on `PATH`, then `cmake -S Software/Apps/Ambush-CMake -B build -DUNA_PYTHON_EXECUTABLE=<python with pyelftools>`. The App ID is a placeholder. `una-ambush/tools/icon.py` draws the icons: the dial just after the first burst, in panel colours only.
