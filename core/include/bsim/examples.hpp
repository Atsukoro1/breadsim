#pragma once

#include "bsim/board_model.hpp"

namespace bsim {

// Ready-made circuits. Each clears the board first.

struct SwitchDemo {
  int led = -1, sw = -1, resistor = -1, feed = -1;
};
// Battery, resistor, LED and switch, with a capacitor that makes the LED fade out.
SwitchDemo buildSwitchDemo(BoardModel& m);

struct Blinker {
  int led1 = -1, led2 = -1, q1 = -1, q2 = -1;
};
// Two-transistor astable multivibrator: the LEDs take turns, a few times a second.
Blinker buildBlinker(BoardModel& m);

}  // namespace bsim
