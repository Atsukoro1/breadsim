#include "bsim/board/examples.hpp"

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

namespace {

void wire(BoardModel& m, const HoleRef& a, const HoleRef& b) { m.place(PartKind::Wire, a, b); }

// Both sides of the board get the supply: plus on both plus rails.
void powerBothSides(BoardModel& m) { wire(m, P(Rail::TopPlus, 29), P(Rail::BottomPlus, 29)); }

// The two holes the 555 oscillator's second timing resistor (Rb) sits in.
const HoleRef kTimingA = H('d', 3), kTimingB = H('a', 4);

// A 555 wired as a free-running oscillator on rows 2-5, at about 1.44 / ((ra + 2 rb) c) hertz.
// Its output is on the right-hand strip of row 4. Needs powerBothSides().
// With rb = 0 the second timing resistor is left out, for the caller to put something else there.
int astable555(BoardModel& m, double ra, double rb, double c) {
  const int timer = m.place("NE555", H('f', 2), H('e', 2));  // pins 1-4 in column f, pins 8-5 in column e
  wire(m, H('a', 2), P(Rail::TopPlus, 2));       // 8 VCC
  wire(m, H('j', 2), P(Rail::BottomMinus, 2));   // 1 GND
  wire(m, H('j', 5), P(Rail::BottomPlus, 5));    // 4 RESET held high
  m.place(PartKind::Resistor, P(Rail::TopPlus, 3), H('a', 3), ra);  // Ra: supply to 7 DISCH
  if (rb > 0.0) m.place(PartKind::Resistor, kTimingA, kTimingB, rb);  // Rb: 7 DISCH to 6 THRES
  wire(m, H('c', 4), H('h', 3));                                    // 6 THRES to 2 TRIG
  m.place(PartKind::Capacitor, H('j', 3), P(Rail::BottomMinus, 3), c);  // timing capacitor, TRIG to ground
  return timer;
}
const HoleRef kTimerOutput = H('g', 4);

}  // namespace

Counter buildCounter(BoardModel& m) {
  m.clear();
  Counter c;
  powerBothSides(m);
  wire(m, P(Rail::TopMinus, 28), P(Rail::BottomMinus, 28));  // and minus on the top rail too
  c.timer = astable555(m, 10e3, 47e3, 10e-6);  // about 1.4 Hz

  // 4026 on rows 8-15: pins 1-8 in column f, pins 16-9 in column e.
  c.counter = m.place("CD4026", H('f', 8), H('e', 8));
  wire(m, kTimerOutput, H('g', 8));              // 555 OUT to 1 CLK
  wire(m, H('j', 9), P(Rail::BottomMinus, 9));   // 2 clock inhibit low
  wire(m, H('j', 10), P(Rail::BottomPlus, 10));  // 3 display enable high
  wire(m, H('j', 15), P(Rail::BottomMinus, 15)); // 8 VSS
  wire(m, H('a', 9), P(Rail::TopMinus, 9));      // 15 RESET low
  wire(m, H('a', 8), P(Rail::TopPlus, 8));       // 16 VDD

  // 7-segment display on rows 20-24: pins 1-5 in column g, pins 10-6 in column c.
  c.display = m.place("7SEG_RED", H('g', 20), H('c', 20));
  m.place(PartKind::Resistor, H('i', 22), P(Rail::BottomMinus, 22), 220.0);  // common cathode to ground
  wire(m, H('a', 14), H('a', 23));  // a
  wire(m, H('b', 12), H('b', 24));  // b
  wire(m, H('d', 11), H('h', 23));  // c
  wire(m, H('d', 15), H('h', 21));  // d
  wire(m, H('d', 13), H('h', 20));  // e
  wire(m, H('h', 13), H('a', 21));  // f
  wire(m, H('i', 14), H('b', 20));  // g
  return c;
}

Chaser buildChaser(BoardModel& m) {
  m.clear();
  Chaser c;
  powerBothSides(m);
  c.timer = astable555(m, 10e3, 47e3, 2.2e-6);  // about 6 Hz

  // 4017 on rows 6-13: pins 1-8 in column f, pins 16-9 in column e.
  c.counter = m.place("CD4017", H('f', 6), H('e', 6));
  wire(m, H('a', 6), P(Rail::TopPlus, 7));        // 16 VDD
  wire(m, H('j', 13), P(Rail::BottomMinus, 13));  // 8 VSS
  wire(m, H('d', 7), H('i', 13));                 // 15 RESET low
  wire(m, H('d', 9), H('h', 13));                 // 13 clock inhibit low
  wire(m, kTimerOutput, H('b', 8));               // 555 OUT to 14 CLK

  // Bar graph on rows 16-25: anodes 1-10 in column f, cathodes in column e.
  c.bar = m.place("LED_BAR", H('f', 16), H('e', 16));
  // Each counter output to the next bar. Outputs are scattered round the chip.
  wire(m, H('h', 8), H('h', 16));   // Q0
  wire(m, H('g', 7), H('g', 17));   // Q1
  wire(m, H('i', 9), H('i', 18));   // Q2
  wire(m, H('g', 12), H('g', 19));  // Q3
  wire(m, H('c', 12), H('h', 20));  // Q4
  wire(m, H('j', 6), H('j', 21));   // Q5
  wire(m, H('h', 10), H('h', 22));  // Q6
  wire(m, H('i', 11), H('i', 23));  // Q7
  wire(m, H('c', 13), H('g', 24));  // Q8
  wire(m, H('b', 11), H('i', 25));  // Q9
  // All ten cathodes to the top minus rail, which reaches ground through one resistor:
  // only one bar is ever lit, so they can share it. (The rail has no hole at rows 18 and 24.)
  const int railRows[10] = {16, 17, 15, 19, 20, 21, 22, 23, 26, 25};
  for (int i = 0; i < 10; ++i) wire(m, H('a', 16 + i), P(Rail::TopMinus, railRows[i]));
  m.place(PartKind::Resistor, P(Rail::TopMinus, 27), H('d', 27), 330.0);
  wire(m, H('a', 27), P(Rail::BottomMinus, 27));
  return c;
}

BinaryCounter buildBinaryCounter(BoardModel& m) {
  m.clear();
  BinaryCounter c;
  powerBothSides(m);
  wire(m, P(Rail::TopMinus, 28), P(Rail::BottomMinus, 28));  // minus on the top rail, for the LEDs
  c.timer = astable555(m, 10e3, 47e3, 4.7e-6);  // about 3 Hz

  // 74HC161 on rows 8-15: pins 1-8 in column f, pins 16-9 in column e.
  c.counter = m.place("74HC161", H('f', 8), H('e', 8));
  wire(m, kTimerOutput, H('g', 9));               // 555 OUT to 2 CLK
  wire(m, H('j', 8), P(Rail::BottomPlus, 8));     // 1 CLR' high: not clearing
  wire(m, H('j', 14), P(Rail::BottomPlus, 14));   // 7 ENP high
  wire(m, H('j', 15), P(Rail::BottomMinus, 15));  // 8 GND
  wire(m, H('a', 8), P(Rail::TopPlus, 8));        // 16 VCC
  wire(m, H('a', 14), P(Rail::TopPlus, 14));      // 10 ENT high
  wire(m, H('a', 15), P(Rail::TopPlus, 15));      // 9 LOAD' high: not loading

  // Outputs QA-QD are on the left of rows 10-13. Each goes through a resistor to an LED.
  const char* const colours[4] = {"LED_RED", "LED_YELLOW", "LED_GREEN", "LED_BLUE"};
  for (int bit = 0; bit < 4; ++bit) {
    m.place(PartKind::Resistor, H('c', 10 + bit), H('c', 19 + bit), 470.0);
    c.leds[bit] = m.place(colours[bit], H('a', 19 + bit), P(Rail::TopMinus, 19 + bit));
  }
  return c;
}

Dimmer buildDimmer(BoardModel& m) {
  m.clear();
  Dimmer d;
  powerBothSides(m);

  // LM358 on rows 10-13: pins 1-4 in column f, pins 8-5 in column e. Only amplifier A is used.
  d.amp = m.place("LM358", H('f', 10), H('e', 10));
  wire(m, H('a', 10), P(Rail::TopPlus, 10));      // 8 VCC
  wire(m, H('j', 13), P(Rail::BottomMinus, 13));  // 4 GND
  wire(m, H('g', 10), H('g', 11));                // 1 OUT to 2 IN-: the output follows IN+

  // The potentiometer divides the supply; its wiper feeds IN+.
  d.pot = m.place("Potentiometer", H('h', 16), H('h', 18));
  wire(m, H('j', 16), P(Rail::BottomPlus, 16));
  wire(m, H('j', 18), P(Rail::BottomMinus, 19));
  wire(m, H('i', 17), H('i', 12));                // wiper to 3 IN+

  // The LED hangs on the output.
  m.place(PartKind::Resistor, H('h', 10), H('h', 5), 330.0);
  d.led = m.place("LED_GREEN", H('g', 5), H('g', 3));
  wire(m, H('j', 3), P(Rail::BottomMinus, 3));
  return d;
}

Theremin buildTheremin(BoardModel& m) {
  m.clear();
  Theremin t;
  powerBothSides(m);
  // The oscillator's pitch is set by a light sensor where its timing resistor would be.
  t.timer = astable555(m, 1e3, 0.0, 100e-9);
  t.sensor = m.place("LDR", kTimingA, kTimingB);
  m.setPosition(t.sensor, 0.6);

  // Output -> push button -> speaker -> ground.
  t.button = m.place("Push button", H('h', 4), H('h', 7));
  t.speaker = m.place("Speaker", H('i', 7), H('i', 10));
  wire(m, H('j', 10), P(Rail::BottomMinus, 10));
  return t;
}

const char* const kWaterAlarmProgram =
    "-- Water alarm. The probe is on pin 2, the LED on pin 0, the buzzer on pin 1.\n"
    "local LED, BUZZER, PROBE = 0, 1, 2\n"
    "\n"
    "function setup()\n"
    "  pinMode(LED, OUTPUT)\n"
    "  pinMode(BUZZER, OUTPUT)\n"
    "end\n"
    "\n"
    "function loop()\n"
    "  local wet = analogRead(PROBE)   -- 0 is dry, 1023 is soaked\n"
    "  print(\"probe reads \" .. wet)\n"
    "  if wet > 200 then\n"
    "    digitalWrite(LED, HIGH)\n"
    "    digitalWrite(BUZZER, HIGH)\n"
    "    delay(120)\n"
    "    digitalWrite(LED, LOW)\n"
    "    digitalWrite(BUZZER, LOW)\n"
    "    delay(120)\n"
    "  else\n"
    "    digitalWrite(LED, HIGH)\n"
    "    delay(60)\n"
    "    digitalWrite(LED, LOW)\n"
    "    delay(940)\n"
    "  end\n"
    "end\n";

WaterAlarm buildWaterAlarm(BoardModel& m) {
  m.clear();
  WaterAlarm w;
  wire(m, P(Rail::TopMinus, 28), P(Rail::BottomMinus, 28));  // ground along the top as well
  // Micro 8 on rows 10-13: pins 1-4 in column f, pins 8-5 in column e.
  w.micro = m.place("Micro 8", H('f', 10), H('e', 10));
  m.setCode(w.micro, kWaterAlarmProgram);
  wire(m, H('a', 10), P(Rail::TopPlus, 10));      // 8 VCC
  wire(m, H('j', 13), P(Rail::BottomMinus, 13));  // 4 GND

  // D0 (pin 5, row 13): the LED.
  m.place(PartKind::Resistor, H('c', 13), H('c', 17), 470.0);
  w.led = m.place("LED_RED", H('a', 17), P(Rail::TopMinus, 17));
  // D1 (pin 6, row 12): the buzzer, further along where there is room for it.
  wire(m, H('b', 12), H('b', 22));
  w.buzzer = m.place("Buzzer", H('a', 22), P(Rail::TopMinus, 23));
  // D2 (pin 7, row 11): the probe from the supply, with a resistor to ground so that a dry probe reads zero.
  w.sensor = m.place("Water sensor", P(Rail::TopPlus, 11), H('b', 11));
  m.setPosition(w.sensor, 0.0);  // dry to begin with
  m.place(PartKind::Resistor, H('d', 11), H('d', 7), 100e3);
  wire(m, H('a', 7), P(Rail::TopMinus, 7));
  return w;
}

RelayDemo buildRelayDemo(BoardModel& m) {
  m.clear();
  RelayDemo r;
  powerBothSides(m);
  wire(m, P(Rail::TopMinus, 28), P(Rail::BottomMinus, 28));
  // Relay on rows 10-13: pins 1-4 in column f, pins 8-5 in column e.
  r.relay = m.place("Relay", H('f', 10), H('e', 10));
  // The coil (pins 8 and 1): from the supply through the push button, and on to ground.
  wire(m, H('a', 7), P(Rail::TopPlus, 7));
  r.button = m.place("Push button", H('c', 7), H('c', 10));
  wire(m, H('j', 10), P(Rail::BottomMinus, 10));
  // The contact: common (pin 4) at the supply; normally open (pin 5) feeds the motor.
  wire(m, H('j', 13), P(Rail::BottomPlus, 13));
  r.motor = m.place("Motor", H('a', 13), H('a', 16));
  wire(m, H('b', 16), P(Rail::TopMinus, 16));
  // Normally closed (pin 6) lights an LED while the motor is off.
  m.place(PartKind::Resistor, H('c', 12), H('c', 20), 470.0);
  r.led = m.place("LED_GREEN", H('a', 20), P(Rail::TopMinus, 20));
  return r;
}

const std::vector<Example>& examples() {
  static const std::vector<Example> all = {
      {"counter", "Counting display", "A 555 ticks, a 4026 counts, a 7-segment display shows the count",
       [](BoardModel& m) { buildCounter(m); }},
      {"chaser", "Light chaser", "A 555 and a 4017 run a light along a bar graph", [](BoardModel& m) { buildChaser(m); }},
      {"binary", "Binary counter", "A 74HC161 counts in binary on four LEDs", [](BoardModel& m) { buildBinaryCounter(m); }},
      {"theremin", "Light-controlled tone", "Hold the button (or Space) for a tone; select the light sensor and press [ ] to change its pitch",
       [](BoardModel& m) { buildTheremin(m); }},
      {"alarm", "Water alarm", "A microcontroller watches a water sensor: select the sensor and press ] to wet it, E on the chip shows its code",
       [](BoardModel& m) { buildWaterAlarm(m); }},
      {"relay", "Relay and motor", "Hold the button (or Space): the relay clicks over, the motor runs and the LED goes out",
       [](BoardModel& m) { buildRelayDemo(m); }},
      {"dimmer", "Op-amp dimmer", "Turn the knob with [ and ]: an op-amp follows it and dims an LED",
       [](BoardModel& m) { buildDimmer(m); }},
      {"blinker", "Two-transistor blinker", "Two transistors take turns lighting an LED each",
       [](BoardModel& m) { buildBlinker(m); }},
      {"switch", "Switch and LED", "The simplest circuit, with a capacitor that makes the LED fade out",
       [](BoardModel& m) { buildSwitchDemo(m); }},
  };
  return all;
}

int exampleIndex(std::string_view id) {
  const std::vector<Example>& all = examples();
  for (size_t i = 0; i < all.size(); ++i)
    if (id == all[i].id) return int(i);
  return -1;
}

}  // namespace bsim
