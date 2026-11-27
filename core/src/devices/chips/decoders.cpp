#include "bsim/devices/chips.hpp"

namespace bsim {

// ---- 74138 ------------------------------------------------------------------

Decoder138::Decoder138(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {15, 14, 13, 12, 11, 10, 9, 7}) addOutput(pin, true);  // Y0..Y7, idle high
}

void Decoder138::update(const Solution& sol, double) {
  const bool enabled = isHigh(sol, 6) && !isHigh(sol, 4) && !isHigh(sol, 5);
  const unsigned address = read(sol, {1, 2, 3});
  write({15, 14, 13, 12, 11, 10, 9, 7}, enabled ? ~(1u << address) : ~0u);
}

// ---- 74139 ------------------------------------------------------------------

Decoder139::Decoder139(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {4, 5, 6, 7, 12, 11, 10, 9}) addOutput(pin, true);
}

void Decoder139::update(const Solution& sol, double) {
  write({4, 5, 6, 7}, !isHigh(sol, 1) ? ~(1u << read(sol, {2, 3})) : ~0u);
  write({12, 11, 10, 9}, !isHigh(sol, 15) ? ~(1u << read(sol, {14, 13})) : ~0u);
}

// ---- 74151 ------------------------------------------------------------------

Mux151::Mux151(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  addOutput(5, false);  // Y
  addOutput(6, true);   // W, its inverse
}

void Mux151::update(const Solution& sol, double) {
  const unsigned inputs = read(sol, {4, 3, 2, 1, 15, 14, 13, 12});  // D0..D7
  const bool enabled = !isHigh(sol, 7);
  const bool y = enabled && ((inputs >> read(sol, {11, 10, 9})) & 1u);
  set(5, y);
  set(6, !y);
}

// ---- 74157 ------------------------------------------------------------------

Mux157::Mux157(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {4, 7, 9, 12}) addOutput(pin, false);
}

void Mux157::update(const Solution& sol, double) {
  const bool enabled = !isHigh(sol, 15), pickB = isHigh(sol, 1);
  const unsigned a = read(sol, {2, 5, 11, 14}), b = read(sol, {3, 6, 10, 13});
  write({4, 7, 9, 12}, enabled ? (pickB ? b : a) : 0u);
}

// ---- 74283 ------------------------------------------------------------------

Adder283::Adder283(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {4, 1, 13, 10, 9}) addOutput(pin, false);  // S1..S4, carry out
}

void Adder283::update(const Solution& sol, double) {
  const unsigned sum = read(sol, {5, 3, 14, 12}) + read(sol, {6, 2, 15, 11}) + unsigned(isHigh(sol, 7));
  write({4, 1, 13, 10, 9}, sum);
}

// ---- 4511 -------------------------------------------------------------------

SegmentDecoder4511::SegmentDecoder4511(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 8) {
  for (int pin : {13, 12, 11, 10, 9, 15, 14}) addOutput(pin, false);  // segments a..g
}

void SegmentDecoder4511::update(const Solution& sol, double) {
  if (!isHigh(sol, 5)) value_ = read(sol, {7, 1, 2, 6});  // latch enable low: follow the inputs
  unsigned lit = sevenSegmentPattern(int(value_), false);  // above 9 it shows nothing
  if (!isHigh(sol, 4)) lit = 0;     // blanking
  if (!isHigh(sol, 3)) lit = 0x7F;  // lamp test wins
  write({13, 12, 11, 10, 9, 15, 14}, lit);
}

}  // namespace bsim
