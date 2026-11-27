# breadsim roadmap

A circuit simulator that works both on a breadboard and as free-form wiring.
Everything is C++: the solver, the connectivity model, the rendering and the UI.
The browser build is a single WebAssembly module drawing to a canvas through
WebGL; the only JavaScript is the loader Emscripten generates. The same code
builds natively as a desktop app.

## Architecture

```
 breadboard view ─┐
 free-wire view  ─┼─► Connectivity (union-find) ─► Circuit ─► Simulator ─► voltages / currents ─► visuals
 schematic view  ─┘
```

- `core/` has no dependencies and no graphics. It is the part that must be right.
- Views never talk to the solver about holes or wires. They join "sites" in
  `Connectivity`; the solver only sees nodes.
- Solver: Modified Nodal Analysis, Newton-Raphson for nonlinear parts,
  backward Euler for capacitors and inductors, dense LU.

## Milestones

### M1 — Solver core (done)
- [x] MNA system with dense LU and partial pivoting
- [x] Resistor, voltage source, current source, switch
- [x] Diode / LED with Newton-Raphson and junction voltage limiting
- [x] Capacitor and inductor, transient stepping (backward Euler)
- [x] Floating nodes handled (gmin to ground); singular circuits reported, not crashed
- [x] Connectivity (union-find) and a standard breadboard strip model
- [x] Unit tests against analytic answers
- [x] Switch modelled with its own current unknown, so a closed contact next to a loose strip stays well-conditioned

### M2 — Solver hardening
- [x] Automatic timestep halving when a step fails to converge
- [ ] Trapezoidal integration as an option
- [x] Potentiometer, BJT (Ebers-Moll)
- [ ] MOSFET (level 1), ideal op-amp
- [ ] Removing components and live parameter changes without a full rebuild
- [ ] SPICE netlist export, and a script comparing results with ngspice
- [ ] Only allocate nodes for strips that have something plugged in

### M3 — WebAssembly shell and rendering
- [x] Emscripten toolchain and a `web` CMake preset; core tests pass as WebAssembly under Node
- [x] Window, input and WebGL rendering from C++ with raylib 5.5: one codebase, builds for web and desktop
- [x] Demo circuit on a 3D breadboard driven live by the solver (hard-coded layout)
- [x] Clear message instead of a crash when the browser has no WebGL
- [x] `breadsim --screenshot out.png [open]` renders one frame off-screen, for checking visuals
- [x] Web build confirmed drawing in a real browser, and published to GitHub Pages by a workflow on every push
- [x] Fixed-step simulation loop decoupled from the frame rate
- [ ] Time-scale control (slow motion, pause, single step)
- [x] Camera orbit and zoom; ray picking (the switch is clickable)
- [ ] Camera pan, touch gestures

### M4 — Breadboard view
- [x] Editable board model in the core (`BoardModel`): place, remove, hole occupancy, leg-reach rules
- [x] Tools: select, wire, resistor, LED, capacitor, switch, erase; hole snapping with a fits / does-not-fit preview
- [x] Jumper wires as curves, colour per wire
- [x] Resistor colour bands from value; value stepping through standard series with [ and ]
- [x] LEDs glow by current and burn out above 50 mA; short-circuit warning
- [x] Battery with internal resistance, fixed to the rails
- [x] Capacitor charge survives edits to the board
- [x] Move a part by dragging it, or drag one end to re-plug just that leg; refused moves leave it in place
- [x] Potentiometer; LED colours
- [ ] Battery as a movable part
- [ ] Instanced hole rendering (not needed yet at 30 rows)
- [ ] Resistors over their power rating smoke

### M4b — Realism, catalog and current flow (done)
- [x] Transistors (Ebers-Moll, NPN and PNP) with junction capacitance
- [x] Adaptive time-stepping: a step the solver cannot follow is split in two, repeatedly
- [x] Wires are real (1 milliohm) branches, so the current in every wire is known
- [x] Three-legged parts on the board: transistors with per-part leg order, potentiometer
- [x] Parts catalog: basics, 3 diodes, 5 LED colours, 5 transistors, each with its own electrical model
- [x] SPICE `.model` importer: built-in parts go through it, and so does any `.lib` file dropped on the window or passed with `--models`
- [x] Current flow: beads move along wires, parts and battery leads in the direction of conventional current, faster for more current
- [x] Lit renderer (one light, sky ambient, highlights), real font, desk and shadow, LED glow in the LED's colour
- [x] Examples: two-transistor blinker, switch + LED
- [ ] Current flow inside the breadboard strips (only wires and parts show it now)
- [ ] MOSFETs, op-amps; Early effect and high-current roll-off for transistors; diode breakdown
- [ ] 3D meshes for parts imported from a model library

### M4c — Library, interface, looks, saving (done)
- [x] Component library: 1,708 parts read from the Qucs-S libraries (diodes, Schottky, Zener, germanium, LEDs, NPN and PNP transistors); catalog of 1,591 after merging duplicates
- [x] Importer for the Qucs library format; implausible entries are rejected, and every imported transistor is solved in a test circuit
- [x] Zener / reverse breakdown, from the library's two-diode Zener model or a diode's BV
- [x] Burn-out limits taken from each part's rated current where the library states one
- [x] Interface: top bar, searchable catalog with category chips, schematic icons and scrolling, inspector panel with live readings and controls, status bar, notices
- [x] Row numbers and column letters on the board
- [x] Part shapes: D-shaped transistor bodies, see-through LED lenses with a pool of light, upright and axial capacitors, dog-bone resistors, tactile switch, trimmer; gloss per material
- [x] Save and load: text board format in the core, a save slot (file on desktop, browser storage on the web), restore on start, drop a `.bsim` file to open it
- [ ] Named saves and a file dialog; export/download on the web
- [x] Leg order: still a naming rule for imported parts (BC types C-B-E, others E-B-C), but R on a selected transistor now steps through the six orders, and the choice is saved
- [ ] The library's op-amps and regulators (need subcircuit support)

### M4d — Field-effect transistors (done)
- [x] MOSFET (square-law, level 1) and JFET (Shichman-Hodges) device models, n- and p-channel, with gate capacitance, body diode and gate junctions
- [x] 496 MOSFETs and 146 JFETs imported from the Qucs-S libraries; catalog is now 2,233 parts
- [x] Power MOSFET subcircuits are reduced to their core device (threshold, gain, series resistance); package parasitics and nonlinear capacitances are dropped
- [x] Every imported FET is solved in a test circuit; a 2N7000 switching an LED is tested on the board
- [x] TO-220 shape for MOSFETs, FET symbols in the catalog, drain / Vgs / Vds readings, a live voltage and current trace for the selected part
- [ ] SPICE subcircuits (.SUBCKT) with controlled sources: needed for op-amps, regulators, the 555 and manufacturer macro-models

### M4e — Game HUD (done)
- [x] The bench fills the screen: no sidebars or top bar
- [x] Hotbar of ten slots along the bottom (keys 1-9 and 0): hand, wire, eraser and seven parts, each with a 3D picture of the part
- [x] Inventory on Tab: a grid of part tiles with 3D pictures, category tabs, type-to-search, hover descriptions; picking a part puts it in the hotbar and in hand
- [x] Readings float over the parts: a pinned tag with a live trace for the selected part, name tags on hover, all parts while Alt is held
- [x] Pause menu on Esc (it pauses the simulation): save, load, examples, clear; F5 and F9 for quick save and load
- [x] Battery gauge with a load meter; notices as banners
- [x] Workbench and cutting mat under the board
- [ ] Drag a part from the inventory straight onto the board; rearrange hotbar slots by dragging
- [x] Sound (see M7c). Still to do: a small first-run walkthrough

### M7a — Displays and chips (done)
- [x] Parts with any number of pins: legs in a row, and chip packages straddling the centre gap
- [x] Chips go down with one click; every hole they would take is shown first; they drag as one piece
- [x] Displays: 7-segment (common cathode), ten-LED bar graph, RGB LED
- [x] Behavioural chips: 555 timer, 4017 and 4026 counters, 74HC00/02/04/08/32/86 gates
- [x] Chips read their inputs once per accepted step and drive outputs through a small resistance, so they never trouble the solver; outputs lag inputs by one 0.1 ms step
- [x] Pin-by-pin voltage readout and a state line ("count 7") on a selected chip; part number printed on the package
- [x] Example: a 555 clocking a 4026 that drives a 7-segment display
- [ ] Common-anode displays; multi-digit displays; a character LCD
- [x] Holes under a display's body are taken; nothing can be placed there, and a display cannot be put down over a part
- [ ] The 555 is modelled as the rail-to-rail CMOS kind; a bipolar NE555's output drop is not modelled

### M7b — More chips (done)
- [x] Chip code organised by family under `devices/chips/`, made through one factory
- [x] Gate chips described by one line of data each ("nand 1,2>3 4,5>6 ..."): 74HC00/02/04/08/10/11/14/20/27/30/32/86 and CD4001/4011/4069/4070/4071/4081/4093
- [x] Counters: 4040, 74HC160/161/163. Flip-flops: 74HC74, 4013. Shift registers: 74HC595 (with tri-state outputs), 74HC164
- [x] Decoders and selectors: 74HC138, 74HC139, 74HC151, 74HC157. Adder: 74HC283. Display driver: 4511
- [x] LM358 op-amp, solved together with the circuit so feedback works; LM393 comparator with open-collector outputs
- [x] 40 chips and displays in all; every one is placed on a board and stepped in a test
- [x] Pin layouts and pin behaviour of all 38 chips and both displays checked against manufacturer datasheets (TI, onsemi, Kingbright): all matched; two pin labels corrected
- [x] Checked against the TI CD4026B datasheet and two RGB LED datasheets: carry out is high for counts 0-4, 6 and 9 are drawn with tails, the RGB LED is R - common - G - B (Kingbright's swaps G and B). No changes were needed
- [x] Schmitt-trigger chips (74HC14, 4093) have hysteresis: high above 60 % of the supply, low below 40 %
- [ ] Voltage regulators (7805, LM317), JK flip-flops, up/down counters, 4060, analogue switches (4066)
- [x] Examples: light chaser (555, 4017, bar graph), binary counter (555, 74HC161, four LEDs), op-amp dimmer (potentiometer, LM358, LED)
- [x] Examples live in one list in the core; the Esc menu has an Examples page with a line on what each shows
- [ ] More examples: shift-register display (74HC595), 4511 with a counter, a comparator, an op-amp oscillator

### M7c — Sound and sensors (done)
- [x] Buzzer (beeps on DC) and piezo speaker (plays the waveform across it), heard through the computer's speakers
- [x] The bench records one sound sample per 0.1 ms step; the app plays them at 10 kHz through a ring buffer, with the steady part of the signal removed
- [x] Push button: closed only while held with the mouse or Space
- [x] Light sensor and thermistor: resistors whose value follows a level set with [ and ]
- [x] Rings rise off a part that is sounding; M mutes; `--mute` starts silent
- [x] Example: a 555 tone whose pitch follows the light sensor, gated by the push button
- [x] High tones are in tune: the 555's comparators look ahead along the slope of their inputs, which cancels the one-step lag (1176 Hz now measures 1176 Hz; it was 909 Hz)
- [ ] Sound in the browser build is untested, and browsers only start audio after a click
- [x] DC motor and relay, with a relay-and-motor example. Still to do: a microphone, and a room-wide light level in place of setting each sensor by hand

### M7d — Water sensor and microcontrollers (done)
- [x] Water sensor: two bare tracks, 10 M dry to 10 k under water, wetness set with [ and ]
- [x] Lua 5.4 built into the core (`third_party/lua`), for native and WebAssembly alike
- [x] Microcontroller chip: runs a Lua program with Arduino's functions (`setup`/`loop`, `pinMode`, `digitalWrite`, `digitalRead`, `analogRead`, `analogWrite`, `tone`, `delay`, `millis`, `print`), about 1,000 Lua instructions per 0.1 ms step
- [x] Programs cannot hang the bench (they are paused every step), cannot use more than 8 MB, and have no file or system access; mistakes are shown with their line
- [x] Two parts: Micro 8 (5 pins, laid out like an ATtiny85) and Micro 28 (20 pins, like an ATmega328). They run on 3 V and up, unlike the real 5 V chips
- [x] The program is part of the part: saved with the board, restarted when uploaded or when power returns
- [x] Program editor on E: syntax colours, auto-indent, the chip's status and error line, its pins, what it printed
- [x] Example: a water alarm (probe, LED, buzzer)
- [x] Fixed on the way: saved boards lost parts whose name has a space (Push button)
- [x] Editor: selection with Shift and the mouse, cut/copy/paste, undo and redo, find (Ctrl+F)
- [ ] The editor and the clipboard are untested in the browser
- [ ] Real C/C++ Arduino sketches and AVR firmware are not supported: programs are Lua
- [x] attachInterrupt, shiftOut/shiftIn (drives a real 74HC595), pulseIn, and one-wire serial between chips (serialWrite/serialRead, 2500 bits a second). Still to do: I2C, EEPROM, a servo and a character LCD to drive

### M7e — Fixes (done)
- [x] Chips keep what they remember when the board is edited: counters keep their count and microcontrollers keep running. A microcontroller restarts only when its own program is uploaded
- [ ] Sound, saving and the code editor are still unchecked in a real browser
- [ ] The tests are still one file with hand-written macros

### M7f — What other simulators have (done)

Taken from a look at Tinkercad Circuits, Wokwi, Fritzing, Falstad, EveryCircuit,
CRUMB, Multisim Live and Proteus: what nearly all of them have and breadsim did not.

- [x] A toolbar: run/pause, single step, speed, clock, undo, redo, view switches, menu
- [x] Undo and redo of every board change
- [x] Slow motion (1/10, 1/100) and single stepping
- [x] Voltage view: strips, rails and wires coloured by voltage; hole voltage on hover
- [x] Typed values with unit suffixes (`4k7`, `100n`)
- [x] Duplicate (Ctrl+D) and flip (F)
- [x] Wire colours, red and black by default on the rails
- [x] The joined holes light up while placing
- [x] Pin number, name and voltage on hover; a badge on burnt parts
- [x] A desktop layout instead of a game HUD: menu bar, docked parts tree, inspector, status bar, docked scope
- [x] Part bodies cannot overlap
- [x] Arduino parts: Nano, servo, HC-SR04, 16x2 LCD, TMP36, PIR, joystick, slide and tilt switches, L293D, 7805
- [x] 10,000 parts: the Micro-Cap and UGR model collections and Qucs-S's power MOSFETs (tools/import_models.py)
- [ ] Multi-select, with copy and paste of a group
- [ ] Ratings (and so burn-out) for imported parts; a second joystick axis; I2C parts
- [ ] Adjustable supply, function generator, multimeter with a resistance range
- [ ] Serial monitor and logic analyser
- [ ] Scope cursors while paused

### Code structure
- [x] Core split into `solver/`, `devices/`, `catalog/` and `board/`, one concern per file (see ARCHITECTURE.md)
- [x] `BoardModel` (what is plugged in) separated from `BoardCircuit` (the solver circuit built from it)
- [x] Qucs importer broken into one reader per device type
- [x] `app/main.cpp` (one 1,570-line struct) broken into `App`, `Editor`, `Hud`, `Inventory`, `PauseMenu`, `PartPictures`, `FlowBeads`, `BenchFiles`, scene, picking and the scripted play-through
- [ ] A test framework (doctest) in place of the hand-written test macros; tests split per module

### M5 — Free-wire and schematic views
- [ ] Parts placed freely in space, wires pin to pin
- [ ] 2D schematic view of the same circuit (orthographic camera)
- [ ] Switch between views without losing the circuit

### M6 — Instruments
- [x] Voltmeter: two probes on holes, each with its voltage now, its range and average, and the voltage between them. Current is read on each part's tag; there is no resistance range
- [x] Oscilloscope (O): two channels, triggered on a rising edge, automatic or manual time base, frequency and duty cycle
- [ ] Function generator

### M7 — ICs
- [x] DIP packages straddling the centre gap
- [x] 555 timer, 74xx logic, op-amp packages as behavioural models

### M8 — Product
- [x] Save and load (text format)
- [ ] Share by URL
- [ ] Undo and redo
- [x] Example circuits
- [ ] Desktop packaging

### Later
- Microcontrollers (AVR emulation), breadboard parasitics as a realism toggle,
  sparse solver if circuits grow past a few hundred nodes.

## Building

Native:

```bash
cmake --preset native && cmake --build --preset native && ctest --preset native
```

WebAssembly (needs the Emscripten SDK, here installed in `~/emsdk`):

```bash
source ~/emsdk/emsdk_env.sh && cmake --preset web && cmake --build --preset web && ctest --preset web
```

The web app ends up in `build/web/index.html`; serve that folder over HTTP to open it.
The desktop app is `build/native/breadsim`.
