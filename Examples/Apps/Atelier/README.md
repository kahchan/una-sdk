# Atelier

Vintage watch faces, working complications. One clockface app for the UNA watch with eight analogue faces. Each face's complication shows your own data.

![Demo: the Diver bezel fills with steps until the goal, then the eight faces](Output/assets/demo.gif)

## The faces

| | Face | The complication shows |
|---|---|---|
| ![](Output/assets/previews/01_field.png) | **Field** | Minute track lights up with your steps; turns yellow at your goal |
| ![](Output/assets/previews/02_diver.png) | **Diver** | Red-and-blue bezel fills with your steps; pip turns yellow at your goal |
| ![](Output/assets/previews/03_doctor.png) | **Doctor** | Swiss snail pulsometer points at your resting heart rate |
| ![](Output/assets/previews/04_track.png) | **Track** | Coach's stopwatch registers: active minutes and floors |
| ![](Output/assets/previews/05_panda.png) | **Panda** | Chronograph registers: steps and active minutes |
| ![](Output/assets/previews/06_tricompax.png) | **Tricompax** | Three registers: steps, floors and active minutes |
| ![](Output/assets/previews/07_driver.png) | **Driver** | Dial turned 45° for the wheel; fuel gauge = battery, rev counter = steps in the last hour |
| ![](Output/assets/previews/08_pilot.png) | **Pilot** | Altimeter: altitude and today's climb |

Registers read as a share of your own daily goals (from the watch settings). A register whose goal is passed gets a yellow rim:

| | | |
|---|---|---|
| ![](Output/assets/previews/09_diver_goal.png) | ![](Output/assets/previews/10_field_goal.png) | ![](Output/assets/previews/11_track_goal.png) |

## How it works

- **A different watch each day, or your pick.** The face changes at local midnight, like picking a different watch from your watch box. The companion **Atelier Picker** app (`Examples/Apps/AtelierPicker`) shows each face full size: L1/L2 browse, R1 picks, R2 goes back, and "Rotate daily" returns to the roll. With no key for 30 seconds the picker closes by itself, because its sample face shows a fixed 10:09. The two apps share the choice through the watch's `SharedData` folder.
- **Made for this screen.** Every face is drawn for the 240 × 240, 64-colour display: hard edges, a pixel font for small text, odd-width hands that turn about one centre pixel.
- **Eight faces in one small app.** The dials are stored as compressed colour runs (about 45 KB for all eight) and painted straight from that data, so nothing large sits in memory.
- **Power.** The face updates once a minute and only listens to the sensors the current face shows. Pilot asks for the altitude once a minute.
- **No reading, no needle.** A needle stays hidden until its sensor gives a first reading for the face, so an old value never looks current. A sensor that does not connect is tried again each minute.

Sensors: step counter, activity minutes and floors, daily heart-rate metrics (resting HR), battery level, altimeter.

Built with LVGL and tested on a Mac, in the simulator and with host tests. Not tested on a watch. The screenshots above are frames from the simulator.

## Tests

`Tests/` runs the real service and the real screens of Atelier and Atelier Picker on a fake kernel with a virtual clock. It loses messages, refuses sensors and fails file reads. Set `UNA_SDK`, then run this from this folder:

```bash
cmake -S Tests -B /tmp/atelier-tests && cmake --build /tmp/atelier-tests -j && ctest --test-dir /tmp/atelier-tests --output-on-failure
```
