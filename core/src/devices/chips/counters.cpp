#include "bsim/devices/chips.hpp"

namespace bsim {

unsigned sevenSegmentPattern(int digit, bool tails) {
  // Bit 0 is segment a, bit 6 is segment g.
  static const unsigned patterns[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  if (digit < 0 || digit > 9) return 0;
  if (!tails && digit == 6) return 0x7C;  // without the top bar
  if (!tails && digit == 9) return 0x67;  // without the bottom bar
  return patterns[digit];
}

// ---- 4017 -------------------------------------------------------------------

namespace {
constexpr int k4017Outputs[10] = {3, 2, 4, 7, 10, 1, 5, 6, 9, 11};  // Q0..Q9
}

Counter4017::Counter4017(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int i = 0; i < 10; ++i) addOutput(k4017Outputs[i], i == 0);
  addOutput(12, true);  // carry out: high for counts 0-4
}

void Counter4017::update(const Solution& sol, double) {
  const bool tick = rose(sol, 14, clockWasHigh_), inhibited = isHigh(sol, 13);
  if (isHigh(sol, 15)) count_ = 0;
  else if (tick && !inhibited) count_ = (count_ + 1) % 10;
  for (int i = 0; i < 10; ++i) set(k4017Outputs[i], i == count_);
  set(12, count_ < 5);
}

// ---- 4026 -------------------------------------------------------------------

Counter4026::Counter4026(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {10, 12, 13, 9, 11, 6, 7}) addOutput(pin, false);  // segments a..g
  addOutput(4, false);  // display enable out
  addOutput(5, true);   // carry out: high for counts 0-4
  addOutput(14, true);  // "ungated c segment": low only while showing 2
}

void Counter4026::update(const Solution& sol, double) {
  const bool tick = rose(sol, 1, clockWasHigh_), inhibited = isHigh(sol, 2), displayOn = isHigh(sol, 3);
  if (isHigh(sol, 15)) count_ = 0;
  else if (tick && !inhibited) count_ = (count_ + 1) % 10;
  write({10, 12, 13, 9, 11, 6, 7}, displayOn ? sevenSegmentPattern(count_) : 0u);
  set(4, displayOn);
  set(5, count_ < 5);
  set(14, count_ != 2);
}

// ---- 74160 / 74161 / 74163 --------------------------------------------------

SyncCounter::SyncCounter(Kind kind, std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8), kind_(kind) {
  for (int pin : {14, 13, 12, 11, 15}) addOutput(pin, false);  // QA..QD, carry
}

void SyncCounter::update(const Solution& sol, double) {
  const unsigned modulus = kind_ == Kind::Decade160 ? 10 : 16;
  const bool tick = rose(sol, 2, clockWasHigh_);
  const bool clear = !isHigh(sol, 1), load = !isHigh(sol, 9), ent = isHigh(sol, 10), enp = isHigh(sol, 7);
  const bool clearsAtOnce = kind_ != Kind::Binary163;

  if (clear && clearsAtOnce) count_ = 0;
  else if (tick) {
    if (clear) count_ = 0;
    else if (load) count_ = read(sol, {3, 4, 5, 6}) % 16;
    else if (ent && enp) count_ = (count_ + 1) % modulus;
  }
  write({14, 13, 12, 11}, count_);
  set(15, ent && count_ == modulus - 1);
}

// ---- 4040 -------------------------------------------------------------------

RippleCounter4040::RippleCounter4040(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {9, 7, 6, 5, 3, 2, 4, 13, 12, 14, 15, 1}) addOutput(pin, false);  // Q1..Q12
}

void RippleCounter4040::update(const Solution& sol, double) {
  const bool tick = fell(sol, 10, clockWasHigh_);
  if (isHigh(sol, 11)) count_ = 0;
  else if (tick) count_ = (count_ + 1) & 0xFFF;
  write({9, 7, 6, 5, 3, 2, 4, 13, 12, 14, 15, 1}, count_);
}

}  // namespace bsim
