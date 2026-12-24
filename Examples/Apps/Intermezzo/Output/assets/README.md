# Intermezzo — micro-breaks for UNA

**Sat too long? Walk two minutes.**

![Demo: the day filling in, a break prompt, a two-minute walk, back to the day, the HOURS page and the punch-card look](demo.gif)

▶ **[Download the demo (MP4, 21 s)](https://raw.githubusercontent.com/kahchan/una-sdk/intermezzo/Examples/Apps/Intermezzo/Output/assets/demo.mp4)**: the same real simulator frames, at 1080 px.

## What it does

Small lab studies found that short, frequent walking breaks gave lower blood glucose than unbroken sitting. Intermezzo asks for a 2-minute walk after about 30 minutes of sitting. It makes no health claim.

| | |
|---|---|
| ![Day](gallery/02_day.png) | **Your day as 144 pins.** Each pin is 10 minutes. Amber is where you moved. There is no text on the face; one press of R1 shows the numbers. |
| ![Prompt](gallery/03_prompt.png) | **Sat 40 minutes? Two soft bumps.** R1 to go, R2 for later. It waits for :20 or :50 past the hour when it can, so it does not cut into a call, and stays quiet when you are already walking. |
| ![Walk](gallery/04_walk.png) | **Walk two minutes.** Or do star jumps, or take the stairs. The pins fill as you move and the break counts itself (done at 9 of 12). Then the screen closes. |
| ![Hours](gallery/05_hours.png) | **Only in your hours and days.** Weekdays 09:00–17:30 at first. R1, then L2 opens HOURS, in 15-minute steps. |
| ![Punch card](gallery/06_card.png) | **Or wear it as a punch card.** R1, then L1 swaps the look. |

## Details

- Not a fixed timer: the sit clock counts real stillness from the watch's motion sensors. If the watch is off your wrist, it stays quiet.
- You have to move: a break counts when you have moved, not when you press a key.
- The screen is a guest: R2 always leaves, and it closes by itself.
- The icon says "UP" in Morse code, on a punch card.
- Buttons follow the UNA convention: R1 select, R2 back; on HOURS, L1 and L2 are up and down.
- Built and tested in the simulator on a Mac; 0.2.0 is not yet checked on a watch.

Built with the UNA SDK. Source: [`Examples/Apps/Intermezzo`](../../).
