#include "bsim/devices/chips.hpp"

namespace bsim {

// ---- D flip-flops -----------------------------------------------------------

DFlipFlops::DFlipFlops(Kind kind, std::vector<NodeId> pins) : ChipOf(std::move(pins), 14, 7), kind_(kind) {
  if (kind == Kind::Ttl7474) {
    pins_[0] = {2, 3, 4, 1, 5, 6};        // D, CLK, PRE', CLR', Q, Q'
    pins_[1] = {12, 11, 10, 13, 9, 8};
  } else {
    pins_[0] = {5, 3, 6, 4, 1, 2};        // D, CLK, SET, RESET, Q, Q'
    pins_[1] = {9, 11, 8, 10, 13, 12};
  }
  for (const Pins& p : pins_) {
    addOutput(p.q, false);
    addOutput(p.notQ, true);
  }
}

void DFlipFlops::update(const Solution& sol, double) {
  const bool activeLow = kind_ == Kind::Ttl7474;
  for (int i = 0; i < 2; ++i) {
    const Pins& p = pins_[i];
    const bool tick = rose(sol, p.clock, clockWasHigh_[i]);
    const bool setting = isHigh(sol, p.set) != activeLow, clearing = isHigh(sol, p.clear) != activeLow;
    if (setting || clearing) {
      // Both at once forces both outputs high, as the real parts do.
      q_[i] = setting;
      set(p.q, setting);
      set(p.notQ, clearing);
      continue;
    }
    if (tick) q_[i] = isHigh(sol, p.d);
    set(p.q, q_[i]);
    set(p.notQ, !q_[i]);
  }
}

std::string DFlipFlops::state() const {
  return std::string("Q1 ") + (q_[0] ? "1" : "0") + ", Q2 " + (q_[1] ? "1" : "0");
}

// ---- 74595 ------------------------------------------------------------------

namespace {
std::string bits8(unsigned v) {
  std::string s;
  for (int i = 7; i >= 0; --i) s += (v >> i) & 1u ? '1' : '0';
  return s;
}
}  // namespace

ShiftRegister595::ShiftRegister595(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {15, 1, 2, 3, 4, 5, 6, 7, 9}) addOutput(pin, false);  // QA..QH, then the serial output
}

void ShiftRegister595::update(const Solution& sol, double) {
  const bool shiftTick = rose(sol, 11, shiftClockWasHigh_), latchTick = rose(sol, 12, latchClockWasHigh_);
  // The latch copies what the shift register held before this edge, so with
  // both clocks tied together the outputs run one step behind, as in the real chip.
  if (latchTick) latch_ = shift_;
  if (!isHigh(sol, 10)) shift_ = 0;
  else if (shiftTick) shift_ = ((shift_ << 1) | unsigned(isHigh(sol, 14))) & 0xFF;

  write({15, 1, 2, 3, 4, 5, 6, 7}, latch_);
  const bool outputsOn = !isHigh(sol, 13);
  for (int pin : {15, 1, 2, 3, 4, 5, 6, 7}) drive(pin, outputsOn);
  set(9, (shift_ >> 7) & 1u);
}

std::string ShiftRegister595::state() const { return "outputs " + bits8(latch_); }

// ---- 74164 ------------------------------------------------------------------

ShiftRegister164::ShiftRegister164(std::vector<NodeId> pins) : ChipOf(std::move(pins), 14, 7) {
  for (int pin : {3, 4, 5, 6, 10, 11, 12, 13}) addOutput(pin, false);  // QA..QH
}

void ShiftRegister164::update(const Solution& sol, double) {
  const bool tick = rose(sol, 8, clockWasHigh_);
  if (!isHigh(sol, 9)) bits_ = 0;
  else if (tick) bits_ = ((bits_ << 1) | unsigned(isHigh(sol, 1) && isHigh(sol, 2))) & 0xFF;
  write({3, 4, 5, 6, 10, 11, 12, 13}, bits_);
}

}  // namespace bsim
