#include "bsim/examples.hpp"

namespace bsim {

namespace {
using Rail = Breadboard::Rail;
const auto H = HoleRef::strip;
const auto P = HoleRef::power;
}  // namespace

SwitchDemo buildSwitchDemo(BoardModel& m) {
  m.clear();
  SwitchDemo d;
  d.feed = m.place(PartKind::Wire, P(Rail::TopPlus, 5), H('a', 5));
  d.resistor = m.place(PartKind::Resistor, H('e', 5), H('e', 10), 470.0);
  m.place(PartKind::Capacitor, H('b', 5), H('b', 11), 1000e-6);  // across resistor + LED: slow fade-out
  d.led = m.place("LED_RED", H('d', 10), H('d', 11));
  d.sw = m.place(PartKind::Switch, H('e', 11), H('f', 11));
  m.setClosed(d.sw, true);
  m.place(PartKind::Wire, H('j', 11), P(Rail::BottomMinus, 11));
  return d;
}

Blinker buildBlinker(BoardModel& m) {
  m.clear();
  Blinker b;
  // Bring the battery's minus over to the top rail, next to its plus.
  m.place(PartKind::Wire, P(Rail::TopMinus, 29), P(Rail::BottomMinus, 29));

  // Two NPN transistors, legs E-B-C on rows 8-10 and 16-18, emitters to minus.
  b.q1 = m.place("2N3904", H('d', 8), H('d', 10));
  b.q2 = m.place("2N3904", H('d', 16), H('d', 18));
  m.place(PartKind::Wire, H('b', 8), P(Rail::TopMinus, 8));
  m.place(PartKind::Wire, H('b', 16), P(Rail::TopMinus, 16));

  // Each collector is fed through a resistor and an LED.
  m.place(PartKind::Resistor, P(Rail::TopPlus, 11), H('a', 11), 470.0);
  b.led1 = m.place("LED_RED", H('c', 11), H('c', 10));
  m.place(PartKind::Resistor, P(Rail::TopPlus, 19), H('a', 19), 470.0);
  b.led2 = m.place("LED_GREEN", H('c', 19), H('c', 18));

  // Base resistors; slightly unequal so the circuit does not start balanced.
  m.place(PartKind::Resistor, P(Rail::TopPlus, 9), H('a', 9), 47e3);
  m.place(PartKind::Resistor, P(Rail::TopPlus, 17), H('a', 17), 56e3);

  // Cross-coupling: each collector drives the other base through a capacitor.
  m.place(PartKind::Capacitor, H('e', 10), H('e', 17), 10e-6);
  m.place(PartKind::Wire, H('e', 9), H('f', 9));
  m.place(PartKind::Wire, H('e', 18), H('f', 18));
  m.place(PartKind::Capacitor, H('g', 18), H('g', 9), 10e-6);
  return b;
}

}  // namespace bsim
