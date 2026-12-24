# Shuttle — the 20 m beep test for UNA

**Get fitter in 2027. Measure it monthly.**

![Demo: count-in, the sweep hand pacing shuttles, a level change, 1 MISS, the result and History](demo.gif)

▶ **[Download the demo with sound (MP4, 28 s)](https://raw.githubusercontent.com/kahchan/una-sdk/shuttle/Examples/Apps/Shuttle/Output/assets/demo.mp4)**: the same real simulator frames, with the watch's own beeps.

## What it does

New Year fitness goals fail because progress is invisible. Shuttle makes it measurable: one 20 m beep test a month, run from your wrist, with no phone, no speaker and no GPS.

| | |
|---|---|
| ![Run screen](gallery/02_run.png) | **A beep, a buzz and a sweep hand pace every shuttle.** The sweep hand turns once per 20 m shuttle, so you can see if you are early or late. A triple beep marks each new level. |
| ![1 MISS](gallery/03_miss.png) | **Missed a line? One press.** The dial shows 1 MISS. Two in a row end the test, as in the standard protocol. |
| ![Result](gallery/04_result.png) | **Your result.** Level and shuttle, distance, estimated VO2max and peak heart rate from the wrist sensor. |
| ![History](gallery/05_history.png) | **Your year in one screen.** The last 10 tests with their date, level, VO2max and heart rate, so you can see the trend over the year. |

## Details

- The Léger 20 m multistage protocol: 21 levels, 8.5 km/h rising by 0.5 km/h per level.
- The face is a vintage track stopwatch: a level register at 12, a shuttle register at 6, and a lane-pacer sweep hand.
- Sensors: heart rate (optional; the app works without a reading).
- Mark out your own 20 m course with two lines. No GPS needed, so it works indoors.
- Buttons: R1 starts, L2 marks a miss, hold R2 to stop, L1 opens History. A press of R2 cancels the count-in.
- The app closes by itself when you do not use it. A running test stays open.

Built with the UNA SDK. Source: [`Examples/Apps/Shuttle`](../../).
