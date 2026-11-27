<h1 align="center">breadsim</h1>

<p align="center">
  <b>A circuit simulator on a 3D breadboard.</b><br>
  Plug in parts, watch the current flow, hear the buzzer, program the microcontroller.
</p>

<p align="center">
  <a href="https://atsukoro1.github.io/breadsim/"><b>▶ Try it in your browser</b></a>
</p>

<p align="center">
  <a href="https://github.com/Atsukoro1/breadsim/actions/workflows/pages.yml"><img alt="Deploy" src="https://github.com/Atsukoro1/breadsim/actions/workflows/pages.yml/badge.svg"></a>
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-00599C">
  <img alt="Targets" src="https://img.shields.io/badge/builds-desktop%20%7C%20WebAssembly-654FF0">
  <img alt="Rendering" src="https://img.shields.io/badge/rendering-raylib%205.5-black">
  <img alt="Parts" src="https://img.shields.io/badge/parts-2%2C282-ffcc48">
  <img alt="Tests" src="https://img.shields.io/badge/core%20tests-40%20passing-7ee896">
</p>

![A 555 timer, a 4026 counter and a 7-segment display counting on the breadboard](docs/screenshots/counter.png)

Everything is C++: the solver, the board model, the rendering and the
interface. There is no JavaScript framework and no three.js. The same code
builds as a desktop app and, through Emscripten, as one WebAssembly module.

Every picture on this page was saved by the app itself, with
`breadsim --screenshot`.

## Contents

- [What you can do](#what-you-can-do)
- [The parts](#the-parts)
- [Examples that come with it](#examples-that-come-with-it)
- [Controls](#controls)
- [Building](#building)
- [How it works](#how-it-works)
- [What is not done](#what-is-not-done)
- [Third-party material](#third-party-material)

## What you can do

### Build on a real breadboard

Parts go into holes, and holes in the same strip are connected, as on a real
board. The simulator solves the circuit live, about 10,000 steps per second of
circuit time. Yellow beads move along every wire and part, faster where more
current flows. The gauge at the top left shows what the 9 V battery supplies.

![A 555 and a 4017 running a light along an LED bar graph](docs/screenshots/chaser.png)

### Pick from 2,282 parts

**Tab** opens the inventory. Type to search, click a part to put it in your
hand. About 2,200 of the parts are real diodes and transistors with their
SPICE parameters, read at start-up from the Qucs-S component libraries. Drop
any SPICE or Qucs `.lib` file on the window to add more.

![The parts inventory, showing the chips tab](docs/screenshots/inventory.png)

### Program a microcontroller

Two chips run a program you write inside the app: **Micro 8** (5 pins) and
**Micro 28** (20 pins). Select one and press **E**. Programs are Lua with the
functions of an Arduino sketch:

```lua
function setup()
  pinMode(0, OUTPUT)
end

function loop()
  digitalWrite(0, HIGH)
  delay(500)
  digitalWrite(0, LOW)
  delay(500)
end
```

The editor shows whether the chip is running, the line of any mistake, which
program pin is which leg, and what the program printed. The bench keeps
running underneath, so an uploaded program shows its effect at once.

![The program editor with a counter program and its printed output](docs/screenshots/code.png)

Available functions: `pinMode`, `digitalWrite`, `digitalRead`, `analogRead`
(0 to 1023), `analogWrite` (0 to 255), `tone`, `noTone`, `delay`, `millis`,
`micros` and `print`. A program that never pauses cannot freeze the bench,
and programs have no access to files or the system.

### Hear and sense

A buzzer and a piezo speaker play through your computer's speakers. A light
sensor, a thermistor and a water sensor change resistance as you press **[**
and **]**. Click a part to see its voltage, current and a small trace.

![A 555 tone circuit with the push button held and its readings shown](docs/screenshots/tone.png)

### Save your work

**F5** saves the bench and **F9** loads it. Boards are plain text (`.bsim`),
programs included, so they can be read, compared and shared.

## The parts

| Group | What is in it |
| --- | --- |
| Basics | resistor, capacitor, potentiometer, switch, push button, wires, 9 V battery |
| Diodes | signal, rectifier, Schottky and Zener diodes; LEDs in several colours; an RGB LED |
| Transistors | 1,225 bipolar (NPN and PNP), 496 MOSFETs, 146 JFETs |
| Timers and counters | 555, 4017, 4026, 4040, 74HC160, 74HC161, 74HC163 |
| Memory | 74HC74 and 4013 flip-flops, 74HC595 and 74HC164 shift registers |
| Decoders and arithmetic | 74HC138, 74HC139, 74HC151, 74HC157, 74HC283, 4511 |
| Logic gates | 19 chips: NAND, NOR, AND, OR, XOR and inverters in 74HC and 4000 series |
| Analogue | LM358 op-amp, LM393 comparator |
| Displays | 7-segment display, ten-LED bar graph |
| Sound and sensors | buzzer, piezo speaker, light sensor, thermistor, water sensor |
| Microcontrollers | Micro 8 and Micro 28, programmed in Lua |

The chips' pin layouts were checked against the manufacturers' datasheets.

## Examples that come with it

**Esc → Examples** loads any of these.

| | |
| --- | --- |
| ![Counting display](docs/screenshots/counter.png) **Counting display.** A 555 ticks, a 4026 counts, a 7-segment display shows the count. | ![Light chaser](docs/screenshots/chaser.png) **Light chaser.** A 555 and a 4017 run a light along a bar graph. |
| ![Binary counter](docs/screenshots/binary.png) **Binary counter.** A 74HC161 counts in binary on four LEDs. | ![Light-controlled tone](docs/screenshots/tone.png) **Light-controlled tone.** A 555 tone whose pitch follows a light sensor. |
| ![Water alarm](docs/screenshots/alarm.png) **Water alarm.** A microcontroller reads a water sensor and sounds a buzzer. | ![Op-amp dimmer](docs/screenshots/dimmer.png) **Op-amp dimmer.** An op-amp follows a knob and dims an LED. |
| ![Two-transistor blinker](docs/screenshots/blinker.png) **Two-transistor blinker.** Two transistors take turns lighting an LED each. | ![The examples menu](docs/screenshots/examples.png) **Switch and LED** is the eighth: the simplest circuit, with a capacitor that fades the LED out. |

## Controls

| Key or mouse | What it does |
| --- | --- |
| **1** to **9**, **0** | pick a hotbar slot: hand, wire, eraser, then seven parts |
| **Tab** | open the inventory; type to search |
| Click a hole, then another | place the part in your hand |
| Click a part (with the hand) | select it and see its readings |
| Drag a part, or one of its ends | move it, or move that leg |
| Drag the bench, scroll | turn the view, zoom |
| **[** and **]** | change the selected part's value, knob position, or a sensor's light, heat or wetness |
| **Space** | toggle a switch; hold a push button |
| **E** | open the selected microcontroller's program |
| **Ctrl+Enter**, **Esc** (in the editor) | upload and run; close, uploading any changes |
| **Del** | remove the selected part |
| **Alt** | show every part's reading |
| **C**, **M** | current beads on or off; sound on or off |
| **F5**, **F9** | save, load |
| **Esc** | back out one step, then the menu |

## Building

Needs CMake and a C++20 compiler. raylib 5.5 is downloaded at configure time.

Desktop:

```bash
cmake --preset native && cmake --build --preset native && ctest --preset native
```

```bash
./build/native/breadsim
```

WebAssembly (needs the Emscripten SDK; adjust the path to yours):

```bash
source ~/emsdk/emsdk_env.sh && cmake --preset web && cmake --build --preset web && ctest --preset web
```

The web app ends up in `build/web/`; serve that folder over HTTP.

Every push to `main` is built, tested and published to
<https://atsukoro1.github.io/breadsim/> by
[.github/workflows/pages.yml](.github/workflows/pages.yml).

To save a picture of any example without opening a window:

```bash
./build/native/breadsim --screenshot chaser.png chaser 120
```

## How it works

- **Solver.** Modified Nodal Analysis with Newton-Raphson for nonlinear parts,
  backward Euler in time, and a step that halves itself when a circuit
  switches too fast to follow.
- **Devices.** Diodes follow the Shockley equation, bipolar transistors the
  Ebers-Moll model, MOSFETs and JFETs their level-1 models, all with the
  parameters from each part's SPICE model.
- **Chips** are behavioural: each reads its input pins once per step and
  drives its outputs through a small resistance.
- **Microcontrollers** run their program on a Lua interpreter built into the
  simulator, a slice of program per simulation step.

```
core/         the simulator: no graphics, no dependencies
  solver/     the equations
  devices/    one file per component family, chips included
  catalog/    the parts and the SPICE and Qucs importers
  board/      what is plugged in where, and the circuit that makes
app/          the raylib application: 3D scene, HUD, inventory, code editor
tests/        40 tests of the core, run natively and as WebAssembly
third_party/  the Lua interpreter
```

[ARCHITECTURE.md](ARCHITECTURE.md) describes each piece and how they depend
on each other. [ROADMAP.md](ROADMAP.md) lists what is done and what is next.

## What is not done

- The WebAssembly build compiles and passes the core tests under Node, but
  drawing, sound, saving and the code editor have not been checked in a real
  browser.
- Tones above about 1 kHz come out flat: chips react one 0.1 ms step late.
- Microcontroller programs are Lua. Real Arduino C++ sketches and AVR firmware
  do not run.
- The code editor has no text selection, undo or find.
- There is no multimeter or oscilloscope yet, only the readings on each part.
- Manufacturer models that are whole subcircuits are not imported.

## Third-party material

- `app/assets/library/*.lib` are from [Qucs-S](https://github.com/ra3xdh/qucs_s)
  and are GPL-2.0-or-later; see `app/assets/library/README.md`.
- `app/assets/*.ttf` are DejaVu fonts, under their own free licence.
- `third_party/lua/` is Lua 5.4.7 from [lua.org](https://www.lua.org),
  unchanged apart from leaving out its two command-line programs; MIT licence.
- [raylib](https://www.raylib.com) 5.5 is fetched at build time; zlib licence.

The project's own code has no licence chosen yet.
