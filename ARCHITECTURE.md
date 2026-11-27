# How the code is organised

Two parts: `core/`, which knows circuits and nothing about graphics, and
`app/`, which draws the bench and turns input into edits. `tests/` exercises
the core only.

## core/

Four modules, each depending only on the ones above it.

```
solver/    the equations and how they are solved
devices/   what each kind of component contributes to the equations
catalog/   the parts that exist, and where their models come from
board/     what is plugged in where, and the circuit that makes
```

### solver/
- `mna` — `MnaSystem`: the matrix and right-hand side of Modified Nodal Analysis, with a dense LU solve.
- `component` — `Component`, the interface every device implements (`stamp`, `accept`, `current`), plus `Solution` and `StampContext`.
- `circuit` — `Circuit`: owns the components and counts the nodes.
- `simulator` — `Simulator`: Newton-Raphson over a `Circuit`, one DC solve or time step at a time.

### devices/
One file per family: `passives` (resistor, capacitor, inductor), `switch`,
`sources`, `diode`, `bjt`, `fet`, `relay`. Integrated circuits are behavioural: `chip`
is their base class, `chips.hpp` declares them all, and `src/devices/chips/`
holds one file per family (timer, gates, counters, registers, decoders,
analogue) plus the factory that makes a chip from its model name.
`microcontroller.cpp` is the one chip with a program: it owns a Lua
interpreter (`third_party/lua`, private to the core) and runs the part's
program as a coroutine, a slice per accepted step.

To add a chip: a class in `chips.hpp`, its `update()` in the family's file, a
line in `factory.cpp`, and a catalog line in `catalog/builtin_parts.cpp` with
its pin names. A chip that is only gates needs just the catalog line. Each has a small model struct of parameters
(`DiodeModel`, `BjtModel`, `FetModel`) and a class that stamps it.
`src/devices/junction.hpp` holds what the semiconductors share: the thermal
voltage and the voltage limiting that keeps Newton stable on an exponential.

To add a device: a header in `include/bsim/devices/`, a `.cpp` in
`src/devices/`, a line in `devices.hpp` and in `CMakeLists.txt`.

### catalog/
- `entry` — `PartKind` and `CatalogEntry`: one placeable part with its electrical model, leg order, rating and colour.
- `catalog` — `Catalog`: the list, looked up by name.
- `builtin_parts.cpp` — the handful of parts every catalog starts with.
- `spice_models` — parsing SPICE `.model` text, and `Catalog::importSpice`.
- `qucs_import.cpp` — `Catalog::importQucs`: one small reader per device type for the Qucs library format.

### board/
- `connectivity` — which holes are joined by the metal inside a breadboard.
- `hole`, `geometry` — `HoleRef` (one hole) and `BoardGeometry` (where holes are, which exist).
- `part` — `Part`: one thing plugged in, with the hole of every pin, and how far its legs reach. A part's package (two legs, legs in a row, or a chip straddling the gap) comes from its catalog entry.
- `board_model` — `BoardModel`: the document. Holds the parts, enforces where they may go, and exposes readings.
- `board_circuit` — `BoardCircuit`: the solver circuit built from one arrangement of parts, and the running simulation of it. `BoardModel` rebuilds it when the wiring changes and pokes it in place when only a value does.
- `storage` — boards as text files. `examples` — ready-made circuits.

The split between `BoardModel` and `BoardCircuit` is the important one:
editing code never touches solver nodes, and the code that turns parts into
components never deals with placement rules.

## app/

`App` owns the bench and every piece of the interface; each piece has one job
and knows as little about the others as it can.

```
main.cpp        command line, window, main loop
app             App: routes input, runs the simulation, draws a frame

editor          Editor: the tool in hand, selection, placing and dragging.
                Every change to the board goes through it.
picking         screen position -> hole or part (free functions)
camera          OrbitCamera

scene           the 3D picture: board, parts, the editor's markers
shapes          Painter: how each part is drawn
gfx             Renderer: meshes, the lit shader, text
flow            FlowBeads: the dots that show current, one batch of billboards
audio           AudioOut: the bench's recorded sound, out through the speakers
part_pictures   PartPictures: small 3D pictures for the parts panel and the inspector

code_editor     CodeEditor: a microcontroller's program, its status and console
scope           Scope: two probes on holes, their traces and voltmeter readouts

hud             Hud: status bar, notices, floating tags, what a part says about itself
inventory       Inventory: the parts panel docked left, a search over a tree of categories
inspector       Inspector: docked right; the selected part's controls, readings and actions
toolbar         Toolbar: the menu bar, the three tools, the clock, the battery meter
history         History: undo and redo, as saved-board text kept per revision
style           colours and the two shapes the HUD is made of; Toast
format          numbers as text; standard part values

bench_files     BenchFiles: component libraries, the save slot, dropped files
scripted        the scripted play-through behind --screenshot
```

Who may change what:

- Only `Editor` (and `BenchFiles`, when loading) changes the `BoardModel`.
- `scene`, `Hud`, `Inventory`, `Inspector` and `Toolbar` only read and draw. They report
  what was clicked; `App` decides what that means.
- `App::frame` is the one place where the order of things is decided: input,
  then simulation, then drawing.

To add a HUD element, give it a class or a `Hud` method and call it from
`App::draw`. To add a tool, extend `Tool` and handle it in `Editor::click`.
