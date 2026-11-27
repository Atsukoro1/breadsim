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
  <img alt="Parts" src="https://img.shields.io/badge/parts-10%2C469-ffcc48">
  <img alt="Tests" src="https://img.shields.io/badge/core%20tests-53%20passing-7ee896">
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
circuit time. Current is shown the way Falstad, EveryCircuit and PhET show it:
small dots, all the same size and evenly spaced, ride along every wire and
through every part. Their speed follows the logarithm of the current, so a
microamp still creeps and an amp does not blur, and it is capped so they never
seem to run backwards; below a microamp they fade out. **View → as electrons**
turns them cyan and runs them the other way. The gauge at the top right shows
what the 9 V battery supplies.

![A 555 and a 4017 running a light along an LED bar graph](docs/screenshots/chaser.png)

### A compact, CAD-style window

The layout follows compact CAD and EDA tools (KiCad, Fusion, Altium) and VS
Code: a 30 px **menu bar** with icon buttons and tooltips for the tools, undo
and redo, run, step and speed; the **parts** in a searchable tree on the left;
an **inspector** on the right that shows whatever is selected; a 20 px
**status bar** with the tool's hint, the hole under the cursor and its
voltage. Two small buttons float in the corner of the bench (reset the view,
look from above), and the scope docks under the bench when it is open.

Either panel hides to give the bench the whole window: **Ctrl+B** for the
parts, **Ctrl+I** for the inspector (or the two buttons at the right of the
menu bar). **Ctrl+J** opens the scope, **Home** resets the view.

![The chaser with both panels hidden](docs/screenshots/minimal.png)

The inspector has real controls: a value field with **−** and **+**, a slider
for knobs and sensors, colour swatches for wires, the part's live readings and
a trace of its voltage and current, and Flip, Copy and Delete buttons.

What the menus and the bar give you is what Tinkercad, Falstad, EveryCircuit
and the like all have:

- **Run, pause and single step.** Pause freezes the circuit; a step moves it on
  one millisecond. The clock shows the simulated time.
- **Slow motion.** A tenth or a hundredth of full speed, to watch a 555 charge
  its capacitor or a counter clock over.
- **Undo and redo** for everything that changes the board, 200 steps deep.
- **Voltage view.** Every strip, rail and wire takes the colour of its voltage,
  from grey-blue at 0 V to orange at 9 V, so you see what the board joins
  together. Point at a hole to read its voltage.

![The voltage view on the two-transistor blinker](docs/screenshots/volts.png)

![Pin labels on a 555 and a 4026, with the wire tool in hand](docs/screenshots/pins.png)

Editing follows the same conventions:

- Select a resistor, capacitor or potentiometer, press **Enter** and type the
  value as you would write it: `4k7`, `100n`, `22 uF`, `1M`.
- **Ctrl+D** takes a copy of the selected part in hand, with its value, colour
  or program. **F** turns a part end for end, which reverses an LED or diode.
- Wires come in ten colours. A wire to a plus rail starts red and one to a
  minus rail black; **[** and **]** change it.
- While you place a part, the holes the board joins to the one under the
  cursor light up.
- **Pin labels.** Every chip has its pin names printed along the edges of its
  top, and modules, transistors and LEDs have theirs printed on the board
  beside their legs: supply pins red, ground dark. **View → Pin labels** (or
  **L**) turns them off, and then chips show their part number instead.
- Point at a hole and a tooltip says what its strip is joined to ("H4  555
  timer pin 3 OUT"), so you know where a wire will land before you place it.
  Point at a leg for its number, name and voltage.
- A part that burns out gets a warning badge that stays on it.

### Pick from 10,469 parts

The parts panel lists every part by category. **Ctrl+F** (or **Tab**) puts
the cursor in its search box; type, then click a part or press **Enter** to
take the first match in hand. About 10,400 of the parts are real diodes, transistors, MOSFETs and JFETs with
their SPICE parameters, read at start-up from the Qucs-S libraries and from
two collections on the ngspice site (see
[Third-party material](#third-party-material)). Drop any SPICE or Qucs `.lib`
file on the window to add more.

Parts take up room, as on a real board: a part will not go where its body
would run into another one. The marker under the cursor turns red there.
Jumper wires arch over everything.

![The parts panel searched for "sensor"](docs/screenshots/inventory.png)

### Program a microcontroller

Three parts run a program you write inside the app: an **Arduino Nano**
(22 pins, its own 5 V regulator and on-board LED), and the bare chips
**Micro 8** (5 pins) and **Micro 28** (20 pins). Select one and press **E**. Programs are Lua with the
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

| Group | Functions |
| --- | --- |
| Pins | `pinMode`, `digitalWrite`, `digitalRead`, `analogRead` (0 to 1023), `analogWrite` (0 to 255) |
| Time | `delay`, `delayMicroseconds`, `millis`, `micros`, `pulseIn` |
| Sound | `tone`, `noTone` |
| Servo | `servoWrite(pin, angle)`, `servoWriteMicroseconds`, `servoDetach` |
| Display | `lcd = LiquidCrystal(rs, en, d4, d5, d6, d7)`, then `lcd:begin`, `lcd:print`, `lcd:setCursor`, `lcd:clear` |
| Interrupts | `attachInterrupt(pin, function, RISING)`, `detachInterrupt` |
| Shift registers | `shiftOut`, `shiftIn` (they drive a real 74HC595 on the board) |
| Chip to chip | `serialWrite`, `serialAvailable`, `serialRead`: one wire, 2500 bits a second |
| Output | `print`, shown in the editor |

The editor has selection with Shift or the mouse, cut, copy and paste, undo
and redo, and find. A program that never pauses cannot freeze the bench, and
programs have no access to files or the system. A chip keeps running when you
change something else on the board; it restarts only when you upload.

### Build what Arduino projects are made of

Besides the Nano there is a servo, an HC-SR04 ultrasonic distance sensor, a
16×2 character LCD, a TMP36 temperature sensor, a PIR motion sensor, a
joystick, slide and tilt switches, an L293D motor driver and a 7805 regulator.
The sensors' surroundings (distance, temperature, motion) are set with a
slider in the inspector.

![A Nano measuring distance with an HC-SR04 and showing it on an LCD](docs/screenshots/parking.png)

![A Nano turning a servo to follow a potentiometer](docs/screenshots/servo.png)

### Measure with the oscilloscope

**O** opens a two-channel scope. Click a hole for the yellow probe and
Shift+click for the blue one. It shows both voltages over time, triggered so
that a repeating signal stands still, with each probe's voltage, range,
average, frequency and duty cycle, and the voltage between the two probes.

![The scope on a 555: the square output and the capacitor charging between a third and two thirds of the supply](docs/screenshots/scope.png)

### Hear and sense

A buzzer and a piezo speaker play through your computer's speakers; a motor
spins and a relay clicks over. A light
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
| Diodes, imported | about 4,300 more: rectifiers, Schottky and Zener diodes, varactors |
| Transistors | 3,876 bipolar (NPN and PNP), 1,536 MOSFETs, 662 JFETs. **R** changes a transistor's leg order if the library's guess is wrong |
| Timers and counters | 555, 4017, 4026, 4040, 74HC160, 74HC161, 74HC163 |
| Memory | 74HC74 and 4013 flip-flops, 74HC595 and 74HC164 shift registers |
| Decoders and arithmetic | 74HC138, 74HC139, 74HC151, 74HC157, 74HC283, 4511 |
| Logic gates | 19 chips: NAND, NOR, AND, OR, XOR and inverters in 74HC and 4000 series; the 74HC14 and 4093 have Schmitt inputs |
| Analogue | LM358 op-amp, LM393 comparator |
| Displays | 7-segment display, ten-LED bar graph |
| Sound and sensors | buzzer, piezo speaker, light sensor, thermistor, water sensor, HC-SR04 distance sensor, TMP36, PIR motion sensor, joystick, tilt switch |
| Motors and power | DC motor, servo, relay, L293D motor driver, 7805 regulator |
| Displays, text | 16×2 character LCD (HD44780) |
| Microcontrollers | Arduino Nano, Micro 8 and Micro 28, programmed in Lua |

The chips' pin layouts were checked against the manufacturers' datasheets.
The relay's pin layout is the project's own, not a particular real part's.

## Examples that come with it

The **Examples** menu loads any of these.

| | |
| --- | --- |
| ![Counting display](docs/screenshots/counter.png) **Counting display.** A 555 ticks, a 4026 counts, a 7-segment display shows the count. | ![Light chaser](docs/screenshots/chaser.png) **Light chaser.** A 555 and a 4017 run a light along a bar graph. |
| ![Binary counter](docs/screenshots/binary.png) **Binary counter.** A 74HC161 counts in binary on four LEDs. | ![Light-controlled tone](docs/screenshots/tone.png) **Light-controlled tone.** A 555 tone whose pitch follows a light sensor. |
| ![Water alarm](docs/screenshots/alarm.png) **Water alarm.** A microcontroller reads a water sensor and sounds a buzzer. | ![Op-amp dimmer](docs/screenshots/dimmer.png) **Op-amp dimmer.** An op-amp follows a knob and dims an LED. |
| ![Two-transistor blinker](docs/screenshots/blinker.png) **Two-transistor blinker.** Two transistors take turns lighting an LED each. | ![Relay and motor](docs/screenshots/relay.png) **Relay and motor.** A push button works a relay, which runs a motor and puts an LED out. |

| ![Servo and knob](docs/screenshots/servo.png) **Servo and knob.** A Nano reads a potentiometer and turns a servo to match. | ![Parking sensor](docs/screenshots/parking.png) **Parking sensor.** A Nano measures distance with an HC-SR04, shows it on an LCD and sounds a buzzer under 20 cm. |

**Switch and LED** is the eleventh: the simplest circuit, with a capacitor that fades the LED out.

## Controls

| Key or mouse | What it does |
| --- | --- |
| **1**, **2**, **3** | the Select, Wire and Erase tools |
| **Ctrl+F** or **Tab** | search the parts; **Enter** takes the first match |
| Click a hole, then another | place the part in your hand |
| Click a part (with Select) | select it; the inspector shows its properties and readings |
| Drag a part, or one of its ends | move it, or move that leg |
| Drag the bench, scroll | turn the view, zoom |
| **[** and **]** | change the selected part's value, knob position, a wire's colour, or a sensor's light, heat or wetness |
| **Space** | toggle a switch; hold a push button |
| **E** | open the selected microcontroller's program |
| **Ctrl+Enter**, **Esc** (in the editor) | upload and run; close, uploading any changes |
| **Ctrl+Z**, **Ctrl+Y**, **Ctrl+F** (in the editor) | undo, redo, find |
| **O** | open the scope; click a hole for probe 1, Shift+click for probe 2 |
| **,** and **.**, **/** (scope open) | shorter or longer time base; back to automatic |
| **Enter** | type the selected part's value (`4k7`, `100n`) |
| **F** | turn the selected part end for end |
| **R** | step the selected transistor through its six leg orders; flip any other part |
| **Ctrl+Z**, **Ctrl+Y** | undo, redo |
| **Ctrl+D** | take a copy of the selected part in hand |
| **P**, **N** | pause or run; step one millisecond while paused |
| **-** and **=** | slower, faster: full speed, a tenth, a hundredth |
| **V** | voltage view on or off |
| **L** | pin labels on or off |
| **Ctrl+B**, **Ctrl+I**, **Ctrl+J** | hide or show the parts panel, the inspector, the scope |
| **Home** | reset the view |
| **Del** | remove the selected part |
| **Alt** | show every part's reading |
| **C**, **M** | current dots on or off; sound on or off |
| **F5** or **Ctrl+S**, **F9** | save, load |
| **Esc** | back out one step: the menu, the search, the part in hand, the selection |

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
  switches too fast to follow. The matrix is solved sparsely: the elimination
  order and fill-in are worked out once and reused while the circuit keeps the
  same shape, which made the busiest example about four times faster.
- **Drawing.** Everything that does not change between frames (the bench, the
  board, the wires, resistors, chips) is merged into a few meshes and drawn
  with a dozen calls instead of about two thousand; the current dots are drawn
  in a single batch.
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
app/          the raylib application: 3D scene, toolbar, HUD, inventory, code editor
tools/        the script that converts SPICE model collections into libraries
tests/        53 tests of the core, run natively and as WebAssembly
third_party/  the Lua interpreter
```

[ARCHITECTURE.md](ARCHITECTURE.md) describes each piece and how they depend
on each other. [ROADMAP.md](ROADMAP.md) lists what is done and what is next.

## What is not done

- The browser build draws correctly, but its sound, saving and code editor
  have not been checked in a real browser.
- Microcontroller programs are Lua. Real Arduino C++ sketches and AVR firmware
  do not run. There is no I2C, and no servo or character LCD to drive.
- The new layout (menus, parts panel, inspector), undo, typed values and the
  voltage view were checked by scripted runs and screenshots, not yet by hand
  with a mouse.
- The Arduino parts are simplified: the joystick's Y axis is fixed at the
  middle, the LCD ignores its contrast pin and custom characters, the Nano's
  RST and AREF pins do nothing, the PIR sensor has no hold time. Parts that
  need timing finer than the 0.1 ms step (DHT11, NeoPixels, infrared remotes)
  are not there.
- Imported parts carry no current rating, so only the built-in LEDs and
  diodes can burn out. Models published as subcircuits (most op-amps and ICs)
  are still not imported.
- Undo restores the board, not the moment: capacitors start discharged and
  programs from the top. Only one part can be selected at a time.
- The battery is fixed at 9 V; there is no adjustable supply.
- The scope measures voltage only. There is no resistance range and no
  function generator.
- Imported transistors' leg order is still a guess from the part's name; **R**
  lets you correct it by hand.
- Parts cannot yet be wired freely off the breadboard, and there is no
  schematic view.

## Third-party material

- The Qucs-format libraries in `app/assets/library/` named without a prefix,
  and `QucsVDMOS_*.lib`, are from [Qucs-S](https://github.com/ra3xdh/qucs_s)
  and are GPL-2.0-or-later.
- `MicroCap_*.lib` and `UGR_*.lib` there are extracted from the Micro-Cap 12
  model library and the University of Granada collection, both offered on the
  [ngspice site](https://ngspice.sourceforge.io/modelparams.html). They are
  component makers' models and **their licence is not clear**: files that
  forbid redistribution were left out, the rest carry no explicit grant.
  [app/assets/library/README.md](app/assets/library/README.md) has the
  details and how to build without them.
  [tools/import_models.py](tools/import_models.py) is the script that made them.
- `app/assets/*.ttf` are DejaVu fonts, under their own free licence.
- `third_party/lua/` is Lua 5.4.7 from [lua.org](https://www.lua.org),
  unchanged apart from leaving out its two command-line programs; MIT licence.
- [raylib](https://www.raylib.com) 5.5 is fetched at build time; zlib licence.

The project's own code has no licence chosen yet.
