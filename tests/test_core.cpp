#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "bsim/board/board_model.hpp"
#include "bsim/board/examples.hpp"
#include "bsim/board/storage.hpp"
#include "bsim/board/value_text.hpp"
#include <fstream>
#include <sstream>
#include <string>
#include "bsim/board/connectivity.hpp"
#include "bsim/devices.hpp"
#include "bsim/solver/simulator.hpp"

using namespace bsim;

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      ++failures;                                                      \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);    \
    }                                                                  \
  } while (0)

#define CHECK_NEAR(actual, expected, tol)                                         \
  do {                                                                            \
    const double a_ = (actual), e_ = (expected);                                  \
    if (!(std::fabs(a_ - e_) <= (tol))) {                                         \
      ++failures;                                                                 \
      std::printf("  FAIL %s:%d  %s = %.9g, expected %.9g\n", __FILE__, __LINE__, \
                  #actual, a_, e_);                                               \
    }                                                                             \
  } while (0)

static void voltageDivider() {
  Circuit c;
  const NodeId top = c.addNode(), mid = c.addNode();
  auto& src = c.add<VoltageSource>(top, kGround, 10.0);
  c.add<Resistor>(top, mid, 1000.0);
  c.add<Resistor>(mid, kGround, 1000.0);
  Simulator sim(c);
  CHECK(sim.solveDC());
  // Tolerances leave room for the gmin leak from every node to ground.
  CHECK_NEAR(sim.voltage(mid), 5.0, 1e-7);
  CHECK_NEAR(sim.current(src), -5e-3, 1e-9);
}

static void currentSource() {
  Circuit c;
  const NodeId n = c.addNode();
  c.add<CurrentSource>(kGround, n, 2e-3);
  c.add<Resistor>(n, kGround, 1500.0);
  Simulator sim(c);
  CHECK(sim.solveDC());
  CHECK_NEAR(sim.voltage(n), 3.0, 1e-8);
}

static void diodeForward() {
  Circuit c;
  const NodeId top = c.addNode(), anode = c.addNode();
  c.add<VoltageSource>(top, kGround, 5.0);
  auto& r = c.add<Resistor>(top, anode, 1000.0);
  auto& d = c.add<Diode>(anode, kGround, DiodeModel::silicon());
  Simulator sim(c);
  const SolveResult res = sim.solveDC();
  CHECK(res);
  const double vd = sim.voltage(anode);
  CHECK(vd > 0.6 && vd < 0.75);
  // The answer must satisfy the diode equation, not just look plausible.
  const double shockley = 1e-14 * (std::exp(vd / 0.025852) - 1.0);
  CHECK_NEAR(sim.current(r), shockley, 1e-8);
  CHECK_NEAR(sim.current(d), sim.current(r), 1e-8);
  std::printf("  diode: Vd = %.4f V, I = %.3f mA, %d iterations\n", vd,
              sim.current(d) * 1e3, res.iterations);
}

static void diodeReverse() {
  Circuit c;
  const NodeId top = c.addNode(), cathode = c.addNode();
  c.add<VoltageSource>(top, kGround, 5.0);
  c.add<Resistor>(top, cathode, 1000.0);
  auto& d = c.add<Diode>(kGround, cathode, DiodeModel::silicon());
  Simulator sim(c);
  CHECK(sim.solveDC());
  CHECK_NEAR(sim.voltage(cathode), 5.0, 1e-6);
  CHECK(std::fabs(sim.current(d)) < 1e-9);
}

static void rcCharging() {
  Circuit c;
  const NodeId top = c.addNode(), out = c.addNode();
  c.add<VoltageSource>(top, kGround, 5.0);
  c.add<Resistor>(top, out, 1000.0);
  c.add<Capacitor>(out, kGround, 1e-6);
  Simulator sim(c);
  for (int i = 0; i < 1000; ++i) CHECK(sim.step(1e-6));  // one time constant
  CHECK_NEAR(sim.time(), 1e-3, 1e-12);
  CHECK_NEAR(sim.voltage(out), 5.0 * (1.0 - std::exp(-1.0)), 5e-3);
}

static void rcSettlesFromOperatingPoint() {
  Circuit c;
  const NodeId top = c.addNode(), out = c.addNode();
  c.add<VoltageSource>(top, kGround, 5.0);
  c.add<Resistor>(top, out, 1000.0);
  auto& cap = c.add<Capacitor>(out, kGround, 1e-6);
  Simulator sim(c);
  CHECK(sim.solveDC());
  CHECK_NEAR(sim.voltage(out), 5.0, 1e-6);
  CHECK(sim.step(1e-6));
  CHECK_NEAR(sim.voltage(out), 5.0, 1e-6);
  CHECK_NEAR(sim.current(cap), 0.0, 1e-9);
}

static void rlRise() {
  Circuit c;
  const NodeId top = c.addNode(), mid = c.addNode();
  c.add<VoltageSource>(top, kGround, 5.0);
  c.add<Resistor>(top, mid, 100.0);
  auto& coil = c.add<Inductor>(mid, kGround, 10e-3);
  Simulator sim(c);
  for (int i = 0; i < 1000; ++i) CHECK(sim.step(1e-7));  // one time constant
  CHECK_NEAR(sim.current(coil), 0.05 * (1.0 - std::exp(-1.0)), 1e-4);
}

static void floatingNodeIsHarmless() {
  Circuit c;
  const NodeId top = c.addNode(), loose = c.addNode(), island = c.addNode();
  c.add<VoltageSource>(top, kGround, 9.0);
  c.add<Resistor>(top, kGround, 100.0);
  c.add<Resistor>(loose, island, 100.0);  // touches nothing else
  Simulator sim(c);
  CHECK(sim.solveDC());
  CHECK_NEAR(sim.voltage(top), 9.0, 1e-9);
  CHECK_NEAR(sim.voltage(loose), 0.0, 1e-9);
}

static void conflictingSourcesAreReported() {
  Circuit c;
  const NodeId n = c.addNode();
  c.add<VoltageSource>(n, kGround, 5.0);
  c.add<VoltageSource>(n, kGround, 9.0);
  Simulator sim(c);
  CHECK(sim.solveDC().status == Status::Singular);
}

static void ledOnBreadboard() {
  using Rail = Breadboard::Rail;
  Connectivity conn;
  Breadboard board(conn);
  CHECK(board.hole('k', 1) == -1);
  CHECK(board.hole('a', 64) == -1);

  // A jumper wire from the right half of row 11 to the minus rail.
  conn.join(board.hole('g', 11), board.rail(Rail::TopMinus));
  conn.setGround(board.rail(Rail::TopMinus));
  conn.resolve();
  auto at = [&](char col, int row) { return conn.node(board.hole(col, row)); };

  CHECK(at('a', 10) == at('e', 10));  // same strip
  CHECK(at('e', 10) != at('f', 10));  // centre gap
  CHECK(at('a', 10) != at('a', 11));  // neighbouring rows
  CHECK(at('j', 11) == kGround);      // through the jumper

  Circuit c;
  c.setNodeCount(conn.nodeCount());
  const NodeId plus = conn.node(board.rail(Rail::TopPlus));
  c.add<VoltageSource>(plus, kGround, 9.0);             // battery on the rails
  c.add<Resistor>(plus, at('a', 10), 470.0);            // rail to row 10
  auto& led = c.add<Diode>(at('c', 10), at('c', 11), DiodeModel::redLed());
  auto& sw = c.add<Switch>(at('e', 11), at('f', 11), true);  // across the gap

  Simulator sim(c);
  CHECK(sim.solveDC());
  const double vf = sim.voltage(at('c', 10)) - sim.voltage(at('c', 11));
  const double i = sim.current(led);
  CHECK(vf > 1.7 && vf < 2.1);
  CHECK_NEAR(i, (9.0 - vf) / 470.0, 1e-5);
  std::printf("  LED on: Vf = %.3f V, I = %.2f mA (%d nodes)\n", vf, i * 1e3, c.nodeCount());

  sw.closed = false;
  CHECK(sim.solveDC());
  CHECK(std::fabs(sim.current(led)) < 1e-6);
}

// The demo circuit: a capacitor across resistor + LED keeps the LED lit for a
// while after the switch opens.
static void ledFadesThroughCapacitor() {
  Circuit c;
  const NodeId plus = c.addNode(), mid = c.addNode(), k = c.addNode();
  c.add<VoltageSource>(plus, kGround, 9.0);
  c.add<Resistor>(plus, mid, 470.0);
  c.add<Capacitor>(plus, k, 1000e-6);
  auto& led = c.add<Diode>(mid, k, DiodeModel::redLed());
  auto& sw = c.add<Switch>(k, kGround, true);
  Simulator sim(c);
  CHECK_NEAR(sim.current(led), 0.0, 0.0);  // reading before any solve is safe
  CHECK(sim.solveDC());
  const double i0 = sim.current(led);
  sw.closed = false;
  for (int i = 0; i < 3500; ++i) CHECK(sim.step(100e-6));
  // Roughly exponential with tau = RC = 0.47 s (the LED's voltage drifts a little).
  CHECK_NEAR(sim.current(led), i0 * std::exp(-0.35 / 0.47), 0.2e-3);
}

static void boardModelEditing() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;

  CHECK(m.place(PartKind::Wire, P(Rail::TopPlus, 5), H('a', 5)) > 0);
  const int res = m.place(PartKind::Resistor, H('e', 5), H('e', 10));
  const int led = m.place(PartKind::Led, H('d', 10), H('d', 11));
  const int sw = m.place(PartKind::Switch, H('e', 11), H('f', 11));
  const int ret = m.place(PartKind::Wire, H('j', 11), P(Rail::BottomMinus, 11));
  CHECK(res > 0 && led > 0 && sw > 0 && ret > 0);

  // Placement rules.
  CHECK(m.place(PartKind::Led, H('d', 10), H('c', 11)) == -1);                 // hole taken
  CHECK(m.place(PartKind::Resistor, H('a', 1), H('a', 2)) == -1);              // legs too short
  CHECK(m.place(PartKind::Wire, P(Rail::TopPlus, 6), H('a', 6)) == -1);        // gap in the rail
  CHECK(m.place(PartKind::Wire, P(Rail::TopPlus, 1), H('a', 1)) == -1);        // battery lead is there
  CHECK(m.place(PartKind::Wire, H('k', 3), H('a', 3)) == -1);                  // no such column

  // Switch open: nothing flows. Reads before the first advance are safe.
  CHECK_NEAR(m.current(led), 0.0, 0.0);
  m.advance(100e-6, 200);
  CHECK(std::fabs(m.current(led)) < 1e-6);

  m.setClosed(sw, true);
  m.advance(100e-6, 200);
  const double i = m.current(led);
  CHECK_NEAR(i, (9.0 - m.voltage(led)) / (470.0 + BoardModel::kBatteryOhms), 1e-4);
  CHECK_NEAR(m.batteryCurrent(), i, 1e-6);
  CHECK_NEAR(m.current(res), i, 1e-6);

  // Changing a value takes effect without re-placing the part.
  m.setValue(res, 1000.0);
  m.advance(100e-6, 200);
  CHECK(m.current(led) < 0.6 * i);

  // Moving a part: same rules as placing, except its own holes are free to reuse.
  m.advance(100e-6, 200);
  const double before = m.current(led);
  CHECK(m.move(res, H('c', 5), H('e', 10)));                  // one leg, still the same strips
  CHECK(m.find(res)->a == H('c', 5));
  m.advance(100e-6, 200);
  CHECK_NEAR(m.current(led), before, 1e-9);
  CHECK(!m.move(res, H('c', 5), H('d', 10)));                 // the LED's hole
  CHECK(!m.move(res, H('c', 5), H('c', 6)));                  // legs too short
  CHECK(!m.move(999, H('a', 1), H('a', 5)));                  // no such part
  CHECK(m.find(res)->b == H('e', 10));                        // refused moves change nothing
  CHECK(m.move(res, H('e', 4), H('e', 9)));                   // whole part one row over: loop broken
  m.advance(100e-6, 200);
  CHECK(std::fabs(m.current(led)) < 1e-6);
  CHECK(m.move(res, H('e', 5), H('e', 10)));
  m.advance(100e-6, 200);
  CHECK_NEAR(m.current(led), before, 1e-9);

  // Pulling the return wire breaks the loop.
  CHECK(m.remove(ret));
  m.advance(100e-6, 200);
  CHECK(std::fabs(m.current(led)) < 1e-6);

  // An LED straight across the battery burns out, then conducts nothing.
  m.clear();
  m.place(PartKind::Wire, P(Rail::TopPlus, 20), H('a', 20));
  const int doomed = m.place(PartKind::Led, H('c', 20), H('c', 21));
  m.place(PartKind::Wire, H('e', 21), P(Rail::BottomMinus, 21));
  m.advance(100e-6, 10);
  CHECK(m.find(doomed)->burnt);
  m.advance(100e-6, 10);
  CHECK(std::fabs(m.batteryCurrent()) < 1e-6);

  // A wire across the rails is a short, limited only by the battery itself.
  m.place(PartKind::Wire, P(Rail::TopPlus, 25), P(Rail::BottomMinus, 25));
  m.advance(100e-6, 10);
  CHECK_NEAR(m.batteryCurrent(), 9.0 / BoardModel::kBatteryOhms, 0.01);  // the wire adds a milliohm
  CHECK(m.failedSteps() == 0);
}

static void capacitorChargeSurvivesEdits() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;
  const int feed = m.place(PartKind::Wire, P(Rail::TopPlus, 5), H('a', 5));
  const int cap = m.place(PartKind::Capacitor, H('b', 5), H('b', 9), 100e-6);
  m.place(PartKind::Wire, H('a', 9), P(Rail::BottomMinus, 9));
  m.advance(100e-6, 100);  // 10 ms, far longer than 1.5 ohm x 100 uF
  CHECK_NEAR(m.voltage(cap), 9.0, 1e-3);
  m.remove(feed);          // the circuit is rebuilt here
  m.advance(100e-6, 100);
  CHECK_NEAR(m.voltage(cap), 9.0, 1e-3);
  CHECK(m.move(cap, H('g', 5), H('g', 9)));  // carried to the other half of the board, still charged
  m.advance(100e-6, 100);
  CHECK_NEAR(m.voltage(cap), 9.0, 1e-3);
}

static void transistorGain() {
  // Common emitter, lightly driven so it stays out of saturation.
  for (bool pnp : {false, true}) {
    const double s = pnp ? -1.0 : 1.0;
    Circuit c;
    const NodeId vcc = c.addNode(), base = c.addNode(), coll = c.addNode();
    c.add<VoltageSource>(vcc, kGround, 9.0 * s);
    c.add<Resistor>(vcc, base, 1e6);
    c.add<Resistor>(vcc, coll, 1000.0);
    BjtModel model;
    model.pnp = pnp;
    model.bf = 300.0;
    model.br = 4.0;
    auto& q = c.add<Bjt>(coll, base, kGround, model);
    Simulator sim(c);
    CHECK(sim.solveDC());
    const double ib = q.baseCurrent(sim.solution()) * s, ic = q.collectorCurrent(sim.solution()) * s;
    CHECK(ib > 7e-6 && ib < 9e-6);                    // (9 - 0.65) / 1M
    CHECK_NEAR(ic / ib, 300.0, 3.0);                  // forward gain
    CHECK_NEAR(sim.voltage(coll) * s, 9.0 - ic * 1000.0, 1e-6);
  }
  // Driven hard, it saturates: the collector sits a fraction of a volt above the emitter.
  Circuit c;
  const NodeId vcc = c.addNode(), base = c.addNode(), coll = c.addNode();
  c.add<VoltageSource>(vcc, kGround, 9.0);
  c.add<Resistor>(vcc, base, 10e3);
  c.add<Resistor>(vcc, coll, 1000.0);
  c.add<Bjt>(coll, base, kGround, BjtModel{false, 1e-14, 300.0, 4.0, 1.0, 1.0});
  Simulator sim(c);
  CHECK(sim.solveDC());
  CHECK(sim.voltage(coll) > 0.0 && sim.voltage(coll) < 0.2);
}

static void spiceImport() {
  double v = 0.0;
  CHECK(parseSpiceNumber("2.52n", v) && std::fabs(v - 2.52e-9) < 1e-18);
  CHECK(parseSpiceNumber("1E-14", v) && v == 1e-14);
  CHECK(parseSpiceNumber(".568", v) && v == 0.568);
  CHECK(parseSpiceNumber("42m", v) && std::fabs(v - 0.042) < 1e-12);
  CHECK(parseSpiceNumber("1meg", v) && v == 1e6);
  CHECK(parseSpiceNumber("4.7k", v) && v == 4700.0);
  CHECK(parseSpiceNumber("100pF", v) && std::fabs(v - 100e-12) < 1e-20);
  CHECK(!parseSpiceNumber("silicon", v));

  const auto models = parseSpiceModels(
      "* a comment\n"
      ".MODEL MyDiode D ( IS = 3n  N=1.9 , RS=0.5 mfg=Acme )  ; trailing note\n"
      ".model QFAST npn (BF=420\n"
      "+ IS=2e-14 BR=6)\n"
      ".model M1 NMOS(VTO=1)\n"
      "R1 a b 10k\n");
  CHECK(models.size() == 3);
  CHECK(models[0].name == "MyDiode" && models[0].type == "D");
  CHECK(std::fabs(models[0].params.at("is") - 3e-9) < 1e-18 && models[0].params.at("rs") == 0.5);
  CHECK(models[0].params.count("mfg") == 0);
  CHECK(models[1].type == "NPN" && models[1].params.at("bf") == 420.0 && models[1].params.at("br") == 6.0);

  Catalog cat;
  const size_t before = cat.entries().size();
  CHECK(cat.find("2n3904") && cat.find("2N3904")->bjt.bf == 300.0 && !cat.find("2N3904")->bjt.pnp);
  CHECK(cat.find("BC557B")->bjt.pnp && cat.find("BC557B")->pinout == "CBE");
  CHECK(std::fabs(cat.find("1N4148")->diode.n - 1.752) < 1e-12);
  CHECK(cat.find("LED_BLUE")->kind == PartKind::Led);

  // New names are added; a known name has its parameters replaced; MOSFETs are skipped.
  CHECK(cat.importSpice(".model MyDiode D(IS=3n N=1.9)\n.model 2N3904 NPN(BF=150 IS=1e-14)\n.model M1 NMOS(VTO=1)\n") == 2);
  CHECK(cat.entries().size() == before + 1);
  CHECK(cat.find("MyDiode")->category == "Imported" && cat.find("MyDiode")->kind == PartKind::Diode);
  CHECK(cat.find("2N3904")->bjt.bf == 150.0 && cat.find("2N3904")->category == "Basics");
}

static void ledColoursDropDifferentVoltages() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  double previous = 0.0;
  for (const char* name : {"LED_RED", "LED_GREEN", "LED_BLUE"}) {
    BoardModel m;
    m.place(PartKind::Resistor, P(Rail::TopPlus, 5), H('a', 5), 470.0);
    const int led = m.place(name, H('c', 5), H('c', 6));
    m.place(PartKind::Wire, H('e', 6), P(Rail::BottomMinus, 7));
    m.advance(100e-6, 50);
    CHECK(m.voltage(led) > previous + 0.3);  // red < green < blue
    CHECK(m.current(led) > 0.008);
    previous = m.voltage(led);
  }
  CHECK(previous > 3.0 && previous < 4.0);
}

static void threeLeggedParts() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;
  CHECK(m.place("2N3904", H('d', 8), H('d', 11)) == -1);  // legs must be two holes apart
  CHECK(m.place("2N3904", H('e', 8), H('f', 8)) == -1);   // not across the gap
  m.place(PartKind::Wire, H('a', 9), H('a', 20));
  const int q = m.place("2N3904", H('a', 8), H('a', 10));
  CHECK(q == -1);                                          // the middle hole is taken

  // Potentiometer as a divider across the battery; the wiper follows the knob.
  const int pot = m.place("Potentiometer", H('c', 14), H('c', 16));
  CHECK(pot > 0 && m.find(pot)->mid == H('c', 15));
  m.place(PartKind::Wire, P(Rail::TopPlus, 14), H('a', 14));
  m.place(PartKind::Wire, H('e', 16), P(Rail::BottomMinus, 16));
  m.setPosition(pot, 0.25);
  m.advance(100e-6, 10);
  const double supply = m.legVoltages(pot)[0];
  CHECK_NEAR(m.legVoltages(pot)[1], supply * 0.75, 1e-3);
  const auto legs = m.legCurrents(pot);
  CHECK_NEAR(legs[0], supply / 10e3, 1e-6);
  CHECK_NEAR(legs[0] + legs[1] + legs[2], 0.0, 1e-9);
  CHECK(m.move(pot, H('c', 15), H('c', 17)) && m.find(pot)->mid == H('c', 16));
}

static void blinkerOscillates() {
  BoardModel m;
  const Blinker b = buildBlinker(m);
  CHECK(b.led1 > 0 && b.led2 > 0 && b.q1 > 0 && b.q2 > 0);
  CHECK(m.parts().size() == 15);

  int flashes1 = 0, flashes2 = 0, bothOn = 0, neitherOn = 0;
  bool on1 = false, on2 = false;
  double wireSum = 0.0;
  for (int ms = 0; ms < 3000; ++ms) {
    m.advance(100e-6, 10);
    const bool now1 = m.current(b.led1) > 5e-3, now2 = m.current(b.led2) > 5e-3;
    flashes1 += now1 && !on1;
    flashes2 += now2 && !on2;
    bothOn += now1 && now2;
    neitherOn += !now1 && !now2;
    on1 = now1;
    on2 = now2;
    // Whatever enters a transistor leaves it.
    const auto legs = m.legCurrents(b.q1);
    wireSum = std::max(wireSum, std::fabs(legs[0] + legs[1] + legs[2]));
  }
  std::printf("  blinker: LED1 flashed %d times, LED2 %d times in 3 s; both on %d ms, neither %d ms\n",
              flashes1, flashes2, bothOn, neitherOn);
  CHECK(flashes1 >= 3 && flashes2 >= 3);
  CHECK(bothOn < 300 && neitherOn < 300);  // they take turns
  CHECK(wireSum < 1e-9);
  CHECK(m.failedSteps() == 0);
}

static std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

static int loadLibrary(Catalog& cat) {
  int total = 0;
  for (const char* file : {"Diodes", "Diodes_Extended", "DiodesSchottky", "Z-Diodes", "GeDiodes", "LEDs", "Transistors", "BJT_Extended",
                           "MOSFETs", "NMOSFETs", "PMOSFETs", "JFETs", "Varactor", "MicroCap_diodes", "MicroCap_jfets", "MicroCap_nmos",
                           "MicroCap_npn", "MicroCap_pmos", "MicroCap_pnp", "MicroCap_schottky", "MicroCap_zener", "QucsVDMOS_nmos",
                           "QucsVDMOS_pmos", "UGR_diodes", "UGR_jfets", "UGR_leds", "UGR_nmos", "UGR_npn", "UGR_pmos", "UGR_pnp",
                           "UGR_schottky", "UGR_zener"})
    total += cat.importQucs(readFile(std::string(BSIM_LIBRARY_DIR) + "/" + file + ".lib"));
  return total;
}

static void componentLibrary() {
  Catalog cat;
  const size_t builtIn = cat.entries().size();
  const int taken = loadLibrary(cat);
  int diodes = 0, zeners = 0, leds = 0, npn = 0, pnp = 0, mos = 0, jfets = 0;
  for (const CatalogEntry& e : cat.entries()) {
    diodes += e.kind == PartKind::Diode && e.zenerVolts == 0.0;
    zeners += e.kind == PartKind::Diode && e.zenerVolts > 0.0;
    leds += e.kind == PartKind::Led;
    const bool bjt = e.kind == PartKind::Transistor && e.device == CatalogEntry::Device::Bjt;
    npn += bjt && !e.bjt.pnp;
    pnp += bjt && e.bjt.pnp;
    mos += e.kind == PartKind::Transistor && e.device == CatalogEntry::Device::Mosfet;
    jfets += e.kind == PartKind::Transistor && e.device == CatalogEntry::Device::Jfet;
  }
  std::printf("  library: %d components read, catalog now %zu (%d diodes, %d with breakdown, %d LEDs, %d NPN, %d PNP, %d MOSFETs, %d JFETs)\n",
              taken, cat.entries().size(), diodes, zeners, leds, npn, pnp, mos, jfets);
  CHECK(mos > 300 && jfets > 100);
  CHECK(taken > 1500);
  CHECK(cat.entries().size() > 10000);  // with the Micro-Cap and UGR collections
  CHECK(npn > 400 && pnp > 200 && zeners > 80);

  // Known parts took the library's figures and kept what the library does not know.
  const CatalogEntry* d = cat.find("1N4148");
  CHECK(d && std::fabs(d->diode.is - 222e-12) < 1e-15 && std::fabs(d->diode.n - 1.65) < 1e-9);
  CHECK(cat.find("BC557B")->pinout == "CBE" && cat.find("BC557B")->bjt.pnp);
  CHECK(cat.find("LED_RED") && std::fabs(cat.find("LED_RED")->diode.n - 4.09) < 1e-9);
  CHECK(cat.find("LED_INFRARED") && cat.find("LED_INFRARED")->kind == PartKind::Led);
  CHECK(cat.find("1N4733A") && std::fabs(cat.find("1N4733A")->zenerVolts - 3.69) < 1e-9);
  CHECK(cat.find("1n4001")->maxCurrent == 2.5);  // "50V, 1.0A" in its description

  // Every imported part has parameters the solver can use.
  for (const CatalogEntry& e : cat.entries()) {
    if (e.kind == PartKind::Diode || e.kind == PartKind::Led) CHECK(e.diode.is > 0 && e.diode.n > 0);
    if (e.kind == PartKind::Transistor) CHECK(e.pinout.size() == 3);
    if (e.kind == PartKind::Transistor && e.device == CatalogEntry::Device::Bjt) CHECK(e.bjt.is > 0 && e.bjt.bf > 0);
  }
}

static void zenerRegulates() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;
  loadLibrary(m.catalog());
  // 9 V through 470 ohm into a 5.1 V Zener, connected backwards as Zeners are.
  m.place(PartKind::Resistor, P(Rail::TopPlus, 5), H('a', 5), 470.0);
  const int z = m.place("1N4733A", H('c', 9), H('c', 5));  // cathode on the resistor
  m.place(PartKind::Wire, H('e', 9), P(Rail::BottomMinus, 9));
  CHECK(z > 0);
  m.advance(100e-6, 50);
  CHECK_NEAR(-m.voltage(z), 5.1, 0.25);
  CHECK(m.current(z) < -5e-3);  // current runs cathode to anode
  CHECK(m.failedSteps() == 0);

  // The right way round it is an ordinary diode.
  CHECK(m.move(z, H('c', 5), H('c', 9)));
  m.advance(100e-6, 50);
  CHECK(m.voltage(z) > 0.5 && m.voltage(z) < 1.0);
}

static void everyLibraryTransistorWorks() {
  // Each one as a common-emitter switch: it must solve and it must turn on.
  Catalog cat;
  loadLibrary(cat);
  int tested = 0, failed = 0, notConducting = 0;
  for (const CatalogEntry& e : cat.entries()) {
    if (e.kind != PartKind::Transistor || e.device != CatalogEntry::Device::Bjt) continue;
    const double s = e.bjt.pnp ? -1.0 : 1.0;
    Circuit c;
    const NodeId vcc = c.addNode(), base = c.addNode(), coll = c.addNode();
    c.add<VoltageSource>(vcc, kGround, 9.0 * s);
    c.add<Resistor>(vcc, base, 10e3);
    c.add<Resistor>(vcc, coll, 1000.0);
    auto& q = c.add<Bjt>(coll, base, kGround, e.bjt);
    Simulator sim(c);
    ++tested;
    if (!sim.solveDC()) ++failed;
    else if (q.collectorCurrent(sim.solution()) * s < 1e-3) ++notConducting;
  }
  std::printf("  %d transistors solved as a switch: %d failed, %d did not conduct\n", tested, failed, notConducting);
  CHECK(tested > 1000);
  CHECK(failed == 0);
  CHECK(notConducting == 0);
}

static void fieldEffectTransistors() {
  // n-MOSFET in saturation: Id = beta/2 (Vgs - Vt)^2.
  for (bool pch : {false, true}) {
    const double s = pch ? -1.0 : 1.0;
    Circuit c;
    const NodeId vdd = c.addNode(), gate = c.addNode(), drain = c.addNode();
    c.add<VoltageSource>(vdd, kGround, 9.0 * s);
    c.add<VoltageSource>(gate, kGround, 3.0 * s);
    c.add<Resistor>(vdd, drain, 10.0);
    FetModel m;
    m.pChannel = pch;
    m.vt0 = 2.0;
    m.beta = 0.1;
    auto& q = c.add<Fet>(drain, gate, kGround, m);
    Simulator sim(c);
    CHECK(sim.solveDC());
    CHECK_NEAR(q.drainCurrent(sim.solution()) * s, 0.05, 1e-6);
    CHECK_NEAR(sim.voltage(drain) * s, 8.5, 1e-5);
  }
  // Driven hard into a 1 k load it is a closed switch; with the gate at the source it is open.
  for (double vg : {9.0, 0.0}) {
    Circuit c;
    const NodeId vdd = c.addNode(), gate = c.addNode(), drain = c.addNode();
    c.add<VoltageSource>(vdd, kGround, 9.0);
    c.add<VoltageSource>(gate, kGround, vg);
    c.add<Resistor>(vdd, drain, 1000.0);
    FetModel m;
    m.vt0 = 2.0;
    m.beta = 0.1;
    c.add<Fet>(drain, gate, kGround, m);
    Simulator sim(c);
    CHECK(sim.solveDC());
    if (vg > 0) CHECK(sim.voltage(drain) < 0.05);
    else CHECK_NEAR(sim.voltage(drain), 9.0, 1e-3);
  }
  // JFET with its gate tied to its source passes Idss = beta * Vp^2.
  Circuit c;
  const NodeId vdd = c.addNode(), drain = c.addNode();
  c.add<VoltageSource>(vdd, kGround, 9.0);
  c.add<Resistor>(vdd, drain, 100.0);
  FetModel j;
  j.jfet = true;
  j.vt0 = -0.6;
  j.beta = 1.621e-3;
  auto& q = c.add<Fet>(drain, kGround, kGround, j);
  Simulator sim(c);
  CHECK(sim.solveDC());
  CHECK_NEAR(q.drainCurrent(sim.solution()), 1.621e-3 * 0.36, 1e-7);
}

static void everyLibraryFetWorks() {
  Catalog cat;
  loadLibrary(cat);
  int tested = 0, failed = 0, notConducting = 0;
  for (const CatalogEntry& e : cat.entries()) {
    if (e.kind != PartKind::Transistor || e.device == CatalogEntry::Device::Bjt) continue;
    const double s = e.fet.pChannel ? -1.0 : 1.0;
    Circuit c;
    const NodeId vdd = c.addNode(), gate = c.addNode(), drain = c.addNode();
    c.add<VoltageSource>(vdd, kGround, 12.0 * s);
    // MOSFETs get the full supply on the gate; JFETs conduct with the gate at the source.
    c.add<VoltageSource>(gate, kGround, e.fet.jfet ? 0.0 : 12.0 * s);
    c.add<Resistor>(vdd, drain, 1000.0);
    auto& q = c.add<Fet>(drain, gate, kGround, e.fet);
    Simulator sim(c);
    ++tested;
    if (!sim.solveDC()) ++failed;
    else if (q.drainCurrent(sim.solution()) * s < (e.fet.jfet ? 1e-5 : 1e-3)) ++notConducting;
  }
  std::printf("  %d field-effect transistors solved as a switch: %d failed, %d did not conduct\n", tested, failed, notConducting);
  CHECK(tested > 400);
  CHECK(failed == 0);
  CHECK(notConducting == 0);
}

static void mosfetOnTheBoard() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;
  loadLibrary(m.catalog());
  // 2N7000 (legs S-G-D) switching an LED from a potentiometer on its gate.
  const CatalogEntry* e = m.catalog().find("2N7000");
  CHECK(e && e->device == CatalogEntry::Device::Mosfet && e->pinout == "SGD");
  const int q = m.place("2N7000", H('d', 10), H('d', 12));  // S 10, G 11, D 12
  m.place(PartKind::Wire, H('a', 10), P(Rail::BottomMinus, 10));
  m.place(PartKind::Resistor, P(Rail::TopPlus, 14), H('a', 14), 470.0);
  const int led = m.place("LED_RED", H('c', 14), H('c', 12));
  const int pot = m.place("Potentiometer", H('g', 10), H('g', 12));
  m.place(PartKind::Wire, P(Rail::TopPlus, 9), H('i', 10));
  m.place(PartKind::Wire, H('j', 12), P(Rail::BottomMinus, 13));
  m.place(PartKind::Wire, H('b', 11), H('h', 11));  // wiper to gate
  CHECK(q > 0 && led > 0 && pot > 0);

  m.setPosition(pot, 0.1);  // wiper near the supply: gate high
  m.advance(100e-6, 100);
  CHECK(m.current(led) > 0.01);
  const auto legs = m.legCurrents(q);
  CHECK_NEAR(legs[2], m.current(led), 1e-6);          // the drain leg carries the LED current
  CHECK_NEAR(legs[0] + legs[1] + legs[2], 0.0, 1e-9);
  m.setPosition(pot, 0.95);  // gate near ground: off
  m.advance(100e-6, 100);
  CHECK(m.current(led) < 1e-4);
  CHECK(m.failedSteps() == 0);
}

// A chip on a 9 V supply with some pins tied high or low.
struct ChipBench {
  Circuit c;
  std::vector<NodeId> pins;
  NodeId vcc;
  ChipBench(int pinCount, int supplyPin, int groundPin) {
    for (int i = 0; i < pinCount; ++i) pins.push_back(c.addNode());
    vcc = pins[supplyPin - 1];
    pins[groundPin - 1] = kGround;
    c.add<VoltageSource>(vcc, kGround, 9.0);
  }
  VoltageSource& drive(int pin, bool high) { return c.add<VoltageSource>(pins[pin - 1], kGround, high ? 9.0 : 0.0); }
  double volts(const Simulator& sim, int pin) const { return sim.voltage(pins[pin - 1]); }
};

// Runs a chip for a few steps so it powers up, reads its inputs and drives its outputs.
static void settle(Simulator& sim, int steps = 3) {
  for (int i = 0; i < steps; ++i) CHECK(sim.step(1e-4));
}

static void logicGates() {
  struct Case {
    const char* spec;
    bool truth[4];  // output on pin 3 for inputs (pin 1, pin 2) = 00, 01, 10, 11
  };
  const Case cases[] = {{"nand 1,2>3", {1, 1, 1, 0}}, {"and 1,2>3", {0, 0, 0, 1}}, {"or 1,2>3", {0, 1, 1, 1}},
                        {"xor 1,2>3", {0, 1, 1, 0}},  {"nor 1,2>3", {1, 0, 0, 0}}};
  for (const Case& k : cases)
    for (int in = 0; in < 4; ++in) {
      ChipBench b(14, 14, 7);
      b.drive(1, in & 2);
      b.drive(2, in & 1);
      b.c.add<Resistor>(b.pins[2], kGround, 10e3);  // a light load on the output
      CHECK(makeChip(b.c, "gates", k.spec, b.pins) != nullptr);
      Simulator sim(b.c);
      settle(sim);
      CHECK((b.volts(sim, 3) > 4.5) == k.truth[in]);
    }
  // A three-input gate and an inverter, from the same description language.
  ChipBench three(14, 14, 7);
  three.drive(1, true);
  three.drive(2, true);
  three.drive(13, true);
  makeChip(three.c, "gates", "nand 1,2,13>12 3,4,5>6", three.pins);
  Simulator s1(three.c);
  settle(s1);
  CHECK(three.volts(s1, 12) < 0.5 && three.volts(s1, 6) > 8.5);  // all high -> low; the other gate's inputs float low
  ChipBench inv(14, 14, 7);
  inv.drive(1, true);
  makeChip(inv.c, "gates", "not 1>2 3>4", inv.pins);
  Simulator s2(inv.c);
  settle(s2);
  CHECK(inv.volts(s2, 2) < 0.5);
  Circuit none;
  CHECK(makeChip(none, "no such chip", "", {}) == nullptr);
}

static void timer555Astable() {
  // The classic: Ra from supply to DISCH, Rb from DISCH to THRES+TRIG, C from there to ground.
  const double ra = 10e3, rb = 47e3, cap = 1e-6;
  ChipBench b(8, 8, 1);
  b.c.add<Resistor>(b.vcc, b.pins[6], ra);
  b.c.add<Resistor>(b.pins[6], b.pins[5], rb);
  b.c.add<Switch>(b.pins[5], b.pins[1], true);  // THRES tied to TRIG
  b.c.add<Capacitor>(b.pins[5], kGround, cap);
  b.c.add<Switch>(b.pins[3], b.vcc, true);      // RESET held high
  auto& timer = b.c.add<Timer555>(b.pins);
  Simulator sim(b.c);
  int rising = 0, highSteps = 0, steps = 20000;  // 2 s
  bool was = false;
  double firstEdge = 0, lastEdge = 0;
  for (int i = 0; i < steps; ++i) {
    CHECK(sim.step(1e-4));
    const bool high = b.volts(sim, 3) > 4.5;
    if (high && !was) {
      if (++rising == 1) firstEdge = sim.time();
      lastEdge = sim.time();
    }
    highSteps += high && sim.time() > 0.5;
    was = high;
  }
  const double measured = (rising - 1) / (lastEdge - firstEdge), expected = 1.44 / ((ra + 2 * rb) * cap);
  std::printf("  555 astable: %.2f Hz, formula says %.2f Hz\n", measured, expected);
  CHECK_NEAR(measured, expected, 0.05 * expected);
  // Duty cycle (Ra+Rb)/(Ra+2Rb) = 55 %.
  CHECK_NEAR(highSteps / double(steps - 5000), (ra + rb) / (ra + 2 * rb), 0.04);
  CHECK(timer.state() == "output high" || timer.state() == "output low");
}

static void counters() {
  // 4017: each rising clock edge moves the single high output along.
  {
    ChipBench b(16, 16, 8);
    VoltageSource& clock = b.drive(14, false);
    b.drive(13, false);  // enabled
    b.drive(15, false);  // not reset
    auto& chip = b.c.add<Counter4017>(b.pins);
    Simulator sim(b.c);
    auto pulse = [&] {
      clock.volts = 9.0;
      for (int i = 0; i < 3; ++i) sim.step(1e-4);
      clock.volts = 0.0;
      for (int i = 0; i < 3; ++i) sim.step(1e-4);
    };
    for (int i = 0; i < 3; ++i) sim.step(1e-4);
    CHECK(b.volts(sim, 3) > 8.5 && b.volts(sim, 2) < 0.5);  // Q0 high
    pulse();
    CHECK(b.volts(sim, 2) > 8.5 && b.volts(sim, 3) < 0.5);  // Q1 high
    for (int i = 0; i < 6; ++i) pulse();
    CHECK(chip.state() == "count 7" && b.volts(sim, 6) > 8.5);  // Q7 is pin 6
    CHECK(b.volts(sim, 12) < 0.5);                              // carry is low for 5-9
    for (int i = 0; i < 3; ++i) pulse();
    CHECK(chip.state() == "count 0");
  }
  // 4026: the segment outputs spell each digit.
  {
    ChipBench b(16, 16, 8);
    VoltageSource& clock = b.drive(1, false);
    b.drive(2, false);  // not inhibited
    b.drive(3, true);   // display on
    b.drive(15, false);
    makeChip(b.c, "4026", "", b.pins);
    Simulator sim(b.c);
    const int segmentPins[7] = {10, 12, 13, 9, 11, 6, 7};
    for (int digit = 0; digit < 10; ++digit) {
      for (int i = 0; i < 3; ++i) sim.step(1e-4);
      unsigned lit = 0;
      for (int s = 0; s < 7; ++s) lit |= (b.volts(sim, segmentPins[s]) > 4.5) << s;
      CHECK(lit == sevenSegmentPattern(digit));
      clock.volts = 9.0;
      for (int i = 0; i < 3; ++i) sim.step(1e-4);
      clock.volts = 0.0;
    }
    CHECK(sevenSegmentPattern(8) == 0x7F && sevenSegmentPattern(1) == 0x06 && sevenSegmentPattern(12) == 0);
  }
  // A chip without power drives nothing.
  Circuit c;
  std::vector<NodeId> pins;
  for (int i = 0; i < 14; ++i) pins.push_back(c.addNode());
  c.add<Resistor>(pins[2], kGround, 10e3);
  c.add<LogicGates>("nand 1,2>3", pins);
  Simulator sim(c);
  for (int i = 0; i < 3; ++i) CHECK(sim.step(1e-4));
  CHECK_NEAR(sim.voltage(pins[2]), 0.0, 1e-6);
}

static void chipsOnTheBoard() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;

  // A chip straddles the gap: pin 1 in column f, the last pin straight across in column e.
  CHECK(m.place("NE555", H('e', 2), H('f', 2)) == -1);   // wrong way round
  CHECK(m.place("NE555", H('f', 2), H('e', 3)) == -1);   // not straight across
  CHECK(m.place("NE555", H('f', 28), H('e', 28)) == -1); // runs off the end of the board
  const auto ends = m.chipEnds("NE555", H('b', 6));       // one click anywhere in the row
  CHECK(ends && ends->first == H('f', 6) && ends->second == H('e', 6));
  const int timer = m.place("NE555", ends->first, ends->second);
  CHECK(timer > 0 && m.find(timer)->pins.size() == 8);
  CHECK(m.find(timer)->pins[3] == H('f', 9) && m.find(timer)->pins[4] == H('e', 9));  // pins 4 and 5 face each other
  CHECK(!m.isFree(H('e', 7)) && m.isFree(H('d', 7)));
  CHECK(m.place("CD4017", H('f', 8), H('e', 8)) == -1);  // would overlap the 555
  CHECK(!m.chipEnds("Resistor", H('b', 6)));
  CHECK(m.move(timer, H('f', 12), H('e', 12)) && m.find(timer)->pins[0] == H('f', 12));

  // RGB LED: four legs in a row. Lighting the green leg lights only green.
  const int rgb = m.place("RGB_LED", H('c', 20), H('c', 23));
  CHECK(rgb > 0 && m.find(rgb)->pins.size() == 4);
  CHECK(m.place("RGB_LED", H('c', 24), H('c', 26)) == -1);  // three holes is one short
  m.place(PartKind::Resistor, P(Rail::TopPlus, 22), H('a', 22), 470.0);  // to the G leg, row 22
  m.place(PartKind::Wire, H('a', 21), P(Rail::BottomMinus, 21));         // common leg, row 21
  m.advance(100e-6, 50);
  const std::vector<double> colours = m.lights(rgb);
  CHECK(colours.size() == 3 && colours[1] > 0.01 && colours[0] < 1e-6 && colours[2] < 1e-6);

  // Bar graph: twenty pins, ten LEDs straight across.
  const int bar = m.place("LED_BAR", H('f', 1), H('e', 1));
  CHECK(bar > 0 && m.find(bar)->pins.size() == 20);
  m.place(PartKind::Resistor, P(Rail::BottomPlus, 3), H('h', 3), 470.0);  // anode 3 is f3
  m.place(PartKind::Wire, P(Rail::TopPlus, 25), P(Rail::BottomPlus, 25));
  m.place(PartKind::Wire, H('a', 3), P(Rail::BottomMinus, 4));             // cathode 3 is e3
  m.advance(100e-6, 50);
  const std::vector<double> bars = m.lights(bar);
  CHECK(bars.size() == 10 && bars[2] > 0.01 && bars[1] < 1e-6 && bars[3] < 1e-6);
  CHECK(m.failedSteps() == 0);
}

// Reads the digit a 7-segment display is showing from its segment currents, or -1.
static int digitShown(const BoardModel& m, int display) {
  const std::vector<double> lights = m.lights(display);
  if (lights.size() != 8) return -1;
  unsigned lit = 0;
  for (int s = 0; s < 7; ++s) lit |= (lights[s] > 1e-3) << s;
  for (int d = 0; d < 10; ++d)
    if (sevenSegmentPattern(d) == lit) return d;
  return -1;
}

static void counterExample() {
  BoardModel m;
  const Counter c = buildCounter(m);
  CHECK(c.timer > 0 && c.counter > 0 && c.display > 0);
  CHECK(m.parts().size() == 26);

  // Run 5 s. The display must always show a digit, and step through them in order.
  int changes = 0, wrong = 0, last = -1;
  for (int ms = 0; ms < 5000; ++ms) {
    m.advance(100e-6, 10);
    if (ms < 20) continue;  // the chips power up over the first steps
    const int shown = digitShown(m, c.display);
    if (shown < 0) ++wrong;
    if (shown >= 0 && shown != last) {
      if (last >= 0 && shown != (last + 1) % 10) ++wrong;
      ++changes;
      last = shown;
    }
  }
  std::printf("  counter: display changed %d times in 5 s, now shows %d (%s, %s)\n", changes, last,
              m.chipState(c.counter).c_str(), m.chipState(c.timer).c_str());
  CHECK(changes >= 6 && changes <= 9);  // the 555 runs at about 1.4 Hz
  CHECK(wrong == 0);
  CHECK(m.chipState(c.counter) == "count " + std::to_string(last));
  CHECK(m.pinVoltages(c.timer).size() == 8 && m.pinVoltages(c.timer)[7] > 8.5);  // pin 8 is the supply
  CHECK(m.failedSteps() == 0);

  // It survives a save and load.
  BoardModel again;
  const LoadResult r = loadBoard(again, saveBoard(m));
  CHECK(r.ok && r.skipped == 0 && again.parts().size() == m.parts().size());
  CHECK(saveBoard(again) == saveBoard(m));
}

// One clock pulse on a driven pin.
static void pulse(Simulator& sim, VoltageSource& clock) {
  clock.volts = 9.0;
  settle(sim);
  clock.volts = 0.0;
  settle(sim);
}

// The value on several output pins, first pin listed as bit 0.
static unsigned outputs(const ChipBench& b, const Simulator& sim, std::initializer_list<int> pins) {
  unsigned value = 0, bit = 0;
  for (int pin : pins) value |= unsigned(b.volts(sim, pin) > 4.5) << bit++;
  return value;
}

static void moreCounters() {
  // 74161: counts up, loads a value, wraps at 16; 74160 wraps at 10.
  for (const char* model : {"74161", "74160"}) {
    ChipBench b(16, 16, 8);
    VoltageSource& clock = b.drive(2, false);
    VoltageSource& clear = b.drive(1, true);
    VoltageSource& load = b.drive(9, true);
    b.drive(7, true);
    b.drive(10, true);
    b.drive(3, false), b.drive(4, true), b.drive(5, true), b.drive(6, false);  // parallel input = 6
    makeChip(b.c, model, "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    for (int i = 0; i < 3; ++i) pulse(sim, clock);
    CHECK(outputs(b, sim, {14, 13, 12, 11}) == 3);
    load.volts = 0.0;
    pulse(sim, clock);
    load.volts = 9.0;
    CHECK(outputs(b, sim, {14, 13, 12, 11}) == 6);
    const unsigned modulus = std::string(model) == "74160" ? 10 : 16;
    for (unsigned i = 6; i < modulus - 1; ++i) pulse(sim, clock);
    CHECK(outputs(b, sim, {14, 13, 12, 11}) == modulus - 1 && b.volts(sim, 15) > 4.5);  // carry at the top count
    pulse(sim, clock);
    CHECK(outputs(b, sim, {14, 13, 12, 11}) == 0);
    pulse(sim, clock);
    clear.volts = 0.0;  // the 161 and 160 clear at once, no clock needed
    settle(sim);
    CHECK(outputs(b, sim, {14, 13, 12, 11}) == 0);
  }
  // 4040 counts falling edges in binary.
  ChipBench b(16, 16, 8);
  VoltageSource& clock = b.drive(10, false);
  b.drive(11, false);
  makeChip(b.c, "4040", "", b.pins);
  Simulator sim(b.c);
  settle(sim);
  for (int i = 0; i < 5; ++i) pulse(sim, clock);
  CHECK(outputs(b, sim, {9, 7, 6}) == 5);  // Q1 Q2 Q3
}

static void flipFlopsAndShiftRegisters() {
  // 7474: Q takes D on the rising clock edge; clear (active low) overrides.
  {
    ChipBench b(14, 14, 7);
    VoltageSource& d = b.drive(2, true);
    VoltageSource& clock = b.drive(3, false);
    VoltageSource& clear = b.drive(1, true);
    b.drive(4, true);
    makeChip(b.c, "7474", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(b.volts(sim, 5) < 0.5 && b.volts(sim, 6) > 8.5);
    pulse(sim, clock);
    CHECK(b.volts(sim, 5) > 8.5 && b.volts(sim, 6) < 0.5);
    d.volts = 0.0;
    settle(sim);
    CHECK(b.volts(sim, 5) > 8.5);  // no clock edge, no change
    d.volts = 9.0;
    clear.volts = 0.0;
    settle(sim);
    CHECK(b.volts(sim, 5) < 0.5);
  }
  // 4013: the same, with active-high set and reset.
  {
    ChipBench b(14, 14, 7);
    b.drive(5, true);
    VoltageSource& clock = b.drive(3, false);
    VoltageSource& reset = b.drive(4, false);
    b.drive(6, false);
    makeChip(b.c, "4013", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    pulse(sim, clock);
    CHECK(b.volts(sim, 1) > 8.5);
    reset.volts = 9.0;
    settle(sim);
    CHECK(b.volts(sim, 1) < 0.5 && b.volts(sim, 2) > 8.5);
  }
  // 74595: shift a byte in, latch it, read it on the outputs; OE' high lets them float.
  {
    ChipBench b(16, 16, 8);
    VoltageSource& data = b.drive(14, false);
    VoltageSource& shiftClock = b.drive(11, false);
    VoltageSource& latchClock = b.drive(12, false);
    VoltageSource& outputEnable = b.drive(13, false);
    b.drive(10, true);
    b.c.add<Resistor>(b.pins[14], kGround, 10e3);  // QA to ground, to see it float
    makeChip(b.c, "74595", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    const unsigned byte = 0xB1;  // sent most significant bit first
    for (int bit = 7; bit >= 0; --bit) {
      data.volts = (byte >> bit) & 1 ? 9.0 : 0.0;
      settle(sim);
      pulse(sim, shiftClock);
    }
    CHECK(outputs(b, sim, {15, 1, 2, 3, 4, 5, 6, 7}) == 0);  // nothing shows until latched
    pulse(sim, latchClock);
    CHECK(outputs(b, sim, {15, 1, 2, 3, 4, 5, 6, 7}) == byte);
    outputEnable.volts = 9.0;
    settle(sim);
    CHECK(b.volts(sim, 15) < 0.01);  // floating, pulled down by the resistor
  }
  // 74164: serial in is pins 1 AND 2.
  ChipBench b(14, 14, 7);
  b.drive(1, true);
  b.drive(2, true);
  VoltageSource& clock = b.drive(8, false);
  b.drive(9, true);
  makeChip(b.c, "74164", "", b.pins);
  Simulator sim(b.c);
  settle(sim);
  for (int i = 0; i < 3; ++i) pulse(sim, clock);
  CHECK(outputs(b, sim, {3, 4, 5, 6, 10, 11, 12, 13}) == 0x07);
}

static void decodersAndArithmetic() {
  // 74138: address 5 pulls Y5 (pin 10) low and nothing else.
  {
    ChipBench b(16, 16, 8);
    b.drive(1, true), b.drive(2, false), b.drive(3, true);  // A B C = 1 0 1
    b.drive(6, true), b.drive(4, false), b.drive(5, false);
    makeChip(b.c, "74138", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(outputs(b, sim, {15, 14, 13, 12, 11, 10, 9, 7}) == (0xFFu & ~(1u << 5)));
  }
  // 74139: each half on its own.
  {
    ChipBench b(16, 16, 8);
    b.drive(1, false), b.drive(2, false), b.drive(3, true);    // half 1 enabled, address 2
    b.drive(15, true), b.drive(14, true), b.drive(13, true);   // half 2 disabled
    makeChip(b.c, "74139", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(outputs(b, sim, {4, 5, 6, 7}) == 0xB && outputs(b, sim, {12, 11, 10, 9}) == 0xF);
  }
  // 74151: picks input D6 (pin 13).
  {
    ChipBench b(16, 16, 8);
    b.drive(11, false), b.drive(10, true), b.drive(9, true);  // A B C = 0 1 1
    b.drive(7, false);
    b.drive(13, true);
    for (int pin : {4, 3, 2, 1, 15, 14, 12}) b.drive(pin, false);
    makeChip(b.c, "74151", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(b.volts(sim, 5) > 8.5 && b.volts(sim, 6) < 0.5);
  }
  // 74157: select high passes the B inputs.
  {
    ChipBench b(16, 16, 8);
    b.drive(1, true), b.drive(15, false);
    b.drive(2, false), b.drive(3, true);    // 1A 1B
    b.drive(5, true), b.drive(6, false);    // 2A 2B
    b.drive(11, false), b.drive(10, true);  // 3A 3B
    b.drive(14, true), b.drive(13, false);  // 4A 4B
    makeChip(b.c, "74157", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(outputs(b, sim, {4, 7, 9, 12}) == 0x5);
  }
  // 74283: 9 + 7 = 16: sum 0, carry out.
  {
    ChipBench b(16, 16, 8);
    b.drive(5, true), b.drive(3, false), b.drive(14, false), b.drive(12, true);  // A = 9
    b.drive(6, true), b.drive(2, true), b.drive(15, true), b.drive(11, false);   // B = 7
    b.drive(7, false);
    makeChip(b.c, "74283", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(outputs(b, sim, {4, 1, 13, 10}) == 0 && b.volts(sim, 9) > 8.5);
  }
  // 4511: every digit, then blank above nine.
  for (unsigned value = 0; value < 16; ++value) {
    ChipBench b(16, 16, 8);
    b.drive(7, value & 1), b.drive(1, value & 2), b.drive(2, value & 4), b.drive(6, value & 8);
    b.drive(3, true), b.drive(4, true), b.drive(5, false);
    makeChip(b.c, "4511", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(outputs(b, sim, {13, 12, 11, 10, 9, 15, 14}) == sevenSegmentPattern(int(value), false));
  }
}

static void opAmpAndComparator() {
  // Follower: the output tracks the input, also into a load.
  {
    Circuit c;
    const NodeId vcc = c.addNode(), in = c.addNode(), out = c.addNode();
    c.add<VoltageSource>(vcc, kGround, 9.0);
    auto& source = c.add<VoltageSource>(in, kGround, 3.0);
    c.add<Resistor>(out, kGround, 1000.0);
    c.add<OpAmp>(in, out, out, vcc, kGround);
    Simulator sim(c);
    for (int i = 0; i < 50; ++i) CHECK(sim.step(1e-4));
    CHECK_NEAR(sim.voltage(out), 3.0, 0.02);
    source.volts = 8.9;  // more than the output can reach: it stops 1.5 V short of the supply
    for (int i = 0; i < 50; ++i) CHECK(sim.step(1e-4));
    CHECK_NEAR(sim.voltage(out), 7.5 * 1000.0 / 1050.0, 0.02);  // the limit, less the drop in its 50 ohm output
    CHECK(sim.voltage(out) <= 7.51);  // and never overshoots the limit on the way
  }
  // Non-inverting amplifier, gain 1 + 10k/1k = 11.
  {
    Circuit c;
    const NodeId vcc = c.addNode(), in = c.addNode(), out = c.addNode(), feedback = c.addNode();
    c.add<VoltageSource>(vcc, kGround, 9.0);
    c.add<VoltageSource>(in, kGround, 0.5);
    c.add<Resistor>(out, feedback, 10e3);
    c.add<Resistor>(feedback, kGround, 1e3);
    c.add<OpAmp>(in, feedback, out, vcc, kGround);
    Simulator sim(c);
    double peak = 0.0;
    for (int i = 0; i < 100; ++i) {
      CHECK(sim.step(1e-4));
      peak = std::max(peak, sim.voltage(out));
    }
    CHECK_NEAR(sim.voltage(out), 5.5, 0.1);
    CHECK(peak < 7.6);  // settles without banging into the rail
  }
  // Open loop it is a comparator: full swing one way or the other.
  for (double plus : {4.0, 6.0}) {
    Circuit c;
    const NodeId vcc = c.addNode(), p = c.addNode(), n = c.addNode(), out = c.addNode();
    c.add<VoltageSource>(vcc, kGround, 9.0);
    c.add<VoltageSource>(p, kGround, plus);
    c.add<VoltageSource>(n, kGround, 5.0);
    c.add<Resistor>(out, kGround, 10e3);
    c.add<OpAmp>(p, n, out, vcc, kGround);
    Simulator sim(c);
    for (int i = 0; i < 20; ++i) CHECK(sim.step(1e-4));
    if (plus > 5.0) CHECK_NEAR(sim.voltage(out), 7.5, 0.05);
    else CHECK(sim.voltage(out) < 0.05);
  }
  // LM393: the output only pulls down; a pull-up resistor makes the high level.
  for (bool minusHigher : {true, false}) {
    ChipBench b(8, 8, 4);
    b.drive(2, minusHigher);
    b.c.add<VoltageSource>(b.pins[2], kGround, 4.5);  // + input at half supply
    b.c.add<Resistor>(b.vcc, b.pins[0], 10e3);
    makeChip(b.c, "393", "", b.pins);
    Simulator sim(b.c);
    settle(sim);
    CHECK(minusHigher ? b.volts(sim, 1) < 0.1 : b.volts(sim, 1) > 8.9);
  }
}

static void everyCatalogChipRuns() {
  // Each chip and display in the catalog can be put on a board, powered, and stepped.
  using Rail = Breadboard::Rail;
  Catalog cat;
  int chips = 0;
  for (const CatalogEntry& e : cat.entries()) {
    if (e.kind != PartKind::Chip) continue;
    ++chips;
    CHECK(int(e.pinNames.size()) == e.pinCount && (e.pinCount % 2 == 0 || e.legs > 0));
    BoardModel m;
    // Modules stand on a row of legs; the three-legged ones are placed by their two ends, like a transistor.
    auto ends = m.chipEnds(e.name, HoleRef::strip('a', 3));
    if (e.legs == 3) ends = std::pair{HoleRef::strip('a', 3), HoleRef::strip('a', 5)};
    CHECK(ends.has_value());
    if (!ends) continue;
    const int id = m.place(e.name, ends->first, ends->second);
    CHECK(id > 0);
    m.place(PartKind::Wire, HoleRef::power(Rail::TopPlus, 1), HoleRef::power(Rail::BottomPlus, 1 + 1));
    m.advance(100e-6, 20);
    CHECK(int(m.pinVoltages(id).size()) == e.pinCount);
    CHECK(m.failedSteps() == 0);
    if (m.failedSteps() != 0 || id <= 0) std::printf("    (%s)\n", e.name.c_str());
  }
  std::printf("  %d chips and displays in the catalog, each placed and stepped\n", chips);
  CHECK(chips >= 40);
}

static void opAmpOnTheBoard() {
  // LM358 as a follower of a potentiometer's wiper, lighting an LED from its output.
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;
  const int amp = m.place("LM358", H('f', 10), H('e', 10));  // pins 1-4 on f10-f13, pins 8-5 on e10-e13
  CHECK(amp > 0);
  m.place(PartKind::Wire, H('a', 10), P(Rail::TopPlus, 10));       // 8 VCC
  m.place(PartKind::Wire, H('j', 13), P(Rail::BottomMinus, 13));   // 4 GND
  const int pot = m.place("Potentiometer", H('h', 16), H('h', 18));
  m.place(PartKind::Wire, P(Rail::TopPlus, 16), H('j', 16));
  m.place(PartKind::Wire, H('j', 18), P(Rail::BottomMinus, 19));
  m.place(PartKind::Wire, H('i', 17), H('i', 12));                 // wiper to 3 IN+
  m.place(PartKind::Wire, H('g', 10), H('g', 11));                 // 1 OUT to 2 IN-: a follower
  m.setPosition(pot, 0.5);
  m.advance(100e-6, 200);
  const std::vector<double> pins = m.pinVoltages(amp);
  CHECK(pins.size() == 8);
  CHECK_NEAR(pins[2], 4.5, 0.05);        // the wiper, at half the supply
  CHECK_NEAR(pins[0], pins[2], 0.03);    // the output follows it
  m.setPosition(pot, 0.8);
  m.advance(100e-6, 200);
  CHECK_NEAR(m.pinVoltages(amp)[0], 9.0 * 0.2, 0.05);
  CHECK(m.failedSteps() == 0);
}

static void newExamples() {
  CHECK(examples().size() == 11 && exampleIndex("chaser") == 1 && exampleIndex("nope") == -1);
  // Every example builds completely: nothing refused for want of a hole.
  const size_t expected[] = {26, 38, 27, 12, 11, 11, 12, 15, 11, 22, 6};
  for (size_t i = 0; i < examples().size(); ++i) {
    BoardModel m;
    examples()[i].build(m);
    if (m.parts().size() != expected[i]) std::printf("    %s has %zu parts\n", examples()[i].id, m.parts().size());
    CHECK(m.parts().size() == expected[i]);
    m.advance(100e-6, 500);
    CHECK(m.failedSteps() == 0);
    CHECK(m.batteryCurrent() < 0.2);  // nothing shorted
    CHECK(std::none_of(m.parts().begin(), m.parts().end(), [](const Part& p) { return p.burnt; }));
  }

  // Chaser: exactly one bar lit, the one the counter says, and it moves along.
  {
    BoardModel m;
    const Chaser c = buildChaser(m);
    int moves = 0, wrong = 0, last = -1;
    bool behind = false;
    for (int ms = 0; ms < 3000; ++ms) {
      m.advance(100e-6, 10);
      if (ms < 20) continue;
      const std::vector<double> bars = m.lights(c.bar);
      int lit = 0, which = -1;
      for (int i = 0; i < int(bars.size()); ++i)
        if (bars[i] > 2e-3) ++lit, which = i;
      if (lit != 1) ++wrong;
      // An output follows its chip's count one step late, so the bar may trail
      // the count for a single sample; never for two.
      const bool trailing = m.chipState(c.counter) != "count " + std::to_string(which);
      if (trailing && behind) ++wrong;
      behind = trailing;
      if (which != last) {
        if (last >= 0 && which != (last + 1) % 10) ++wrong;
        ++moves;
        last = which;
      }
    }
    std::printf("  chaser: the light moved %d times in 3 s\n", moves);
    CHECK(wrong == 0);
    CHECK(moves >= 14 && moves <= 22);  // about 6 Hz
  }

  // Binary counter: the four LEDs spell the chip's count.
  {
    BoardModel m;
    const BinaryCounter c = buildBinaryCounter(m);
    int wrong = 0, last = -1, changes = 0;
    bool behind = false;
    for (int ms = 0; ms < 4000; ++ms) {
      m.advance(100e-6, 10);
      if (ms < 20) continue;
      int shown = 0;
      for (int bit = 0; bit < 4; ++bit) shown |= (m.current(c.leds[bit]) > 2e-3) << bit;
      const bool trailing = m.chipState(c.counter) != "count " + std::to_string(shown);
      if (trailing && behind) ++wrong;  // as above: one sample late is the chip's output lag
      behind = trailing;
      if (shown != last) ++changes, last = shown;
    }
    std::printf("  binary counter: %d counts in 4 s, now %d\n", changes, last);
    CHECK(wrong == 0);
    CHECK(changes >= 9 && changes <= 14);  // about 3 Hz
  }

  // Dimmer: turning the knob toward the supply makes the LED brighter, and the output follows the wiper.
  {
    BoardModel m;
    const Dimmer d = buildDimmer(m);
    double previous = -1.0;
    for (double position : {0.7, 0.5, 0.3}) {
      m.setPosition(d.pot, position);
      m.advance(100e-6, 300);
      const double wiper = m.legVoltages(d.pot)[1], output = m.pinVoltages(d.amp)[0];
      CHECK_NEAR(wiper, 9.0 * (1.0 - position), 0.1);
      CHECK_NEAR(output, wiper, 0.05);
      CHECK(m.current(d.led) > previous);
      previous = m.current(d.led);
    }
    CHECK(previous > 0.008);
    // The LED's current is drawn from the battery, through the op-amp's supply pin.
    CHECK(m.batteryCurrent() > previous);
    CHECK(m.batteryCurrent() < previous + 0.003);  // plus only the potentiometer and the chip's own draw
  }
}

// The frequency of a recorded sound, from how often it crosses its own average going up.
static double pitchOf(const std::vector<float>& samples, double sampleRate) {
  if (samples.size() < 2) return 0.0;
  double mean = 0.0;
  for (float s : samples) mean += s;
  mean /= double(samples.size());
  int crossings = 0;
  for (size_t i = 1; i < samples.size(); ++i) crossings += samples[i - 1] < mean && samples[i] >= mean;
  return crossings * sampleRate / double(samples.size());
}

// A Micro 8 on a bench with a program. Pins: 5 = D0, 6 = D1, 7 = D2, 2 = D3, 3 = D4.
struct MicroBench {
  ChipBench b{8, 8, 4};
  Microcontroller* chip;
  std::unique_ptr<Simulator> sim;
  explicit MicroBench(const char* program) {
    chip = &b.c.add<Microcontroller>(Microcontroller::small(), b.pins, program);
    for (int pin : {5, 6, 7}) b.c.add<Resistor>(b.pins[pin - 1], kGround, 100e3);  // light loads
  }
  void run(double seconds) {
    if (!sim) sim = std::make_unique<Simulator>(b.c);
    for (int i = 0; i < int(std::lround(seconds / 1e-4)); ++i) CHECK(sim->step(1e-4));
  }
  double volts(int pin) const { return b.volts(*sim, pin); }
};

static void microcontrollerPrograms() {
  // Blink: 20 ms high, 30 ms low.
  {
    MicroBench m("function setup() pinMode(0, OUTPUT) end\n"
                 "function loop() digitalWrite(0, HIGH) delay(20) digitalWrite(0, LOW) delay(30) end");
    int high = 0, total = 0, edges = 0;
    bool last = false;
    m.run(0.001);
    for (int i = 0; i < 5000; ++i) {
      m.run(1e-4);
      const bool now = m.volts(5) > 4.5;
      high += now;
      ++total;
      edges += now && !last;
      last = now;
    }
    CHECK(m.chip->state() == "running");
    CHECK(edges >= 9 && edges <= 11);                    // ten periods in half a second
    CHECK_NEAR(double(high) / total, 0.4, 0.02);
  }
  // Reading: a digital input copied to an output, an analogue level printed, millis counting.
  {
    MicroBench m("pinMode(0, OUTPUT)\n"
                 "function loop()\n"
                 "  digitalWrite(0, digitalRead(3))\n"
                 "  level = analogRead(A2)\n"
                 "  if millis() >= 20 and not said then said = true print('level', level, millis()) end\n"
                 "end");
    VoltageSource& button = m.b.drive(2, true);          // D3
    m.b.c.add<VoltageSource>(m.b.pins[2], kGround, 3.0);  // D4, also A2: a third of the supply
    m.run(0.03);
    CHECK(m.volts(5) > 8.5);
    button.volts = 0.0;
    m.run(0.005);
    CHECK(m.volts(5) < 0.5);
    CHECK(m.chip->console()->size() == 1);
    if (!m.chip->console()->empty()) CHECK(m.chip->console()->front() == "level  341  20");
  }
  // Pull-up: a floating input reads high with it and low without.
  {
    MicroBench m("pinMode(3, INPUT_PULLUP) pinMode(0, OUTPUT) pinMode(1, OUTPUT)\n"
                 "function loop() digitalWrite(0, digitalRead(3)) digitalWrite(1, digitalRead(4)) end");
    m.run(0.01);
    CHECK(m.volts(2) > 8.0 && m.volts(5) > 8.5 && m.volts(6) < 0.5);
  }
  // analogWrite is a quarter-on square wave; tone is a square wave at the asked pitch.
  {
    MicroBench m("analogWrite(0, 64) tone(1, 250)");
    int high = 0, edges = 0;
    bool last = false;
    m.run(0.001);
    for (int i = 0; i < 2000; ++i) {
      m.run(1e-4);
      high += m.volts(5) > 4.5;
      const bool now = m.volts(6) > 4.5;
      edges += now && !last;
      last = now;
    }
    CHECK_NEAR(high / 2000.0, 0.25, 0.03);
    CHECK(edges >= 49 && edges <= 51);
    CHECK(m.chip->state() == "running");  // a program with no loop() idles; it does not end
  }
  // Mistakes are reported, with the line; the chip stops but the circuit carries on.
  {
    MicroBench syntax("function loop( digitalWrite(0, HIGH) end");
    syntax.run(0.002);
    CHECK(syntax.chip->state().rfind("error: ", 0) == 0);
    MicroBench runtime("function loop()\n  delay(1)\n  nothing.here = 1\nend");
    runtime.run(0.005);
    CHECK(runtime.chip->state().find("program\"]:3:") != std::string::npos);
    MicroBench badPin("digitalWrite(9, HIGH)");
    badPin.run(0.002);
    CHECK(badPin.chip->state().find("there is no pin 9") != std::string::npos);
    MicroBench files("print(io, os, require, load, dofile)");
    files.run(0.002);
    CHECK(files.chip->console()->front() == "nil  nil  nil  nil  nil");
  }
  // A program that never pauses cannot hang the bench, and still gets its work done bit by bit.
  {
    MicroBench m("pinMode(0, OUTPUT) n = 0\nwhile true do n = n + 1 digitalWrite(0, n % 20000 < 10000) end");
    int edges = 0;
    bool last = false;
    for (int i = 0; i < 2000; ++i) {
      m.run(1e-4);
      const bool now = m.volts(5) > 4.5;
      edges += now != last;
      last = now;
    }
    CHECK(m.chip->state() == "running" && edges >= 3);
    // Nor can one that eats memory: it is stopped with an error.
    MicroBench hog("t = {} while true do t[#t + 1] = string.rep('x', 100000) end");
    hog.run(0.1);
    CHECK(hog.chip->state().find("not enough memory") != std::string::npos);
  }
}

static void microcontrollerExtras() {
  // An interrupt counts the rising edges of a square wave from another pin, wired back in.
  {
    MicroBench m("count = 0\n"
                 "attachInterrupt(3, function() count = count + 1 end, RISING)\n"
                 "tone(0, 100)\n"
                 "function loop() delay(100) print(count) end");
    m.b.c.add<Resistor>(m.b.pins[5 - 1], m.b.pins[2 - 1], 100.0);  // D0 to D3
    m.run(0.305);
    CHECK(m.chip->state() == "running" && m.chip->console()->size() == 3);
    if (m.chip->console()->size() == 3) {
      const int n = std::atoi(m.chip->console()->back().c_str());
      CHECK(n >= 29 && n <= 31);
    }
    // A handler that never ends is stopped and reported.
    MicroBench stuck("attachInterrupt(3, function() while true do end end)\ntone(0, 100)");
    stuck.b.c.add<Resistor>(stuck.b.pins[5 - 1], stuck.b.pins[2 - 1], 100.0);
    stuck.run(0.05);
    CHECK(stuck.chip->state().find("ran too long") != std::string::npos);
  }
  // shiftOut drives a real 74HC595: data on D0, clock on D1, latch on D2.
  {
    MicroBench m("for pin = 0, 2 do pinMode(pin, OUTPUT) end\n"
                 "shiftOut(0, 1, MSBFIRST, 0xA5)\n"
                 "digitalWrite(2, HIGH) delay(1) digitalWrite(2, LOW)\n"
                 "print('sent')");
    std::vector<NodeId> reg;
    for (int i = 0; i < 16; ++i) reg.push_back(m.b.c.addNode());
    reg[16 - 1] = m.b.vcc;      // VCC
    reg[8 - 1] = kGround;       // GND
    reg[10 - 1] = m.b.vcc;      // SRCLR high: do not clear
    reg[13 - 1] = kGround;      // OE low: outputs on
    reg[14 - 1] = m.b.pins[5 - 1];  // SER   <- D0
    reg[11 - 1] = m.b.pins[6 - 1];  // SRCLK <- D1
    reg[12 - 1] = m.b.pins[7 - 1];  // RCLK  <- D2
    CHECK(makeChip(m.b.c, "74595", "", reg) != nullptr);
    for (int pin : {15, 1, 2, 3, 4, 5, 6, 7}) m.b.c.add<Resistor>(reg[size_t(pin) - 1], kGround, 100e3);
    m.run(0.01);
    unsigned shown = 0;
    const int outputs[8] = {15, 1, 2, 3, 4, 5, 6, 7};  // QA..QH
    for (int bit = 0; bit < 8; ++bit) shown |= unsigned(m.sim->voltage(reg[size_t(outputs[bit]) - 1]) > 4.5) << bit;
    CHECK(shown == 0xA5 && m.chip->console()->size() == 1);
  }
  // pulseIn measures a pulse the chip makes itself on another pin.
  {
    MicroBench m("analogWrite(0, 64)\nprint(pulseIn(3, HIGH))");
    m.b.c.add<Resistor>(m.b.pins[5 - 1], m.b.pins[2 - 1], 100.0);
    m.run(0.02);
    CHECK(m.chip->console()->size() == 1);
    if (!m.chip->console()->empty()) CHECK_NEAR(std::atof(m.chip->console()->front().c_str()), 0.25e6 / 490.0, 110.0);
  }
  // Serial: one chip sends a word down a wire, the other receives it.
  {
    Circuit c;
    const NodeId vcc = c.addNode(), line = c.addNode();
    c.add<VoltageSource>(vcc, kGround, 9.0);
    auto pinsWith = [&](int linePin) {
      std::vector<NodeId> pins;
      for (int i = 0; i < 8; ++i) pins.push_back(c.addNode());
      pins[8 - 1] = vcc;
      pins[4 - 1] = kGround;
      pins[size_t(linePin) - 1] = line;
      return pins;
    };
    c.add<Microcontroller>(Microcontroller::small(), pinsWith(5), "delay(5) serialWrite(0, 'Hi!') serialWrite(0, 200)");
    Microcontroller& listener = c.add<Microcontroller>(
        Microcontroller::small(), pinsWith(6),
        "function loop()\n  if serialAvailable(1) > 0 then print(serialRead(1)) end\n  delay(1)\nend");
    Simulator sim(c);
    for (int i = 0; i < 600; ++i) CHECK(sim.step(1e-4));
    const std::vector<std::string> expected = {"72", "105", "33", "200"};
    CHECK(*listener.console() == expected);
  }
}

static void boardFixes() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  // A counter keeps its count when something else on the board changes.
  {
    BoardModel m;
    const Counter counter = buildCounter(m);
    m.advance(100e-6, 30000);
    const std::string before = m.chipState(counter.counter);
    CHECK(before.find("count 0") == std::string::npos);
    const int extra = m.place(PartKind::Resistor, H('a', 25), H('a', 29), 1e3);  // an edit somewhere else
    CHECK(extra > 0);
    m.advance(100e-6, 5);
    CHECK(m.chipState(counter.counter) == before);
    // A microcontroller keeps running too, but restarts when its own program changes.
    const WaterAlarm alarm = buildWaterAlarm(m);
    m.advance(100e-6, 3000);
    const size_t printed = m.chipConsole(alarm.micro).size();
    CHECK(printed >= 1);
    m.place(PartKind::Resistor, H('h', 25), H('h', 29), 1e3);
    m.advance(100e-6, 20000);
    CHECK(m.chipConsole(alarm.micro).size() > printed);  // the old lines are still there, with new ones after
    m.setCode(alarm.micro, "print('new')");
    m.advance(100e-6, 20);
    CHECK(m.chipConsole(alarm.micro) == std::vector<std::string>{"new"});
  }
  // The holes under a display's body are taken; an ordinary chip covers none.
  {
    BoardModel m;
    const auto ends = m.chipEnds("7SEG_RED", H('a', 10));
    CHECK(ends.has_value() && m.place("7SEG_RED", ends->first, ends->second) > 0);
    CHECK(!m.isFree(H('e', 11)) && !m.isFree(H('f', 12)) && !m.isFree(H('d', 10)));
    CHECK(m.isFree(H('b', 11)) && m.isFree(H('h', 11)) && m.isFree(H('e', 16)));
    CHECK(m.place(PartKind::Resistor, H('e', 11), H('e', 20), 1e3) < 0);
    // Nor can a display be put down on top of something.
    BoardModel other;
    CHECK(other.place(PartKind::Resistor, H('e', 11), H('e', 20), 1e3) > 0);
    CHECK(!other.canPlace("7SEG_RED", ends->first, ends->second));
    CHECK(other.place("NE555", H('f', 2), H('e', 2)) > 0 && other.isFree(H('d', 3)) && other.isFree(H('g', 3)));
  }
  // Schmitt inputs: an inverter's output changes only once the input has passed the far threshold.
  {
    ChipBench b(14, 14, 7);
    VoltageSource& in = b.drive(1, false);
    makeChip(b.c, "gates", "schmitt-not 1>2", b.pins);
    b.c.add<Resistor>(b.pins[1], kGround, 100e3);
    Simulator sim(b.c);
    auto out = [&](double volts) {
      in.volts = volts;
      settle(sim);
      return b.volts(sim, 2) > 4.5;
    };
    CHECK(out(0.0) && out(4.7) && !out(5.6) && !out(4.3) && !out(3.8) && out(3.4) && out(4.7));
    Catalog cat;
    CHECK(cat.find("74HC14")->chipSpec.rfind("schmitt-not", 0) == 0 && cat.find("CD4093")->chipSpec.rfind("schmitt-nand", 0) == 0);
  }
  // A transistor's legs can be put in another order, and the order is saved.
  {
    BoardModel m;
    const int q = m.place("2N3904", H('c', 10), H('c', 12));
    CHECK(q > 0);
    const std::string original = m.pinoutOf(*m.find(q));
    CHECK(original.size() == 3 && saveBoard(m).find("pinout=") == std::string::npos);
    std::vector<std::string> seen{original};
    for (int i = 0; i < 5; ++i) {
      m.cyclePinout(q);
      seen.push_back(m.pinoutOf(*m.find(q)));
    }
    std::sort(seen.begin(), seen.end());
    CHECK(std::unique(seen.begin(), seen.end()) == seen.end());  // all six orders, each once
    m.cyclePinout(q);
    CHECK(m.pinoutOf(*m.find(q)) == original);
    m.setPinout(q, "BCE");
    m.setPinout(q, "XYZ");  // not its letters: ignored
    BoardModel again;
    CHECK(loadBoard(again, saveBoard(m)).ok && again.pinoutOf(again.parts().front()) == "BCE");
  }
  // Probes: the voltage at a hole, recorded every step.
  {
    BoardModel m;
    m.place(PartKind::Resistor, P(Rail::TopPlus, 5), H('b', 5), 10e3);
    m.place(PartKind::Resistor, H('d', 5), H('d', 9), 10e3);
    m.place(PartKind::Wire, H('a', 9), P(Rail::BottomMinus, 9));
    m.setProbe(0, H('c', 5));
    m.setProbe(1, H('h', 20));
    m.advance(100e-6, 50);
    CHECK(m.holeVoltage(H('e', 5)).has_value() && !m.holeVoltage(H('h', 20)).has_value());
    CHECK_NEAR(*m.holeVoltage(H('a', 5)), 4.5, 0.01);
    CHECK(m.probeTrace(0).size() == 50 && m.probeTrace(1).size() == 50);
    CHECK_NEAR(m.probeTrace(0).back(), 4.5, 0.01);
    CHECK(m.probeTrace(1).back() == 0.0f);
    m.setProbe(0, std::nullopt);
    CHECK(m.probeTrace(0).empty() && !m.probe(0));
  }
}

static void editingConveniences() {
  // Values as typed on a bench.
  auto near = [](std::optional<double> got, double want) { return got && std::fabs(*got - want) <= 1e-9 * want; };
  CHECK(near(parseValue("470", PartKind::Resistor), 470));
  CHECK(near(parseValue("4.7k", PartKind::Resistor), 4700));
  CHECK(near(parseValue("4k7", PartKind::Resistor), 4700));
  CHECK(near(parseValue("2R2", PartKind::Resistor), 2.2));
  CHECK(near(parseValue("1M", PartKind::Resistor), 1e6));
  CHECK(near(parseValue("1m", PartKind::Resistor), 1e6));
  CHECK(near(parseValue("10 kohm", PartKind::Resistor), 10e3));
  CHECK(near(parseValue("100n", PartKind::Capacitor), 100e-9));
  CHECK(near(parseValue("22 uF", PartKind::Capacitor), 22e-6));
  CHECK(near(parseValue("47", PartKind::Capacitor), 47e-6));
  CHECK(near(parseValue("4n7", PartKind::Capacitor), 4.7e-9));
  CHECK(!parseValue("", PartKind::Resistor));
  CHECK(!parseValue("abc", PartKind::Resistor));
  CHECK(!parseValue("0", PartKind::Resistor));
  CHECK(!parseValue("1.2.3", PartKind::Resistor));

  // Wires: red to plus, black to minus, anything else a colour of its own; the colour is saved.
  BoardModel b(30);
  using Rail = Breadboard::Rail;
  const int plus = b.place(PartKind::Wire, HoleRef::power(Rail::TopPlus, 3), HoleRef::strip('a', 3));
  const int minus = b.place(PartKind::Wire, HoleRef::strip('j', 9), HoleRef::power(Rail::BottomMinus, 9));
  const int free1 = b.place(PartKind::Wire, HoleRef::strip('b', 3), HoleRef::strip('b', 12));
  const int free2 = b.place(PartKind::Wire, HoleRef::strip('c', 4), HoleRef::strip('c', 13));
  CHECK(b.find(plus)->color == 0);
  CHECK(b.find(minus)->color == 1);
  CHECK(b.find(free1)->color >= 2 && b.find(free2)->color >= 2 && b.find(free1)->color != b.find(free2)->color);
  b.setColor(free1, 5);
  b.setColor(free2, -1);  // wraps round to the last colour
  CHECK(b.find(free2)->color == kWireColors - 1);
  const std::string saved = saveBoard(b);
  BoardModel again(30);
  CHECK(loadBoard(again, saved).placed == 4);
  CHECK(saveBoard(again) == saved);
  CHECK(again.parts()[2].color == 5);

  // The revision counts edits, not switch flips or knob turns.
  const unsigned before = b.revision();
  const int r = b.place(PartKind::Resistor, HoleRef::strip('d', 3), HoleRef::strip('d', 8));
  CHECK(b.revision() > before);
  const int sw = b.place("Switch", HoleRef::strip('e', 20), HoleRef::strip('f', 20));
  CHECK(sw >= 0);
  const unsigned settled = b.revision();
  b.setClosed(sw, true);
  CHECK(b.revision() == settled);
  b.setValue(r, 1000);
  CHECK(b.revision() > settled);

  // Which holes the board joins.
  CHECK(b.geometry().connected(HoleRef::strip('c', 7)).size() == 5);
  CHECK(b.geometry().connected(HoleRef::strip('h', 7)).front() == HoleRef::strip('f', 7));
  CHECK(b.geometry().connected(HoleRef::power(Rail::TopPlus, 4)).size() > 5);
  CHECK(b.geometry().strips().size() == 4 + 2 * 30);
}

static void relayAndMotor() {
  // The relay alone: it pulls in at 5 V and lets go at 2 V, and the contact changes over.
  Circuit c;
  const NodeId coil = c.addNode(), common = c.addNode(), no = c.addNode(), nc = c.addNode();
  VoltageSource& drive = c.add<VoltageSource>(coil, kGround, 0.0);
  c.add<VoltageSource>(common, kGround, 9.0);
  c.add<Resistor>(no, kGround, 1e3);
  c.add<Resistor>(nc, kGround, 1e3);
  Relay& relay = c.add<Relay>(coil, kGround, common, no, nc);
  Simulator sim(c);
  auto at = [&](double volts) {
    drive.volts = volts;
    settle(sim);
    return relay.energised();
  };
  CHECK(!at(0.0) && sim.voltage(nc) > 8.9 && sim.voltage(no) < 0.1);
  CHECK(!at(4.5) && at(5.5) && sim.voltage(no) > 8.9 && sim.voltage(nc) < 0.1);
  CHECK(at(3.0) && !at(1.5) && at(-6.0));
  CHECK_NEAR(relay.current(sim.solution()), -6.0 / Relay::kCoilOhms, 1e-6);

  // On the board: the button runs the motor through the relay and puts the LED out.
  BoardModel m;
  const RelayDemo demo = buildRelayDemo(m);
  CHECK(demo.relay > 0 && demo.button > 0 && demo.motor > 0 && demo.led > 0);
  m.advance(100e-6, 50);
  CHECK(std::fabs(m.voltage(demo.motor)) < 0.01 && m.current(demo.led) > 5e-3);
  CHECK(m.chipState(demo.relay).rfind("released", 0) == 0);
  m.setClosed(demo.button, true);
  m.advance(100e-6, 50);
  CHECK(std::fabs(m.voltage(demo.motor)) > 7.0 && m.current(demo.led) < 1e-4);
  CHECK(m.chipState(demo.relay).rfind("pulled in", 0) == 0);
  m.setClosed(demo.button, false);
  m.advance(100e-6, 50);
  CHECK(std::fabs(m.voltage(demo.motor)) < 0.01 && m.failedSteps() == 0);
  BoardModel again;
  CHECK(loadBoard(again, saveBoard(m)).ok && saveBoard(again) == saveBoard(m));
}

static void microcontrollerOnTheBoard() {
  Catalog cat;
  const CatalogEntry* water = cat.find("Water sensor");
  CHECK(water && cat.find("Micro 8") && cat.find("Micro 28"));
  CHECK_NEAR(water->sensorOhms(0.0), 10e6, 1.0);
  CHECK_NEAR(water->sensorOhms(1.0), 10e3, 1e-3);
  CHECK(water->sensorReading(0.0) == "dry" && water->sensorReading(0.6) == "wet 60 %");

  // The alarm: dry, the LED flashes briefly once a second and the buzzer is quiet.
  BoardModel m;
  const WaterAlarm alarm = buildWaterAlarm(m);
  CHECK(alarm.micro > 0 && alarm.sensor > 0 && alarm.led > 0 && alarm.buzzer > 0);
  auto watch = [&](double seconds, double& ledOn, double& buzzerOn) {
    int led = 0, buzz = 0, n = 0;
    for (double t = 0; t < seconds; t += 1e-3, ++n) {
      m.advance(100e-6, 10);
      led += m.current(alarm.led) > 1e-3;
      buzz += std::fabs(m.voltage(alarm.buzzer)) > 3.0;
    }
    ledOn = double(led) / n;
    buzzerOn = double(buzz) / n;
  };
  double led = 0, buzzer = 0;
  watch(2.0, led, buzzer);
  CHECK(m.chipState(alarm.micro) == "running");
  CHECK_NEAR(led, 0.06, 0.02);
  CHECK(buzzer == 0.0 && !m.chipConsole(alarm.micro).empty());
  // Wet: both go on and off together, half the time.
  m.setPosition(alarm.sensor, 0.7);
  m.advance(100e-6, 12000);
  watch(1.2, led, buzzer);
  CHECK_NEAR(led, 0.5, 0.06);
  CHECK_NEAR(buzzer, 0.5, 0.06);
  CHECK(m.hasSounders() && m.failedSteps() == 0);

  // The program is saved with the board and runs again after loading.
  const std::string saved = saveBoard(m);
  CHECK(saved.find("code=") != std::string::npos && saved.find('\n', saved.find("code=")) != std::string::npos);
  BoardModel again;
  CHECK(loadBoard(again, saved).ok && saveBoard(again) == saved);
  const Part* chip = nullptr;
  for (const Part& p : again.parts())
    if (p.model == "Micro 8") chip = &p;
  CHECK(chip && chip->code == kWaterAlarmProgram);

  // A new program replaces the old one and starts at once; a broken one says what is wrong.
  m.setCode(alarm.micro, "pinMode(0, OUTPUT) digitalWrite(0, HIGH) print('hello')");
  m.advance(100e-6, 50);
  CHECK(m.current(alarm.led) > 5e-3 && m.chipConsole(alarm.micro) == std::vector<std::string>{"hello"});
  m.setCode(alarm.micro, "this is not a program");
  m.advance(100e-6, 50);
  CHECK(m.chipState(alarm.micro).rfind("error: ", 0) == 0 && m.current(alarm.led) < 1e-4);

  // The 28-pin chip: an output at each end, an analogue pin read, both grounds joined inside.
  BoardModel big;
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  const auto ends = big.chipEnds("Micro 28", H('f', 3));
  CHECK(ends.has_value());
  const int mc = big.place("Micro 28", ends->first, ends->second);  // pins 1-14 on f3-f16, 28-15 on e3-e16
  CHECK(mc > 0);
  big.place(PartKind::Wire, H('j', 9), P(Rail::BottomPlus, 9));    // 7 VCC
  big.place(PartKind::Wire, H('j', 10), P(Rail::BottomMinus, 10)); // 8 GND
  big.place(PartKind::Wire, P(Rail::TopPlus, 29), P(Rail::BottomPlus, 29));
  big.place(PartKind::Wire, H('a', 3), P(Rail::TopPlus, 3));       // 28 A5 at the supply
  big.setCode(mc, "pinMode(13, OUTPUT) pinMode(0, OUTPUT) digitalWrite(13, analogRead(A5) > 1000) digitalWrite(0, analogRead(A0) > 1000)");
  big.advance(100e-6, 50);
  const std::vector<double> pins = big.pinVoltages(mc);
  CHECK(pins.size() == 28 && big.chipState(mc) == "running");
  CHECK(pins[19 - 1] > 8.5 && pins[2 - 1] < 0.5);  // D13 high, D0 low
  CHECK(pins[20 - 1] > 8.5 && pins[22 - 1] < 0.1); // AVCC and the second ground follow the first
}

static void soundAndSensors() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  Catalog cat;

  // Sensor laws.
  const CatalogEntry* ldr = cat.find("LDR");
  const CatalogEntry* ntc = cat.find("Thermistor");
  CHECK(ldr && ntc && cat.find("Push button")->momentary && !cat.find("Switch")->momentary);
  CHECK_NEAR(ldr->sensorOhms(0.0), 1e6, 1.0);
  CHECK_NEAR(ldr->sensorOhms(1.0), 1e3, 1e-6);
  CHECK(ldr->sensorOhms(0.3) > ldr->sensorOhms(0.6));
  CHECK_NEAR(ntc->sensorOhms(35.0 / 110.0), 10e3, 1.0);  // 25 C
  CHECK(ntc->sensorOhms(0.9) < 1500.0 && ntc->sensorOhms(0.0) > 40e3);
  CHECK(ldr->sensorReading(0.7) == "light 70 %" && ntc->sensorReading(35.0 / 110.0) == "25 C");

  // A light sensor as the top half of a divider: more light, more voltage across the resistor below.
  {
    BoardModel m;
    const int sensor = m.place("LDR", P(Rail::TopPlus, 5), H('b', 5));
    const int lower = m.place(PartKind::Resistor, H('d', 5), H('d', 9), 10e3);
    m.place(PartKind::Wire, H('a', 9), P(Rail::BottomMinus, 9));
    CHECK(sensor > 0 && lower > 0);
    double previous = -1.0;
    for (double light : {0.1, 0.5, 0.9}) {
      m.setPosition(sensor, light);
      m.advance(100e-6, 20);
      CHECK_NEAR(m.voltage(lower), 9.0 * 10e3 / (10e3 + ldr->sensorOhms(light) + BoardModel::kBatteryOhms), 0.01);
      CHECK(m.voltage(lower) > previous);
      previous = m.voltage(lower);
    }
    // Its level survives a save and load.
    BoardModel again;
    CHECK(loadBoard(again, saveBoard(m)).ok && saveBoard(again) == saveBoard(m));
    CHECK(saveBoard(m).find("position=0.9") != std::string::npos);
  }

  // A buzzer across the battery makes its 2 kHz tone; pulled out, the board is silent.
  {
    BoardModel m;
    CHECK(!m.hasSounders());
    m.place(PartKind::Wire, P(Rail::TopPlus, 5), H('a', 5));
    const int buzzer = m.place("Buzzer", H('c', 5), H('c', 8));
    m.place(PartKind::Wire, H('a', 8), P(Rail::BottomMinus, 8));
    CHECK(buzzer > 0 && m.hasSounders());
    m.advance(100e-6, 5000);
    CHECK(m.sound().size() == 5000);
    CHECK_NEAR(pitchOf(m.sound(), 10000.0), 2000.0, 20.0);
    CHECK_NEAR(m.current(buzzer), 9.0 / 301.5, 1e-3);
    m.sound().clear();
    m.remove(buzzer);
    m.advance(100e-6, 100);
    CHECK(m.sound().empty());
  }

  // The tone example: silent until the button is held, then a pitch that rises with the light.
  {
    BoardModel m;
    const Theremin t = buildTheremin(m);
    CHECK(t.timer > 0 && t.sensor > 0 && t.button > 0 && t.speaker > 0);
    m.advance(100e-6, 3000);
    double loudest = 0.0;
    for (float s : m.sound()) loudest = std::max(loudest, double(std::fabs(s)));
    CHECK(loudest < 0.01);  // button up: nothing reaches the speaker

    m.setClosed(t.button, true);
    double previous = 0.0;
    for (double light : {0.45, 0.6, 0.75}) {
      m.setPosition(t.sensor, light);
      m.advance(100e-6, 2000);  // let it settle at the new pitch
      m.sound().clear();
      m.advance(100e-6, 10000);  // one second
      const double pitch = pitchOf(m.sound(), 10000.0);
      const double formula = 1.44 / ((1e3 + 2.0 * ldr->sensorOhms(light)) * 100e-9);
      std::printf("  tone at light %.0f %%: %.0f Hz (formula %.0f Hz)\n", light * 100, pitch, formula);
      CHECK(pitch > previous);                       // brighter is higher
      CHECK(pitch > 0.6 * formula && pitch < 1.4 * formula);
      previous = pitch;
    }
    CHECK(m.failedSteps() == 0);
  }
}

static void saveAndLoad() {
  HoleRef h;
  CHECK(holeFromText("c12", h) && h == HoleRef::strip('c', 12));
  CHECK(holeFromText("B-29", h) && h == HoleRef::power(Breadboard::Rail::BottomMinus, 29));
  CHECK(holeToText(HoleRef::power(Breadboard::Rail::TopPlus, 5)) == "T+5");
  CHECK(!holeFromText("c", h) && !holeFromText("T+x", h));

  BoardModel a;
  const Blinker blinker = buildBlinker(a);
  const int pot = a.place("Potentiometer", HoleRef::strip('h', 24), HoleRef::strip('h', 26));
  a.setPosition(pot, 0.35);
  a.setValue(pot, 22e3);
  const int sw = a.place(PartKind::Switch, HoleRef::strip('g', 2), HoleRef::strip('g', 5));
  a.setClosed(sw, true);
  const std::string text = saveBoard(a);

  BoardModel b;
  buildSwitchDemo(b);  // whatever was there is replaced
  const LoadResult r = loadBoard(b, text);
  CHECK(r.ok && r.skipped == 0 && r.placed == int(a.parts().size()));
  CHECK(saveBoard(b) == text);  // nothing lost in the round trip
  CHECK(b.parts().size() == a.parts().size());

  // The loaded board behaves like the original.
  int flashes = 0;
  bool on = false;
  int led = -1;
  for (const Part& p : b.parts())
    if (p.model == "LED_RED") led = p.id;
  for (int ms = 0; ms < 2000; ++ms) {
    b.advance(100e-6, 10);
    const bool now = b.current(led) > 5e-3;
    flashes += now && !on;
    on = now;
  }
  CHECK(flashes >= 2);
  (void)blinker;

  // Bad input is refused or skipped, never half-applied silently.
  BoardModel c;
  CHECK(!loadBoard(c, "hello world\n").ok);
  const LoadResult partial = loadBoard(c, "breadsim-board 1\nwire a=T+5 b=a5\npart model=NoSuchPart a=c1 b=c5\nwire a=zz b=a5\npart model=Resistor a=T+5 b=b9\n");
  CHECK(partial.ok && partial.placed == 1 && partial.skipped == 3);
}

// ---- bodies, and the parts an Arduino is usually wired to -------------------

static void bodiesDoNotOverlap() {
  const auto H = HoleRef::strip;
  // No example has one part inside another.
  for (const Example& example : examples()) {
    BoardModel m;
    example.build(m);
    for (const auto& [one, other] : m.overlaps())
      std::printf("    %s: %s overlaps %s\n", example.id, m.find(one)->model.c_str(), m.find(other)->model.c_str());
    CHECK(m.overlaps().empty());
  }

  BoardModel m;
  const int led = m.place("LED_RED", H('d', 10), H('d', 11));
  CHECK(led > 0);
  // A resistor laid across the LED: its holes are free, but its body would pass through the LED.
  CHECK(m.isFree(H('d', 8)) && m.isFree(H('d', 13)));
  CHECK(!m.canPlace(PartKind::Resistor, H('d', 8), H('d', 13)));
  CHECK(m.place(PartKind::Resistor, H('d', 8), H('d', 13)) == -1 && m.parts().size() == 1);
  CHECK(m.canPlace(PartKind::Wire, H('d', 8), H('d', 13)));  // a jumper wire bends over anything
  CHECK(m.place(PartKind::Wire, H('d', 8), H('d', 13)) > 0);
  // Dense but real: resistors in neighbouring columns, an LED diagonally next to another.
  const int r1 = m.place(PartKind::Resistor, H('b', 8), H('b', 13));
  const int r2 = m.place(PartKind::Resistor, H('a', 8), H('a', 13));
  CHECK(r1 > 0 && r2 > 0);
  CHECK(m.place(PartKind::Resistor, H('e', 3), H('f', 3)) > 0 && m.place(PartKind::Resistor, H('e', 4), H('f', 4)) > 0);
  CHECK(!m.canPlace("LED_GREEN", H('c', 10), H('c', 11)));  // side by side, a hole apart: the lenses would merge
  CHECK(m.canPlace("LED_GREEN", H('c', 11), H('c', 12)));   // one row along as well: they fit
  // Round a chip: parts sit right up against it, but not on it.
  CHECK(m.place("NE555", H('f', 20), H('e', 20)) > 0);
  CHECK(!m.canPlace("Buzzer", H('e', 19), H('f', 19)));  // the can would overhang the chip
  CHECK(m.canPlace("Buzzer", H('e', 17), H('f', 17)));
  CHECK(m.place(PartKind::Resistor, H('d', 19), H('d', 24)) > 0);  // alongside it
  CHECK(m.place(PartKind::Resistor, H('d', 25), H('g', 25)) > 0);  // across the gap, just past its end
  CHECK(m.place("74HC00", H('f', 26), H('e', 26)) == -1);          // through that resistor
  CHECK(m.overlaps().empty());

  // Moving follows the same rule; a part is never in its own way.
  CHECK(!m.canMove(r1, H('d', 8), H('d', 13)) && !m.move(r1, H('d', 8), H('d', 13)));
  CHECK(m.canMove(r1, H('b', 9), H('b', 14)) && m.move(r1, H('b', 9), H('b', 14)));
  CHECK(m.canMove(led, H('d', 10), H('d', 12)));
  CHECK(!m.bodyOf(*m.find(led)).empty() && m.bodyOf(*m.find(m.parts()[1].id)).empty());  // LED has a body, the wire none

  // A board saved before bodies counted still loads whole, and says what overlaps.
  BoardModel old;
  const LoadResult loaded = loadBoard(old, "breadsim-board 1\npart model=LED_RED a=d10 b=d11\npart model=Resistor a=d8 b=d13 value=470\n");
  CHECK(loaded.ok && loaded.placed == 2 && loaded.skipped == 0);
  CHECK(old.overlaps().size() == 1);
  CHECK(!old.canPlace(PartKind::Resistor, H('d', 9), H('d', 12)));  // the rule is back in force afterwards
}

static void regulatorHoldsFiveVolts() {
  // On its own: 9 V in, a 10 ohm load.
  Circuit c;
  const NodeId in = c.addNode(), out = c.addNode();
  VoltageSource& supply = c.add<VoltageSource>(in, kGround, 9.0);
  Regulator& reg = c.add<Regulator>(in, out, kGround, Regulator::Model{});
  Resistor& load = c.add<Resistor>(out, kGround, 10.0);
  Simulator sim(c);
  auto run = [&] { for (int i = 0; i < 5; ++i) CHECK(sim.step(1e-4)); };
  run();
  CHECK_NEAR(sim.voltage(out), 4.9, 0.02);  // half an amp through 0.2 ohm
  CHECK_NEAR(load.current(sim.solution()), 0.49, 0.005);
  CHECK_NEAR(-supply.current(sim.solution()), 0.49 + 9.0 / 2000.0, 0.005);  // what it delivers, and a few mA for itself
  CHECK(reg.mode() == Regulator::Mode::Regulating);
  load.ohms = 1e3;
  run();
  CHECK_NEAR(sim.voltage(out), 5.0, 0.005);
  // Too little in: the output is two volts below the input.
  supply.volts = 6.0;
  run();
  CHECK_NEAR(sim.voltage(out), 4.0, 0.01);
  CHECK(reg.mode() == Regulator::Mode::Dropout);
  supply.volts = 1.0;
  run();
  CHECK_NEAR(sim.voltage(out), 0.0, 0.01);
  // Held up from outside, it takes nothing in.
  supply.volts = 9.0;
  const NodeId other = c.addNode();
  c.add<VoltageSource>(other, kGround, 6.0);
  c.add<Resistor>(other, out, 1.0);
  run();
  CHECK(sim.voltage(out) > 5.9 && std::fabs(reg.current(sim.solution())) < 1e-6);

  // The 7805 on the board: IN, GND, OUT, lighting an LED from 5 V.
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  BoardModel m;
  const int part = m.place("7805", H('c', 10), H('c', 12));
  CHECK(part > 0 && m.find(part)->pins.size() == 3);
  m.place(PartKind::Wire, P(Rail::TopPlus, 10), H('a', 10));
  m.place(PartKind::Wire, H('e', 11), P(Rail::BottomMinus, 11));
  m.place(PartKind::Resistor, H('e', 12), H('f', 12), 330.0);
  const int led = m.place("LED_RED", H('g', 12), H('g', 14));
  m.place(PartKind::Wire, H('j', 14), P(Rail::BottomMinus, 14));
  m.advance(100e-6, 50);
  CHECK_NEAR(m.pinVoltages(part)[2], 5.0, 0.02);
  CHECK(m.chipState(part).rfind("regulating: 5.0", 0) == 0);
  CHECK_NEAR(m.current(led), (5.0 - 1.9) / 330.0, 1.5e-3);
  CHECK(m.failedSteps() == 0);
}

namespace {
// A Nano on rows 2-16 fed 9 V at VIN. Column c, rows 2-16: VIN GND RST 5V A7 A6 A5 A4 A3 A2 A1 A0 AREF 3V3 D13.
// Column g, rows 2-16: TX1 RX0 RST GND D2 D3 D4 D5 D6 D7 D8 D9 D10 D11 D12.
struct NanoBoard {
  BoardModel m;
  int nano = -1;
  explicit NanoBoard(const char* program, bool fromBattery = true) {
    using Rail = Breadboard::Rail;
    nano = m.place("Nano", HoleRef::strip('g', 2), HoleRef::strip('c', 2));
    m.setCode(nano, program);
    if (fromBattery) m.place(PartKind::Wire, HoleRef::power(Rail::TopPlus, 2), HoleRef::strip('a', 2));
    m.place(PartKind::Wire, HoleRef::strip('j', 5), HoleRef::power(Rail::BottomMinus, 5));
  }
  void run(double seconds) { m.advance(100e-6, int(std::lround(seconds / 100e-6))); }
  double pin(int number) const { return m.pinVoltages(nano)[size_t(number) - 1]; }
  std::string printed() const {
    const std::vector<std::string> lines = m.chipConsole(nano);
    return lines.empty() ? "" : lines.back();
  }
};
constexpr int kNano5V = 27, kNano3V3 = 17, kNanoD13 = 16, kNanoD2 = 5, kNanoVin = 30;
}  // namespace

static void arduinoNano() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  Catalog cat;
  const CatalogEntry* e = cat.find("Nano");
  CHECK(e && e->pinCount == 30 && e->pinNames[0] == "TX1" && e->pinNames[14] == "D12" && e->pinNames[15] == "D13");
  CHECK(e && e->pinNames[18] == "A0" && e->pinNames[26] == "5V" && e->pinNames[29] == "VIN" && e->dipBottom == 'g' && e->dipTop == 'c');

  // From the battery: 5 V logic, a 3.3 V pin, and the 5V pin feeding an LED and a potentiometer.
  NanoBoard b("pinMode(13, OUTPUT) pinMode(2, OUTPUT) digitalWrite(13, HIGH)\n"
              "function loop() print(analogRead(A0)) delay(5) end");
  CHECK(b.nano > 0 && b.m.find(b.nano)->pins.size() == 30);
  CHECK(!b.m.isFree(H('e', 9)) && b.m.isFree(H('b', 9)) && b.m.isFree(H('h', 9)));  // it covers the holes under it
  b.m.place(PartKind::Wire, H('b', 5), H('b', 20));  // from the 5V pin
  b.m.place(PartKind::Resistor, H('c', 20), H('c', 25), 330.0);
  const int led = b.m.place("LED_GREEN", H('a', 25), P(Rail::TopMinus, 25));
  b.m.place(PartKind::Wire, P(Rail::TopMinus, 28), P(Rail::BottomMinus, 28));
  const int pot = b.m.place("Potentiometer", H('h', 19), H('h', 21));
  b.m.place(PartKind::Wire, H('j', 19), P(Rail::BottomMinus, 19));
  b.m.place(PartKind::Wire, H('a', 5), H('i', 21));
  b.m.place(PartKind::Wire, H('i', 20), H('b', 13));  // wiper to A0
  b.m.setPosition(pot, 0.3);
  b.run(0.05);
  CHECK(b.m.chipState(b.nano) == "running" && b.m.failedSteps() == 0);
  CHECK_NEAR(b.pin(kNanoVin), 9.0, 0.1);
  CHECK_NEAR(b.pin(kNano5V), 5.0, 0.02);
  CHECK_NEAR(b.pin(kNano3V3), 3.3, 0.02);
  CHECK_NEAR(b.pin(kNanoD13), b.pin(kNano5V), 0.01);  // a high output is 5 V, not the battery's 9
  CHECK(b.pin(kNanoD2) < 0.01);
  CHECK(b.m.current(led) > 5e-3);
  CHECK_NEAR(std::atof(b.printed().c_str()), 0.3 * 1023.0, 2.0);  // analogRead is relative to 5 V
  CHECK(b.m.batteryCurrent() > 0.01 && b.m.batteryCurrent() < 0.05);

  // Without VIN, fed at the 5V pin from a 7805: it runs from that.
  NanoBoard fed("pinMode(13, OUTPUT) digitalWrite(13, HIGH) print('hello')", false);
  fed.run(0.01);
  CHECK(fed.m.chipState(fed.nano) == "no power");
  const int reg = fed.m.place("7805", H('b', 20), H('b', 22));  // IN GND OUT
  fed.m.place(PartKind::Wire, P(Rail::TopPlus, 20), H('a', 20));
  fed.m.place(PartKind::Wire, H('a', 21), H('a', 3));  // GND
  fed.m.place(PartKind::Wire, H('a', 22), H('a', 5));  // OUT to the 5V pin
  fed.run(0.02);
  CHECK(reg > 0 && fed.m.chipState(fed.nano) == "running" && fed.printed() == "hello");
  CHECK_NEAR(fed.pin(kNano5V), 5.0, 0.02);
  CHECK_NEAR(fed.pin(kNanoD13), 5.0, 0.02);
  CHECK_NEAR(fed.pin(kNano3V3), 3.3, 0.02);
  CHECK(fed.pin(kNanoVin) < 0.5 && fed.m.failedSteps() == 0);
}

static int servoAngle(const BoardModel& m, int servo) {
  int angle = -1;
  std::sscanf(m.chipState(servo).c_str(), "horn at %d deg", &angle);
  return angle;
}

static void servoFollowsItsPulse() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  // The program steps through angles a degree apart: a 0.1 ms step is 18 degrees of pulse, so this
  // only works because the last step of the pulse is partly high and the servo measures its area.
  NanoBoard b("servoWrite(9, 90) delay(200)\nangle = 37\nfunction loop() servoWrite(9, angle) delay(300) angle = angle + 1 end");
  const int servo = b.m.place("Servo SG90", H('h', 24), H('h', 26));  // GND, V+, signal
  CHECK(servo > 0);
  b.m.place(PartKind::Wire, H('j', 24), P(Rail::BottomMinus, 25));
  b.m.place(PartKind::Wire, H('a', 5), H('i', 25));
  b.m.place(PartKind::Wire, H('h', 13), H('i', 26));
  b.run(0.15);
  CHECK(servoAngle(b.m, servo) == 90);
  const double idle = b.m.batteryCurrent();
  CHECK(idle > 0.008 && idle < 0.03);  // the Nano and a resting servo: a few milliamps each
  b.run(0.1);  // 50 ms after the new angle was asked for, less the wait for the next pulse: 18 to 30 degrees gone
  const double moving = b.m.batteryCurrent();
  CHECK(servoAngle(b.m, servo) <= 73 && servoAngle(b.m, servo) >= 59);
  CHECK(moving > idle + 0.08 && moving < idle + 0.25);
  b.run(0.2);
  CHECK(servoAngle(b.m, servo) == 37);
  CHECK_NEAR(b.m.batteryCurrent(), idle, 0.002);
  for (int expected = 38; expected <= 41; ++expected) {
    b.run(0.3);
    CHECK(servoAngle(b.m, servo) == expected);
  }
  CHECK(b.m.failedSteps() == 0);

  // Pulse widths directly: 1 ms is 0 degrees, 2 ms is 180, 1333 us is 60. Speed: 60 degrees in 0.1 s.
  NanoBoard w("servoWriteMicroseconds(9, 2000) delay(600) servoWriteMicroseconds(9, 1000) delay(600)\n"
              "servoWriteMicroseconds(9, 1333) delay(600) servoDetach(9)");
  const int s2 = w.m.place("Servo SG90", H('h', 24), H('h', 26));
  w.m.place(PartKind::Wire, H('j', 24), P(Rail::BottomMinus, 25));
  w.m.place(PartKind::Wire, H('a', 5), H('i', 25));
  w.m.place(PartKind::Wire, H('h', 13), H('i', 26));
  w.run(0.55);
  CHECK(servoAngle(w.m, s2) == 180);
  w.run(0.05 + 0.1);  // 0.1 s into the swing back (give or take the wait for the next pulse)
  CHECK_NEAR(servoAngle(w.m, s2), 120, 12);
  w.run(0.45);
  CHECK(servoAngle(w.m, s2) == 0);
  w.run(0.6);
  CHECK(servoAngle(w.m, s2) == 60);
  w.run(0.3);  // detached: it stays where it is
  CHECK(servoAngle(w.m, s2) == 60 && w.pin(12) < 0.01 && w.m.failedSteps() == 0);
}

static void ultrasonicSensor() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  Catalog cat;
  const CatalogEntry* e = cat.find("HC-SR04");
  CHECK(e && e->kind == PartKind::Sensor && e->pins() == 4);
  CHECK(e && e->sensorReading(0.0) == "2 cm" && e->sensorReading(1.0) == "400 cm" && e->sensorReading(0.5) == "28 cm");
  CHECK_NEAR(CatalogEntry::distanceCm(0.75), 2.0 * std::pow(200.0, 0.75), 1e-9);

  // TRIG on D2, ECHO on D3; the program works out centimetres itself, with nothing but pulseIn.
  NanoBoard b("pinMode(2, OUTPUT)\n"
              "function loop()\n"
              "  digitalWrite(2, HIGH)\n"
              "  delayMicroseconds(10)\n"
              "  digitalWrite(2, LOW)\n"
              "  local echo = pulseIn(3, HIGH)\n"
              "  print(echo, (echo + 29) // 58)\n"
              "  delay(60)\n"
              "end");
  BoardModel& m = b.m;
  CHECK(m.chipEnds("HC-SR04", H('h', 20)).has_value() && m.chipEnds("HC-SR04", H('h', 20))->second == H('h', 23));
  const int sonar = m.place("HC-SR04", H('h', 20), H('h', 23));  // VCC TRIG ECHO GND
  CHECK(sonar > 0 && m.find(sonar)->pins.size() == 4);
  m.place(PartKind::Wire, H('a', 5), H('i', 20));                 // 5V
  m.place(PartKind::Wire, H('j', 23), P(Rail::BottomMinus, 23));
  m.place(PartKind::Wire, H('h', 6), H('i', 21));                 // D2
  m.place(PartKind::Wire, H('h', 7), H('i', 22));                 // D3
  for (double position : {0.0, 0.25, 0.5, 0.537, 0.81, 1.0}) {
    m.setPosition(sonar, position);
    b.run(0.2);
    const double cm = CatalogEntry::distanceCm(position);
    int echo = 0, shown = 0;
    std::sscanf(b.printed().c_str(), "%d %d", &echo, &shown);
    CHECK(echo == int(std::lround(cm * 58.0)));  // to the microsecond, not to the 100 us step
    CHECK(shown == int(std::lround(cm)));
    CHECK(e && e->sensorReading(position) == std::to_string(shown) + " cm");
    CHECK(m.chipState(sonar) == std::to_string(shown) + " cm");
  }
  CHECK(m.failedSteps() == 0);
}

static void characterDisplay() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  using Lines = std::vector<std::string>;
  // Four data wires. The display's legs are in column h, rows 1-16: VSS VDD V0 RS RW E D0-D7 A K.
  const char* const program = ("lcd = LiquidCrystal(12, 11, 5, 4, 3, 2)\n"
              "lcd:begin(16, 2)\n"
              "lcd:print('Hello, world!')\n"
              "lcd:setCursor(3, 1)\n"
              "lcd:print(42)\n"
              "delay(100)\n"
              "lcd:home() lcd:print('J')\n"
              "delay(100)\n"
              "lcd:clear() lcd:setCursor(14, 0) lcd:print('abc') lcd:setCursor(0, 1) lcd:print(3.5)\n"
              "delay(100)\n"
              "lcd:noDisplay()\n"
              "delay(100)\n"
              "lcd:display()");
  BoardModel board;
  const int nano = board.place("Nano", H('g', 16), H('c', 16));  // column g: TX1 at row 16, D2 at 20 ... D12 at 30
  const int lcd = board.place("LCD 16x2", H('h', 1), H('h', 16));
  CHECK(nano > 0 && lcd > 0 && board.find(lcd)->pins.size() == 16);
  CHECK(board.chipEnds("LCD 16x2", H('h', 1))->second == H('h', 16) && board.pinsOf("LCD 16x2", H('h', 20), H('h', 35)).empty());
  board.setCode(nano, program);
  board.place(PartKind::Wire, P(Rail::TopPlus, 16), H('a', 16));
  board.place(PartKind::Wire, H('j', 19), P(Rail::BottomMinus, 19));
  board.place(PartKind::Wire, H('a', 19), P(Rail::BottomPlus, 19));
  board.place(PartKind::Wire, H('j', 1), P(Rail::BottomMinus, 2));
  board.place(PartKind::Wire, P(Rail::BottomPlus, 2), H('j', 2));
  board.place(PartKind::Wire, H('j', 5), P(Rail::BottomMinus, 5));
  const int rows[6][2] = {{4, 30}, {6, 29}, {11, 23}, {12, 22}, {13, 21}, {14, 20}};  // RS, E, D4-D7 to D12, D11, D5-D2
  for (const auto& pair : rows) board.place(PartKind::Wire, H('i', pair[0]), H('i', pair[1]));
  CHECK(board.displayText(nano).empty());  // not a display
  board.advance(100e-6, 500);
  CHECK(board.displayText(lcd) == (Lines{"Hello, world!   ", "   42           "}));
  CHECK(board.chipState(lcd) == "Hello, world!");
  CHECK(!board.displayLit(lcd));
  board.advance(100e-6, 1000);
  CHECK(board.displayText(lcd) == (Lines{"Jello, world!   ", "   42           "}));
  board.advance(100e-6, 1000);
  // Past the sixteenth column the text is still stored, but out of sight.
  CHECK(board.displayText(lcd) == (Lines{"              ab", "3.5             "}));
  board.advance(100e-6, 1000);
  CHECK(board.displayText(lcd) == (Lines{std::string(16, ' '), std::string(16, ' ')}) && board.chipState(lcd) == "display off");
  board.advance(100e-6, 1000);
  CHECK(board.displayText(lcd)[1] == "3.5             ");
  CHECK(board.chipState(nano) == "running" && board.failedSteps() == 0);
  // The backlight: A to the 5 V rail, K to ground.
  board.place(PartKind::Wire, P(Rail::BottomPlus, 15), H('j', 15));
  const int k = board.place(PartKind::Wire, H('j', 16), P(Rail::BottomMinus, 16));
  board.advance(100e-6, 20);
  CHECK(board.displayLit(lcd));
  board.remove(k);
  board.advance(100e-6, 20);
  CHECK(!board.displayLit(lcd) && board.displayText(lcd)[1] == "3.5             ");  // an edit elsewhere does not blank it
  // Losing power does.
  board.remove(board.parts()[2].id);  // the wire to VIN
  board.advance(100e-6, 50);
  CHECK(board.chipState(lcd) == "no power" && board.displayText(lcd)[0] == std::string(16, ' '));

  // Eight data wires, straight to the controller: commands as the datasheet gives them.
  ChipBench bench(16, 2, 1);
  CharacterLcd& chip = bench.c.add<CharacterLcd>(bench.pins);
  VoltageSource& rs = bench.drive(4, false);
  bench.drive(5, false);
  VoltageSource& enable = bench.drive(6, false);
  std::vector<VoltageSource*> data;
  for (int pin = 7; pin <= 14; ++pin) data.push_back(&bench.drive(pin, false));
  Simulator sim(bench.c);
  auto send = [&](bool isData, unsigned value) {
    rs.volts = isData ? 9.0 : 0.0;
    for (int bit = 0; bit < 8; ++bit) data[size_t(bit)]->volts = (value >> bit) & 1 ? 9.0 : 0.0;
    enable.volts = 9.0;
    settle(sim, 1);
    enable.volts = 0.0;  // taken on the falling edge
    settle(sim, 1);
  };
  auto shown = [&] {
    Chip::DisplayText text;
    chip.display(text);
    return text.lines;
  };
  settle(sim);
  send(false, 0x38);  // 8 bits, two lines
  send(true, 'x');
  CHECK(shown()[0] == std::string(16, ' ') && chip.state() == "display off");  // written, but the display is still off
  send(false, 0x0C);  // display on
  CHECK(shown()[0] == "x               ");
  send(false, 0xC0);  // second line
  for (char ch : std::string("line two")) send(true, static_cast<unsigned char>(ch));
  CHECK(shown() == (Lines{"x               ", "line two        "}));
  send(false, 0x04);  // entry mode: move left after each character
  send(false, 0x80 | 5);
  for (char ch : std::string("olleh")) send(true, static_cast<unsigned char>(ch));
  CHECK(shown()[0] == "xhello          ");
  send(false, 0x06);
  send(false, 0x18);  // shift the display left: everything moves one place
  CHECK(shown() == (Lines{"hello           ", "ine two         "}));
  send(false, 0x02);  // home undoes the shift
  CHECK(shown()[0] == "xhello          ");
  send(false, 0x01);  // clear
  CHECK(shown() == (Lines{std::string(16, ' '), std::string(16, ' ')}) && chip.state() == "blank");
  // Four-bit mode by hand: after 0x20 only D4-D7 count, a byte is two strobes.
  send(false, 0x20);
  send(true, 0x40);  // high half of 'A' (0x41)...
  send(true, 0x10);  // ...and the low half
  CHECK(shown()[0] == "A               ");
}

static void smallSensorsAndSwitches() {
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  Catalog cat;
  CHECK(cat.find("TMP36") && cat.find("TMP36")->sensorReading(33.0 / 70.0) == "23 C" && cat.find("TMP36")->pins() == 3);
  CHECK(cat.find("Joystick") && cat.find("Joystick")->sensorReading(0.25) == "X 25 %");

  // TMP36 on A0, joystick X on A1, its button on D4 with the pull-up, PIR on D5, a slide switch choosing
  // between 5 V and ground on D6, a tilt switch to ground on D7.
  NanoBoard b("pinMode(4, INPUT_PULLUP) pinMode(7, INPUT_PULLUP)\n"
              "function loop()\n"
              "  local celsius = (analogRead(A0) * 5000 / 1023 - 500) / 10\n"
              "  print(string.format('%.0f %d %d %d %d %d', celsius, analogRead(A1), digitalRead(4), digitalRead(5), digitalRead(6), digitalRead(7)))\n"
              "  delay(5)\n"
              "end");
  BoardModel& m = b.m;
  m.place(PartKind::Wire, P(Rail::TopMinus, 28), P(Rail::BottomMinus, 28));  // ground along the top
  m.place(PartKind::Wire, H('a', 5), P(Rail::BottomPlus, 28));               // 5 V along the bottom plus rail
  auto fiveVolts = [&](const HoleRef& h) { m.place(PartKind::Wire, P(Rail::BottomPlus, h.row == 18 || h.row == 24 || h.row == 30 ? h.row + 1 : h.row), h); };
  auto ground = [&](const HoleRef& h) { m.place(PartKind::Wire, h, P(Rail::BottomMinus, h.row % 6 == 0 ? h.row + 1 : h.row)); };

  const int tmp = m.place("TMP36", H('h', 17), H('h', 19));  // V+ Vout GND
  fiveVolts(H('j', 17));
  m.place(PartKind::Wire, H('i', 18), H('b', 13));  // A0
  ground(H('j', 19));
  const int stick = m.place("Joystick", H('g', 21), H('g', 25));  // GND +5V VRx VRy SW
  CHECK(m.chipEnds("Joystick", H('g', 21))->second == H('g', 25));
  ground(H('j', 21));
  fiveVolts(H('j', 22));
  m.place(PartKind::Wire, H('i', 23), H('b', 12));  // A1
  m.place(PartKind::Wire, H('i', 25), H('h', 8));   // D4
  const int pir = m.place("PIR sensor", H('b', 18), H('b', 20));  // VCC OUT GND
  m.place(PartKind::Wire, H('a', 18), H('b', 5));
  m.place(PartKind::Wire, H('a', 19), H('h', 9));   // D5
  m.place(PartKind::Wire, H('a', 20), P(Rail::TopMinus, 20));
  const int slide = m.place("Slide switch", H('b', 23), H('b', 25));  // A COM B
  m.place(PartKind::Wire, H('a', 23), P(Rail::TopMinus, 23));
  m.place(PartKind::Wire, H('a', 24), H('h', 10));  // D6
  m.place(PartKind::Wire, H('a', 25), P(Rail::BottomPlus, 25));
  const int tilt = m.place("Tilt switch", H('h', 27), H('h', 29));
  m.place(PartKind::Wire, H('i', 27), H('h', 11));  // D7
  ground(H('j', 29));
  CHECK(tmp > 0 && stick > 0 && pir > 0 && slide > 0 && tilt > 0);
  CHECK(m.find(stick)->pins.size() == 5 && m.find(slide)->pins.size() == 3 && m.find(tilt)->pins.size() == 2);

  m.setPosition(tmp, 33.0 / 70.0);  // 23 C
  m.setPosition(stick, 0.75);
  b.run(0.03);
  CHECK(b.printed() == "23 767 1 0 0 1");
  CHECK_NEAR(m.legVoltages(tmp)[1], 0.73, 0.005);
  CHECK(m.chipState(pir) == "no motion" && m.chipState(slide) == "COM to A" && m.chipState(stick) == "X 75 %");
  CHECK_NEAR(m.pinVoltages(stick)[3], 2.5, 0.02);  // Y rests in the middle
  m.setPosition(tmp, 1.0);     // 60 C
  m.setPosition(stick, 0.25);
  m.setClosed(stick, true);    // its button
  m.setClosed(pir, true);      // motion
  m.setClosed(slide, true);
  m.setClosed(tilt, true);
  b.run(0.03);
  CHECK(b.printed() == "60 256 0 1 1 0");
  CHECK_NEAR(m.legVoltages(pir)[1], 3.3, 0.02);
  CHECK(m.chipState(pir) == "motion" && m.chipState(slide) == "COM to B" && m.chipState(stick) == "X 25 %, pressed");
  CHECK(m.failedSteps() == 0);

  // All of it comes back from a file as it was, and behaves the same.
  const std::string saved = saveBoard(m);
  BoardModel again;
  const LoadResult loaded = loadBoard(again, saved);
  CHECK(loaded.ok && loaded.skipped == 0 && again.parts().size() == m.parts().size() && saveBoard(again) == saved);
  CHECK(again.overlaps().empty());
  int nano = -1, pirAgain = -1;
  for (const Part& p : again.parts()) {
    if (p.model == "Nano") nano = p.id;
    if (p.model == "PIR sensor") pirAgain = p.id;
  }
  again.advance(100e-6, 300);
  // (The joystick's button is momentary and is not kept.)
  CHECK(again.chipConsole(nano).back() == "60 256 1 1 1 0" && again.chipState(pirAgain) == "motion");
}

static void motorDriver() {
  ChipBench b(16, 16, 4);
  b.c.add<MotorDriver293>(b.pins);
  const NodeId motorSupply = b.pins[8 - 1];
  VoltageSource& vs = b.c.add<VoltageSource>(motorSupply, kGround, 12.0);
  VoltageSource& enable = b.drive(1, true);
  VoltageSource& in1 = b.drive(2, true);
  VoltageSource& in2 = b.drive(7, false);
  b.drive(9, false);  // the other pair is disabled
  b.drive(10, true);
  Resistor& motor = b.c.add<Resistor>(b.pins[3 - 1], b.pins[6 - 1], 60.0);
  b.c.add<Resistor>(b.pins[11 - 1], kGround, 1e3);
  Simulator sim(b.c);
  settle(sim, 4);
  CHECK_NEAR(b.volts(sim, 3), 12.0 - 1.4, 0.4);
  CHECK(b.volts(sim, 6) < 0.4);
  CHECK_NEAR(motor.current(sim.solution()), (12.0 - 1.4) / 64.0, 0.01);
  CHECK(b.volts(sim, 11) < 0.01);  // disabled: nothing drives it
  in1.volts = 0.0;
  in2.volts = 9.0;
  settle(sim, 4);
  CHECK(motor.current(sim.solution()) < -0.15);  // the other way round
  enable.volts = 0.0;
  settle(sim, 4);
  CHECK(std::fabs(motor.current(sim.solution())) < 1e-6);
  vs.volts = 6.0;
  enable.volts = 9.0;
  settle(sim, 4);
  CHECK_NEAR(b.volts(sim, 6), 6.0 - 1.4, 0.3);

  // On the board, a Nano runs a motor both ways from the battery.
  using Rail = Breadboard::Rail;
  const auto H = HoleRef::strip;
  const auto P = HoleRef::power;
  NanoBoard n("for _, pin in ipairs({2, 3, 4}) do pinMode(pin, OUTPUT) end\n"
              "digitalWrite(2, HIGH)\n"
              "function loop() digitalWrite(3, HIGH) digitalWrite(4, LOW) delay(50) digitalWrite(3, LOW) digitalWrite(4, HIGH) delay(50) end");
  BoardModel& m = n.m;
  const int driver = m.place("L293D", H('f', 19), H('e', 19));  // pins 1-8 on f19-f26, 16-9 on e19-e26
  CHECK(driver > 0);
  m.place(PartKind::Wire, H('g', 19), H('h', 6));   // EN1 from D2
  m.place(PartKind::Wire, H('g', 20), H('h', 7));   // IN1 from D3
  m.place(PartKind::Wire, H('g', 25), H('h', 8));   // IN2 from D4
  m.place(PartKind::Wire, H('j', 22), P(Rail::BottomMinus, 22));  // GND
  m.place(PartKind::Wire, P(Rail::TopPlus, 29), P(Rail::BottomPlus, 29));
  m.place(PartKind::Wire, H('j', 26), P(Rail::BottomPlus, 26));   // VS: the battery
  m.place(PartKind::Wire, H('a', 19), H('a', 5));   // VSS: the Nano's 5 V
  const int motorPart = m.place("Motor", H('h', 21), H('h', 24));  // OUT1 to OUT2
  CHECK(motorPart > 0);
  n.run(0.03);
  const double forward = m.voltage(motorPart);
  CHECK(forward > 6.0 && forward < 8.0 && m.chipState(driver) == "outputs H L - -");
  n.run(0.05);
  CHECK_NEAR(m.voltage(motorPart), -forward, 0.2);
  CHECK(m.failedSteps() == 0);
}

static void arduinoExamples() {
  // The servo follows the knob.
  {
    BoardModel m;
    const ServoDemo d = buildServoDemo(m);
    CHECK(d.nano > 0 && d.pot > 0 && d.servo > 0);
    m.advance(100e-6, 3000);
    CHECK(m.chipState(d.nano) == "running");
    CHECK(servoAngle(m, d.servo) == 90);  // the knob starts in the middle
    for (double turned : {0.25, 0.9, 0.0, 0.61}) {
      m.setPosition(d.pot, turned);
      m.advance(100e-6, 5000);
      CHECK(std::abs(servoAngle(m, d.servo) - int(std::lround(turned * 180.0))) <= 1);
      std::printf("  servo: knob at %.0f %%, horn at %d degrees\n", turned * 100.0, servoAngle(m, d.servo));
    }
    CHECK_NEAR(m.pinVoltages(d.nano)[kNano5V - 1], 5.0, 0.05);
    CHECK(m.failedSteps() == 0);
    BoardModel again;
    CHECK(loadBoard(again, saveBoard(m)).skipped == 0 && saveBoard(again) == saveBoard(m));
  }
  // The parking sensor: the distance on the display, and the buzzer below 20 cm.
  {
    BoardModel m;
    const ParkingSensor p = buildParkingSensor(m);
    CHECK(p.nano > 0 && p.sonar > 0 && p.lcd > 0 && p.buzzer > 0);
    const CatalogEntry* sonar = m.entryOf(*m.find(p.sonar));
    m.advance(100e-6, 5000);
    CHECK(m.chipState(p.nano) == "running");
    CHECK(m.displayText(p.lcd).size() == 2 && m.displayText(p.lcd)[0] == "Distance        ");
    CHECK(m.displayText(p.lcd)[1] == "28 cm           " && sonar->sensorReading(0.5) == "28 cm");
    CHECK(m.displayLit(p.lcd));
    CHECK(std::fabs(m.voltage(p.buzzer)) < 0.1);
    for (double position : {0.9, 0.2, 0.42, 0.44}) {
      m.setPosition(p.sonar, position);
      m.advance(100e-6, 5000);
      const std::string reading = sonar->sensorReading(position);  // "235 cm"
      const std::string line = m.displayText(p.lcd)[1];
      CHECK(line.rfind(reading + " ", 0) == 0);
      const bool close = CatalogEntry::distanceCm(position) < 19.5;
      CHECK((m.voltage(p.buzzer) > 3.0) == close);
      std::printf("  parking: \"%s\", buzzer %s\n", line.c_str(), m.voltage(p.buzzer) > 3.0 ? "on" : "off");
    }
    CHECK(m.hasSounders() && m.failedSteps() == 0);
    BoardModel again;
    CHECK(loadBoard(again, saveBoard(m)).skipped == 0 && saveBoard(again) == saveBoard(m));
  }
}

int main() {
  struct Case {
    const char* name;
    void (*run)();
  };
  const Case cases[] = {
      {"voltage divider", voltageDivider},
      {"current source", currentSource},
      {"diode forward", diodeForward},
      {"diode reverse", diodeReverse},
      {"RC charging", rcCharging},
      {"RC settles from operating point", rcSettlesFromOperatingPoint},
      {"RL current rise", rlRise},
      {"floating node", floatingNodeIsHarmless},
      {"conflicting sources", conflictingSourcesAreReported},
      {"LED on breadboard", ledOnBreadboard},
      {"LED fades through capacitor", ledFadesThroughCapacitor},
      {"board model editing", boardModelEditing},
      {"capacitor charge survives edits", capacitorChargeSurvivesEdits},
      {"transistor gain and saturation", transistorGain},
      {"SPICE model import", spiceImport},
      {"LED colours", ledColoursDropDifferentVoltages},
      {"three-legged parts", threeLeggedParts},
      {"blinker oscillates", blinkerOscillates},
      {"component library import", componentLibrary},
      {"Zener regulates", zenerRegulates},
      {"every library transistor works", everyLibraryTransistorWorks},
      {"field-effect transistors", fieldEffectTransistors},
      {"every library FET works", everyLibraryFetWorks},
      {"MOSFET on the board", mosfetOnTheBoard},
      {"logic gates", logicGates},
      {"555 astable", timer555Astable},
      {"counters", counters},
      {"more counters", moreCounters},
      {"flip-flops and shift registers", flipFlopsAndShiftRegisters},
      {"decoders and arithmetic", decodersAndArithmetic},
      {"op-amp and comparator", opAmpAndComparator},
      {"every catalog chip runs", everyCatalogChipRuns},
      {"op-amp on the board", opAmpOnTheBoard},
      {"chips on the board", chipsOnTheBoard},
      {"counter example", counterExample},
      {"new examples", newExamples},
      {"sound and sensors", soundAndSensors},
      {"microcontroller programs", microcontrollerPrograms},
      {"microcontroller extras", microcontrollerExtras},
      {"microcontroller on the board", microcontrollerOnTheBoard},
      {"board fixes and probes", boardFixes},
      {"relay and motor", relayAndMotor},
      {"editing conveniences", editingConveniences},
      {"save and load", saveAndLoad},
      {"bodies do not overlap", bodiesDoNotOverlap},
      {"regulator", regulatorHoldsFiveVolts},
      {"Arduino Nano", arduinoNano},
      {"servo", servoFollowsItsPulse},
      {"ultrasonic sensor", ultrasonicSensor},
      {"character display", characterDisplay},
      {"small sensors and switches", smallSensorsAndSwitches},
      {"motor driver", motorDriver},
      {"Arduino examples", arduinoExamples},
  };
  for (const Case& c : cases) {
    const int before = failures;
    c.run();
    std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", c.name);
  }
  std::printf("\n%d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}
