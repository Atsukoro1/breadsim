#include <cmath>
#include <cstdio>

#include "bsim/board_model.hpp"
#include "bsim/examples.hpp"
#include "bsim/storage.hpp"
#include <fstream>
#include <sstream>
#include <string>
#include "bsim/connectivity.hpp"
#include "bsim/simulator.hpp"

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
                           "MOSFETs", "NMOSFETs", "PMOSFETs", "JFETs"})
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
  CHECK(cat.entries().size() > builtIn + 1400);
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
      {"save and load", saveAndLoad},
  };
  for (const Case& c : cases) {
    const int before = failures;
    c.run();
    std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", c.name);
  }
  std::printf("\n%d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}
