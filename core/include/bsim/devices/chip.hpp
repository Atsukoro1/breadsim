#pragma once

#include <initializer_list>
#include <string>
#include <vector>

#include "bsim/solver/component.hpp"

namespace bsim {

// Base for integrated circuits modelled by what they do rather than by the
// transistors inside them. A chip reads its input pins once per accepted step,
// works out what its outputs should be, and drives each output pin to its
// supply or ground rail through a small resistance. Because the outputs only
// change between steps, a chip is a linear component as far as the solver is
// concerned: no iteration, no convergence trouble. The price is that an output
// reacts one time step (0.1 ms on the board) after its inputs.
//
// The chips themselves are in chips.hpp.
class Chip : public Component {
 public:
  // `pins` are the nodes of pins 1..N. Pin numbers are 1-based, as on a datasheet.
  Chip(std::vector<NodeId> pins, int supplyPin, int groundPin);

  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  // The current the chip itself draws from its supply (not what its outputs deliver).
  double current(const Solution& sol) const override;

  // One line for the user: "count 7", "output high". Empty if there is nothing to say.
  virtual std::string state() const { return ""; }
  // What the chip has printed, newest last; null for chips that do not print.
  virtual const std::vector<std::string>* console() const { return nullptr; }
  bool powered() const { return powered_; }

  // Modules with something to read: the lines of text on a character display, and whether its backlight is on.
  struct DisplayText {
    std::vector<std::string> lines;
    bool lit = false;
  };
  virtual bool display(DisplayText& out) const {
    (void)out;
    return false;
  }
  // The part's surroundings, from the board: Part::position (how far away, how warm) and Part::closed (motion, a button).
  virtual void setKnob(double position) { (void)position; }
  virtual void setContact(bool closed) { (void)closed; }

  // Takes over the memory of `old`, the same chip in the circuit this one replaces:
  // its count, its latches, what its outputs were. Does nothing if `old` is another kind of chip.
  virtual void inherit(Chip& old) { (void)old; }

 protected:
  // Called after each accepted step while the chip has power: read inputs, set outputs.
  virtual void update(const Solution& sol, double dt) = 0;
  // Called on the step the supply goes away, for chips that forget.
  virtual void powerLost() {}

  // ---- reading pins ----
  NodeId node(int pin) const { return pins_[pin - 1]; }
  NodeId supplyNode() const { return node(supplyPin_); }
  NodeId groundNode() const { return node(groundPin_); }
  double volts(const Solution& sol, int pin) const { return sol.v(node(pin)) - sol.v(groundNode()); }  // above the chip's ground
  double supply(const Solution& sol) const { return volts(sol, supplyPin_); }
  bool isHigh(const Solution& sol, int pin) const { return volts(sol, pin) > 0.5 * supply(sol); }
  // Several pins as a number: the first pin listed is bit 0.
  unsigned read(const Solution& sol, std::initializer_list<int> pins) const;
  // Edge detection: true on the step a pin goes high (or low). `wasHigh` is the caller's memory of it.
  bool rose(const Solution& sol, int pin, bool& wasHigh) const;
  bool fell(const Solution& sol, int pin, bool& wasHigh) const;

  // ---- driving pins ----
  // Outputs are declared once, in the constructor, and switched from update().
  // `railPin`, if given, is the pin a high output is driven from instead of the supply (a motor driver's VS),
  // and `drop` is how far below that rail a high output sits.
  void addOutput(int pin, bool high = false, int railPin = 0, double drop = 0.0);
  void set(int pin, bool high);
  // Several outputs from a number: the first pin listed gets bit 0.
  void write(std::initializer_list<int> pins, unsigned value);
  // An output part of the way up (0 is ground, 1 the supply), or at a voltage above ground whatever the
  // supply is (but never above it). Either is a source of that voltage behind the output resistance.
  void setLevel(int pin, double fraction);
  void setVolts(int pin, double volts);
  // False lets the pin float: a tri-state output switched off, or an open collector not pulling.
  void drive(int pin, bool driven);

  // For inherit(): everything but which nodes the pins are on comes from `old`.
  void inheritBase(Chip& old) {
    std::vector<NodeId> pins = std::move(pins_);
    *this = old;
    pins_ = std::move(pins);
  }
  template <class T>
  friend class ChipOf;

  double outputOhms_ = 50.0;    // how stiffly an output is driven
  double quiescentOhms_ = 1e6;  // supply to ground, for the chip's own consumption

 private:
  struct Output {
    int pin;
    double level;  // 0 low, 1 high
    bool driven;
    int railPin;   // 0: the supply pin
    double drop;   // volts below the rail when high
    double volts;  // if not negative: held at this voltage above ground instead
  };
  Output* find(int pin);

  std::vector<NodeId> pins_;
  int supplyPin_, groundPin_;
  std::vector<Output> outputs_;
  bool powered_ = false;
  double supplyVolts_ = 0.0;  // at the last accepted step
};

// What chips derive from: gives each one inherit() without it having to list its own fields.
template <class T>
class ChipOf : public Chip {
 public:
  using Chip::Chip;
  void inherit(Chip& old) override {
    T* same = dynamic_cast<T*>(&old);
    if (!same) return;
    std::vector<NodeId> pins = std::move(pins_);
    static_cast<T&>(*this) = *same;
    pins_ = std::move(pins);
  }
};

}  // namespace bsim
