#pragma once

// The integrated circuits. Each is a few lines of logic on top of Chip; pin
// numbers in the comments are the datasheet's.

#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "bsim/devices/chip.hpp"
#include "bsim/solver/circuit.hpp"

namespace bsim {

// Makes the chip called `model` ("555", "74161", "gates", ...) in `circuit`.
// `spec` is extra description some models need (the gate layout for "gates").
// Null if there is no such model.
Chip* makeChip(Circuit& circuit, const std::string& model, const std::string& spec, const std::vector<NodeId>& pins);

// Which of segments a..g are lit for a digit, as bits 0..6. `tails` adds the
// top bar to 6 and the bottom bar to 9, as some drivers do and some do not.
unsigned sevenSegmentPattern(int digit, bool tails = true);

// ---- timer ------------------------------------------------------------------

// 555: 1 GND, 2 TRIG, 3 OUT, 4 RESET, 5 CTRL, 6 THRES, 7 DISCH, 8 VCC.
// Modelled as the CMOS kind: the output swings rail to rail.
class Timer555 : public ChipOf<Timer555> {
 public:
  explicit Timer555(std::vector<NodeId> pins);
  void stamp(StampContext& ctx) override;
  std::string state() const override { return latch_ ? "output high" : "output low"; }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  bool latch_ = false;  // set: output high, discharge pin released
  double lastTrig_ = 0.0, lastThres_ = 0.0;  // the two inputs a step ago
  bool seenInputs_ = false;
};

// ---- gates ------------------------------------------------------------------

// Any chip that is just a handful of gates, 14 pins with VCC on 14 and GND on 7.
// Described by text: a function, then each gate as "inputs>output":
//   "nand 1,2>3 4,5>6 9,10>8 12,13>11"      (74HC00)
//   "not 1>2 3>4 5>6 9>8 11>10 13>12"       (74HC04)
// Functions: and, nand, or, nor, xor, not, buf. A "schmitt-" prefix gives the inputs
// hysteresis: they switch high above 60 % of the supply and low below 40 %.
class LogicGates : public ChipOf<LogicGates> {
 public:
  LogicGates(const std::string& spec, std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  enum class Function { And, Nand, Or, Nor, Xor, Not, Buf };
  struct Gate {
    std::vector<int> inputs;
    int output = 0;
    std::vector<bool> seen;  // what each input counts as; with Schmitt inputs this has memory
  };
  Function function_ = Function::Nand;
  bool schmitt_ = false;
  std::vector<Gate> gates_;
};

// ---- counters ---------------------------------------------------------------

// 4017 decade counter: one of ten outputs is high, moving on each rising clock edge.
// 14 CLK, 13 clock inhibit (high stops the count), 15 RESET, 12 carry out, 16 VDD, 8 VSS.
class Counter4017 : public ChipOf<Counter4017> {
 public:
  explicit Counter4017(std::vector<NodeId> pins);
  std::string state() const override { return "count " + std::to_string(count_); }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  int count_ = 0;
  bool clockWasHigh_ = false;
};

// 4026: a decade counter that drives a seven-segment display directly.
// 1 CLK, 2 clock inhibit, 3 display enable, 15 RESET, 16 VDD, 8 VSS;
// segments a 10, b 12, c 13, d 9, e 11, f 6, g 7.
class Counter4026 : public ChipOf<Counter4026> {
 public:
  explicit Counter4026(std::vector<NodeId> pins);
  std::string state() const override { return "count " + std::to_string(count_); }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  int count_ = 0;
  bool clockWasHigh_ = false;
};

// 74160 / 74161 / 74163: four-bit counters with parallel load.
// 1 CLR', 2 CLK, 3-6 inputs A-D, 7 ENP, 9 LOAD', 10 ENT, 11-14 outputs QD-QA, 15 carry.
class SyncCounter : public ChipOf<SyncCounter> {
 public:
  enum class Kind { Decade160, Binary161, Binary163 };  // the 163 clears on the clock edge, the others at once
  SyncCounter(Kind kind, std::vector<NodeId> pins);
  std::string state() const override { return "count " + std::to_string(count_); }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  Kind kind_;
  unsigned count_ = 0;
  bool clockWasHigh_ = false;
};

// 4040: twelve-stage binary counter, counting on the falling clock edge. 10 CLK, 11 RESET.
class RippleCounter4040 : public ChipOf<RippleCounter4040> {
 public:
  explicit RippleCounter4040(std::vector<NodeId> pins);
  std::string state() const override { return "count " + std::to_string(count_); }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  unsigned count_ = 0;
  bool clockWasHigh_ = false;
};

// ---- flip-flops and shift registers ----------------------------------------

// Two D flip-flops. Ttl7474: set and clear are active low. Cmos4013: active high.
class DFlipFlops : public ChipOf<DFlipFlops> {
 public:
  enum class Kind { Ttl7474, Cmos4013 };
  DFlipFlops(Kind kind, std::vector<NodeId> pins);
  std::string state() const override;

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  struct Pins {
    int d, clock, set, clear, q, notQ;
  };
  Kind kind_;
  Pins pins_[2];
  bool q_[2] = {false, false};
  bool clockWasHigh_[2] = {false, false};
};

// 74595: eight-bit shift register with an output latch and tri-state outputs.
// 14 SER, 11 SRCLK, 12 RCLK, 10 SRCLR', 13 OE', outputs QA 15 and QB-QH 1-7, serial out 9.
class ShiftRegister595 : public ChipOf<ShiftRegister595> {
 public:
  explicit ShiftRegister595(std::vector<NodeId> pins);
  std::string state() const override;

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  unsigned shift_ = 0, latch_ = 0;
  bool shiftClockWasHigh_ = false, latchClockWasHigh_ = false;
};

// 74164: eight-bit shift register, serial in (pins 1 AND 2), parallel out. 8 CLK, 9 CLR'.
class ShiftRegister164 : public ChipOf<ShiftRegister164> {
 public:
  explicit ShiftRegister164(std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  unsigned bits_ = 0;
  bool clockWasHigh_ = false;
};

// ---- decoders, multiplexers, arithmetic ------------------------------------

// 74138: three address lines pick one of eight outputs, which goes low.
class Decoder138 : public ChipOf<Decoder138> {
 public:
  explicit Decoder138(std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;
};

// 74139: two independent two-to-four decoders, outputs active low.
class Decoder139 : public ChipOf<Decoder139> {
 public:
  explicit Decoder139(std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;
};

// 74151: one of eight inputs to the output Y (and its inverse W).
class Mux151 : public ChipOf<Mux151> {
 public:
  explicit Mux151(std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;
};

// 74157: four two-way selectors sharing one select line.
class Mux157 : public ChipOf<Mux157> {
 public:
  explicit Mux157(std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;
};

// 74283: four-bit adder with carry in and out.
class Adder283 : public ChipOf<Adder283> {
 public:
  explicit Adder283(std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;
};

// 4511: takes a binary-coded digit and drives a seven-segment display.
// Inputs A 7, B 1, C 2, D 6; lamp test' 3, blank' 4, latch 5.
class SegmentDecoder4511 : public ChipOf<SegmentDecoder4511> {
 public:
  explicit SegmentDecoder4511(std::vector<NodeId> pins);
  std::string state() const override { return value_ < 10 ? "showing " + std::to_string(value_) : "blank"; }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  unsigned value_ = 0;
};

// ---- microcontroller --------------------------------------------------------

// A chip that runs a program. The program is Lua, with the functions an
// Arduino sketch uses: setup() and loop(), pinMode, digitalWrite, digitalRead,
// analogRead (0..1023), analogWrite (0..255, pulse-width modulated), tone,
// noTone, delay, millis, micros and print; attachInterrupt and detachInterrupt;
// shiftOut, shiftIn and pulseIn; and serialWrite, serialAvailable and serialRead,
// which talk to another chip over one wire at 2500 bits a second. Pins are numbered D0, D1, ... as
// Arduino numbers them; A0.. name the analogue-capable ones.
//
// The program runs in step with the circuit: about ten thousand Lua
// instructions per millisecond of simulated time, pausing in delay(). A write
// to a pin shows on the pin at the next 0.1 ms step.
class Microcontroller : public Chip {
 public:
  // Which physical pin is which.
  struct Layout {
    int supplyPin, groundPin;
    std::vector<int> digital;  // physical pin of D0, D1, D2, ...
    std::vector<std::pair<std::string, int>> names;  // extra names for the program: {"A0", 14}
  };
  static Layout small();  // 8 pins, laid out like an ATtiny85: D0-D4
  static Layout big();    // 28 pins, laid out like an ATmega328: D0-D13 and A0-A5

  Microcontroller(Layout layout, std::vector<NodeId> pins, std::string program);
  ~Microcontroller() override;

  void stamp(StampContext& ctx) override;
  std::string state() const override;
  const std::vector<std::string>* console() const override { return &console_; }
  // Keeps running where the old chip was, if it has the same program.
  void inherit(Chip& old) override;

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  struct Runtime;  // the Lua side, kept out of this header
  enum class Mode { Input, InputPullUp, Output, Pwm, Tone, SerialOut };
  struct Pin {
    int physical = 0;
    Mode mode = Mode::Input;
    bool high = false;       // Output
    double duty = 0.0;       // Pwm: fraction of the time it is high
    double hertz = 0.0;      // Tone
    bool was = false;        // its level a step ago, for interrupts and serial
    // attachInterrupt: the Lua function to call (a registry reference, or -1) and on which edges.
    int handler = -1, trigger = 0;
    // Serial out: bytes waiting to go, and how far into the current one we are (-1: idle).
    std::deque<unsigned char> sending;
    int sendStep = -1;
    // Serial in: listening, how far into a byte we are (-1: waiting for a start bit), the byte so far, bytes received.
    bool listening = false;
    int receiveStep = -1;
    unsigned receiveByte = 0;
    std::deque<unsigned char> received;
  };
  void watchPins(const Solution& sol);

  void restart();
  void applyOutputs();
  friend struct Runtime;

  Layout layout_;
  std::string program_;
  std::vector<Pin> io_;
  std::unique_ptr<Runtime> runtime_;
  std::vector<std::string> console_;
  std::string error_;
  bool wasPowered_ = false;
  bool fresh_ = false;       // loaded but not yet started
  double clock_ = 0.0;       // seconds since power-up
  double wakeAt_ = 0.0;      // the program is in delay() until then
  const Solution* reading_ = nullptr;  // the solved circuit, while the program runs
};

// ---- analogue ---------------------------------------------------------------

// LM393: two comparators with open-collector outputs: an output pulls low when
// its - input is above its + input, and lets go otherwise.
// A: out 1, in- 2, in+ 3. B: out 7, in- 6, in+ 5. 8 VCC, 4 GND.
class Comparators393 : public ChipOf<Comparators393> {
 public:
  explicit Comparators393(std::vector<NodeId> pins);

 protected:
  void update(const Solution& sol, double dt) override;
};

// One operational amplifier. Unlike the chips above it is solved together with
// the circuit around it, so feedback works: it is an integrator (output slews
// in proportion to the input difference) that stops at its output limits.
class OpAmp : public Component {
 public:
  OpAmp(NodeId plus, NodeId minus, NodeId out, NodeId supply, NodeId ground);
  int branchCount() const override { return 1; }
  bool nonlinear() const override { return true; }  // it has limits, so the solver must iterate
  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  double current(const Solution& sol) const override { return sol.branch(branch_); }  // into the output pin

 private:
  enum class Mode { Off, Linear, High, Low };  // off: no supply. High/Low: stuck at a limit
  NodeId plus_, minus_, out_, supply_, ground_;
  Mode mode_ = Mode::Off;
  double held_ = 0.0;      // output voltage at the last accepted step
  bool sourcing_ = true;   // the output is delivering current (drawn from the supply pin)
};

}  // namespace bsim
