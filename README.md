# breadsim

A circuit simulator on a 3D breadboard. Everything is C++: the solver, the
board model, the rendering and the interface. It builds as a desktop app and,
through Emscripten, as a single WebAssembly module for the browser.

![breadsim](breadsim-preview.png)

## What it does

- Solves circuits live: Modified Nodal Analysis, Newton-Raphson for nonlinear
  parts, adaptive time-stepping.
- Parts: resistors, capacitors, potentiometers, switches, diodes, Zener and
  Schottky diodes, LEDs, bipolar transistors, MOSFETs and JFETs.
- A catalog of about 2,200 real parts, read at start-up from the Qucs-S
  component libraries in `app/assets/library/`.
- Place, move and remove parts on a breadboard with hole-occupancy rules;
  current is shown as beads moving along wires and parts.
- Save and load boards as plain text (`.bsim`); import more models by dropping
  a SPICE or Qucs `.lib` file on the window.

See [ROADMAP.md](ROADMAP.md) for what is done and what is next.

## Building

Needs CMake and a C++20 compiler. raylib 5.5 is downloaded at configure time.

Desktop:

```bash
cmake --preset native && cmake --build --preset native && ctest --preset native
./build/native/breadsim
```

WebAssembly (needs the Emscripten SDK; adjust the path to yours):

```bash
source ~/emsdk/emsdk_env.sh && cmake --preset web && cmake --build --preset web && ctest --preset web
```

The web app ends up in `build/web/`; serve that folder over HTTP.

## Layout

- `core/` — solver, device models, catalog, board model, save format. No graphics, no dependencies.
- `app/` — the raylib application: renderer, part shapes, interface.
- `tests/` — tests for the core, run natively and as WebAssembly.

## Third-party data

- `app/assets/library/*.lib` are from Qucs-S and are GPL-2.0-or-later; see
  `app/assets/library/README.md`.
- `app/assets/*.ttf` are DejaVu fonts, under their own free licence.

The project's own code has no licence chosen yet.
