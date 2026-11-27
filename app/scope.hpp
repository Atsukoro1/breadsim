// The instruments: a two-channel oscilloscope with a voltmeter's readouts.
// Each channel is a probe on a hole of the board; the panel shows both
// voltages over time, their figures, and the difference between them.
#pragma once

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "gfx.hpp"

class Scope {
 public:
  Scope(const gfx::Renderer& g, bsim::BoardModel& model) : g_(g), model_(model) {}

  bool open = false;
  static Color colourOf(int channel);

  void handleKeys();  // , and . change the time base
  // A click on the bench while the scope is open: on a hole it moves a probe there (the second
  // one with Shift held; a click on a probe's own hole takes it away). False if the click was not for the scope.
  bool clickBench(const Camera3D& camera, Vector2 mouse);
  Rectangle rect() const;
  void draw() const;

  // What a channel measures over what is on screen, for the readouts and for tests.
  struct Reading {
    bool connected = false;  // the probe is set and its strip has something plugged in
    double now = 0, low = 0, high = 0, mean = 0;
    double hertz = 0;        // 0 when the signal does not repeat
    double duty = 0;         // fraction of the time above the middle
  };
  Reading reading(int channel) const;
  double secondsPerDivision() const;

 private:
  int timeBase_ = -1;  // an index into the list of time bases; -1 picks one that shows about two cycles
  const gfx::Renderer& g_;
  bsim::BoardModel& model_;
};
