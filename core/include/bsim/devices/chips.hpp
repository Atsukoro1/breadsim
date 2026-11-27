#pragma once

// The integrated circuits. Each is a few lines of logic on top of Chip; pin
// numbers in the comments are the datasheet's.

#include <array>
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
// shiftOut, shiftIn and pulseIn; servoWrite, servoWriteMicroseconds and servoDetach;
// LiquidCrystal(rs, en, d4, d5, d6, d7) for a character display; and serialWrite, serialAvailable
// and serialRead, which talk to another chip over one wire at 2500 bits a second. Pins are numbered D0, D1, ... as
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
  static Layout nano();   // 30 pins, an Arduino Nano: D0-D13 and A0-A7; supplied at its 5V pin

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
  enum class Mode { Input, InputPullUp, Output, Pwm, Tone, SerialOut, Servo };
  // Measures the pulses arriving on a pin, for pulseIn. A pulse is the time the pin spends on one side of
  // half the supply, plus the fraction of the last step it was still partly there (see applyOutputs).
  struct PulseMeter {
    bool armed = false, in = false;
    double sum = 0.0, began = 0.0;       // steps so far, and when this pulse started
    int count = 0;                       // pulses completed
    double micros = 0.0, startedAt = 0.0;  // the last completed pulse
  };
  struct Pin {
    int physical = 0;
    Mode mode = Mode::Input;
    bool high = false;       // Output
    double duty = 0.0;       // Pwm: fraction of the time it is high
    double hertz = 0.0;      // Tone
    // Servo: the width of the control pulse, and how far into its 20 ms frame the pin is.
    double servoMicros = 1500.0, servoPhase = 0.0;
    bool metering = false;   // pulseIn has been used on this pin
    PulseMeter meter[2];     // low pulses, high pulses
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
  void watchPins(const Solution& sol, double dt);

  void restart();
  void applyOutputs(double dt);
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

// ---- modules ----------------------------------------------------------------
// Things an Arduino is usually wired to. Each stands on a row of legs; pin 1 is the first leg.

// Hobby servo (SG90): 1 GND, 2 V+, 3 signal. The control pulse sets where the horn goes:
// 1.0 ms is 0 degrees, 1.5 ms 90, 2.0 ms 180, repeated about every 20 ms. The pulse is measured as
// the integral of the signal voltage divided by its peak, so a last step that is only partly
// high (see Microcontroller) counts for that part. The horn turns at 60 degrees in 0.1 s.
class Servo : public ChipOf<Servo> {
 public:
  explicit Servo(std::vector<NodeId> pins);
  void stamp(StampContext& ctx) override;
  std::string state() const override;
  double angle() const { return angle_; }  // degrees, 0 to 180

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  double angle_ = 90.0, target_ = 90.0;
  double sincePulse_ = 1.0;  // seconds since the last valid pulse; without pulses the motor is off
  bool inPulse_ = false, moving_ = false;
  double integral_ = 0.0, peak_ = 0.0;
};

// Ultrasonic distance sensor (HC-SR04): 1 VCC, 2 TRIG, 3 ECHO, 4 GND. After a pulse on TRIG, ECHO
// goes high for 58 microseconds per centimetre; its last step is partly high so that the width is
// exact rather than a whole number of steps (pulseIn measures it the same way).
class UltrasonicSensor : public ChipOf<UltrasonicSensor> {
 public:
  explicit UltrasonicSensor(std::vector<NodeId> pins);
  std::string state() const override;
  void setKnob(double position) override;

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  double centimetres_ = 28.0;
  bool trigWas_ = false;
  int waitSteps_ = 0;       // steps until the echo starts; 0: no measurement under way
  double remaining_ = 0.0;  // seconds of echo still to send
};

// Character display, 16 x 2, with the HD44780 controller: 1 VSS, 2 VDD, 3 V0, 4 RS, 5 RW, 6 E,
// 7-14 D0-D7, 15 A, 16 K (the backlight). A byte is taken on E's falling edge, whole in 8-bit
// mode or as two halves on D4-D7 in 4-bit mode. RW is taken to be low and V0 (contrast) is not modelled.
class CharacterLcd : public ChipOf<CharacterLcd> {
 public:
  static constexpr int kColumns = 16, kRows = 2;
  explicit CharacterLcd(std::vector<NodeId> pins);
  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  std::string state() const override;
  bool display(DisplayText& out) const override;

 protected:
  void update(const Solution& sol, double dt) override;
  void powerLost() override { reset(); }

 private:
  void reset();
  void take(bool data, unsigned value);  // one whole byte: a command, or a character
  void command(unsigned value);
  void step(int by);                     // moves the address counter
  std::string line(int row) const;

  bool eWas_ = false;
  bool eightBit_ = true, haveHigh_ = false, twoLines_ = false;
  unsigned high_ = 0;
  std::array<unsigned char, 80> ram_{};  // 40 characters a line, of which 16 show
  int address_ = 0;                      // 0-39 the first line, 64-103 the second
  bool characterRam_ = false;            // the address points into the custom characters, which are not kept
  bool increment_ = true, shiftOnWrite_ = false;
  bool on_ = false, cursor_ = false, blink_ = false;
  int shift_ = 0;
  bool lit_ = false;
};

// TMP36 temperature sensor: 1 V+, 2 Vout, 3 GND. Vout is 0.5 V plus 10 mV per degree Celsius.
class Tmp36 : public ChipOf<Tmp36> {
 public:
  explicit Tmp36(std::vector<NodeId> pins);
  std::string state() const override;
  void setKnob(double position) override;

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  double celsius_ = 25.0;
};

// PIR motion sensor (HC-SR501): 1 VCC, 2 OUT, 3 GND. OUT is 3.3 V while something moves in front of it.
class MotionSensor : public ChipOf<MotionSensor> {
 public:
  explicit MotionSensor(std::vector<NodeId> pins);
  std::string state() const override { return motion_ ? "motion" : "no motion"; }
  void setContact(bool closed) override { motion_ = closed; }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  bool motion_ = false;
};

// Joystick module: 1 GND, 2 +5V, 3 VRx, 4 VRy, 5 SW. Two potentiometers across the supply and a push
// button that joins SW to ground. Only X follows the part's position; Y rests in the middle.
class Joystick : public ChipOf<Joystick> {
 public:
  explicit Joystick(std::vector<NodeId> pins);
  std::string state() const override;
  void setKnob(double position) override { x_ = position; }
  void setContact(bool closed) override { pressed_ = closed; }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  double x_ = 0.5;
  bool pressed_ = false;
};

// L293D motor driver: four half-bridges in two pairs. 1 EN1,2; 2 IN1; 3 OUT1; 6 OUT2; 7 IN2; 8 VS (motor
// supply); 9 EN3,4; 10 IN3; 11 OUT3; 14 OUT4; 15 IN4; 16 VSS (logic supply); 4, 5, 12, 13 ground.
// An output follows its input while its pair is enabled, between ground and about 1.4 V below VS,
// and floats while it is not.
class MotorDriver293 : public ChipOf<MotorDriver293> {
 public:
  explicit MotorDriver293(std::vector<NodeId> pins);
  std::string state() const override { return state_; }

 protected:
  void update(const Solution& sol, double dt) override;

 private:
  std::string state_ = "outputs - - - -";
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
