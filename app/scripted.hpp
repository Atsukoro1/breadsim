// A play-through driven by code instead of a person, used by --screenshot to
// check the app end to end: it opens the inventory, types, clicks tiles and
// holes, drags parts, saves and reloads, all through the same functions real
// input goes through.
#pragma once

#include "app.hpp"

namespace scripted {

// Part ids of interest on the board the play-through leaves behind (-1 if missing).
struct Outcome {
  int led = -1, transistor = -1, zener = -1;
};

// Builds a transistor stage and a Zener regulator on top of the switch example,
// printing what worked. Returns the parts to report on once the circuit has settled.
Outcome build(App& app);

// Loads the tone example, holds its button down with the mouse for some frames
// and reports whether sound came through. Leaves the button held for the screenshot.
void playTone(App& app);

// Loads the water alarm, opens the chip's program, rewrites it through the
// editor, uploads it and reports what the chip did. Leaves the editor open.
void editCode(App& app);

// Loads the light chaser, puts the scope's probes on the 555's output and its timing
// capacitor, and reports what the scope measures. Leaves the scope open.
void useScope(App& app);

// Works through the editing tools on the blinker: undo and redo, a typed value, a copy,
// a flipped LED, wire colours, pause, single step and slow motion, clicking the
// toolbar where it has a button. Prints what each did. Leaves the voltage view on.
void useTools(App& app);

// Puts one of each kind of part on an empty board, a group at a time (1 to 5), and moves the
// camera in close: for looking at how parts are drawn. Prints any that would not go in.
void showcase(App& app, int group, int view = 0);  // view: 0 the usual, 1 from above, 2 low from the far side

// Loads the counter, takes the wire tool and puts the mouse over a free hole in the strip of the
// 555's output, so the tooltip says what that hole is joined to. Pin labels are on.
void wiring(App& app);

// The settled circuit's figures, printed after some frames have run.
void report(const App& app, const Outcome& outcome);

}  // namespace scripted
