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
- [ ] Confirm the web build in a WebGL-capable browser (the desktop build is confirmed)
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
- [ ] Leg order per transistor from datasheets (now a naming rule: BC types C-B-E, others E-B-C)
- [ ] The library's op-amps and regulators (need subcircuit support)

### M4d — Field-effect transistors (done)
- [x] MOSFET (square-law, level 1) and JFET (Shichman-Hodges) device models, n- and p-channel, with gate capacitance, body diode and gate junctions
- [x] 496 MOSFETs and 146 JFETs imported from the Qucs-S libraries; catalog is now 2,233 parts
- [x] Power MOSFET subcircuits are reduced to their core device (threshold, gain, series resistance); package parasitics and nonlinear capacitances are dropped
- [x] Every imported FET is solved in a test circuit; a 2N7000 switching an LED is tested on the board
- [x] TO-220 shape for MOSFETs, FET symbols in the catalog, drain / Vgs / Vds readings, a live voltage and current trace for the selected part
- [ ] SPICE subcircuits (.SUBCKT) with controlled sources: needed for op-amps, regulators, the 555 and manufacturer macro-models
- [ ] Interface look: two attempts so far (flat panels, then a neon console) both read as a web page; to be redone as a game-style HUD or in-world workbench

### M5 — Free-wire and schematic views
- [ ] Parts placed freely in space, wires pin to pin
- [ ] 2D schematic view of the same circuit (orthographic camera)
- [ ] Switch between views without losing the circuit

### M6 — Instruments
- [ ] Multimeter probes (voltage, current, resistance)
- [ ] Oscilloscope with two channels and a trigger
- [ ] Function generator

### M7 — ICs
- [ ] DIP packages straddling the centre gap
- [ ] 555 timer, 74xx logic, op-amp packages as behavioural models

### M8 — Product
- [x] Save and load (text format)
- [ ] Share by URL
- [ ] Undo and redo
- [ ] Example circuits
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
