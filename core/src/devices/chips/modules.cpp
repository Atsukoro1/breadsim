// The modules an Arduino is usually wired to: servo, ultrasonic sensor, character
// display, temperature and motion sensors, joystick, motor driver.

#include <algorithm>
#include <cmath>

#include "bsim/catalog/entry.hpp"
#include "bsim/devices/chips.hpp"

namespace bsim {

// ---- servo ------------------------------------------------------------------

namespace {
constexpr double kServoDegreesPerSecond = 600.0;  // 60 degrees in 0.1 s, as an SG90 at 4.8 V
constexpr double kServoIdleOhms = 800.0;          // about 6 mA at 5 V
constexpr double kServoMovingOhms = 33.0;         // about 150 mA more while the motor runs
constexpr double kShortestPulse = 0.5e-3, kLongestPulse = 2.5e-3;
constexpr double kSignalLost = 0.1;               // seconds without a pulse before the motor lets go
}  // namespace

Servo::Servo(std::vector<NodeId> pins) : ChipOf(std::move(pins), 2, 1) { quiescentOhms_ = kServoIdleOhms; }

void Servo::stamp(StampContext& ctx) {
  Chip::stamp(ctx);
  if (powered() && moving_) ctx.sys.conductance(supplyNode(), groundNode(), 1.0 / kServoMovingOhms);
}

void Servo::update(const Solution& sol, double dt) {
  const double v = volts(sol, 3);
  if (inPulse_) {
    integral_ += v * dt;
    peak_ = std::max(peak_, v);
    if (v < 0.5 * peak_) {  // the pulse is over; this last step may have been partly high
      inPulse_ = false;
      const double width = integral_ / peak_;
      const double tolerance = 0.02e-3;
      if (width >= kShortestPulse - tolerance && width <= kLongestPulse + tolerance) {
        target_ = std::clamp((width - 1.0e-3) / 1.0e-3 * 180.0, 0.0, 180.0);
        sincePulse_ = 0.0;
      }
    }
  } else if (v > std::max(1.0, 0.3 * supply(sol))) {
    inPulse_ = true;
    integral_ = v * dt;
    peak_ = v;
  }

  sincePulse_ += dt;
  const double away = target_ - angle_;
  moving_ = sincePulse_ < kSignalLost && std::fabs(away) > 1e-9;
  if (moving_) angle_ += std::clamp(away, -kServoDegreesPerSecond * dt, kServoDegreesPerSecond * dt);
}

std::string Servo::state() const {
  if (!powered()) return "no power";
  return "horn at " + std::to_string(int(std::lround(angle_))) + " deg";
}

// ---- ultrasonic distance sensor ---------------------------------------------

namespace {
constexpr double kEchoSecondsPerCm = 58e-6;
constexpr int kEchoDelaySteps = 3;  // the burst goes out before ECHO rises
}  // namespace

UltrasonicSensor::UltrasonicSensor(std::vector<NodeId> pins) : ChipOf(std::move(pins), 1, 4) {
  quiescentOhms_ = 2500.0;  // 2 mA at rest
  addOutput(3, false);
}

void UltrasonicSensor::setKnob(double position) { centimetres_ = CatalogEntry::distanceCm(position); }

void UltrasonicSensor::update(const Solution& sol, double dt) {
  const bool triggered = fell(sol, 2, trigWas_);
  double level = 0.0;
  if (waitSteps_ > 0) {
    if (--waitSteps_ == 0) remaining_ = centimetres_ * kEchoSecondsPerCm;
  } else if (remaining_ <= 0.0 && triggered) {
    waitSteps_ = kEchoDelaySteps;
  }
  if (waitSteps_ == 0 && remaining_ > 0.0) {
    level = std::min(1.0, remaining_ / dt);  // the last step is high for only part of its length
    remaining_ -= dt;
  }
  setLevel(3, level);
}

std::string UltrasonicSensor::state() const {
  if (!powered()) return "no power";
  return std::to_string(int(std::lround(centimetres_))) + " cm";
}

// ---- character display ------------------------------------------------------

namespace {
constexpr double kBacklightOhms = 250.0;  // the backlight LEDs with the resistor on the module
constexpr double kBacklightVolts = 2.5;   // what A needs above K to light it
constexpr int kLineLength = 40;
}  // namespace

CharacterLcd::CharacterLcd(std::vector<NodeId> pins) : ChipOf(std::move(pins), 2, 1) {
  quiescentOhms_ = 3300.0;  // about 1.5 mA
  reset();
}

void CharacterLcd::reset() {
  ram_.fill(' ');
  eWas_ = false;
  eightBit_ = true;
  haveHigh_ = twoLines_ = false;
  address_ = shift_ = 0;
  characterRam_ = false;
  increment_ = true;
  shiftOnWrite_ = on_ = cursor_ = blink_ = false;
}

void CharacterLcd::stamp(StampContext& ctx) {
  Chip::stamp(ctx);
  ctx.sys.conductance(node(15), node(16), 1.0 / kBacklightOhms);
}

void CharacterLcd::accept(const Solution& sol, double dt) {
  lit_ = sol.v(node(15)) - sol.v(node(16)) > kBacklightVolts;  // the backlight is a circuit of its own
  Chip::accept(sol, dt);
}

void CharacterLcd::update(const Solution& sol, double) {
  if (!fell(sol, 6, eWas_)) return;
  const bool data = isHigh(sol, 4);
  if (eightBit_) {
    take(data, read(sol, {7, 8, 9, 10, 11, 12, 13, 14}));
  } else if (!haveHigh_) {
    high_ = read(sol, {11, 12, 13, 14});
    haveHigh_ = true;
  } else {
    haveHigh_ = false;
    take(data, (high_ << 4) | read(sol, {11, 12, 13, 14}));
  }
}

void CharacterLcd::step(int by) {
  // Each line is 40 long; the first starts at 0 and the second at 64. Off the end of one is the start of the other.
  int index = (address_ >= 64 ? kLineLength + address_ - 64 : address_) + by;
  index = ((index % (2 * kLineLength)) + 2 * kLineLength) % (2 * kLineLength);
  address_ = index < kLineLength ? index : 64 + index - kLineLength;
}

void CharacterLcd::take(bool data, unsigned value) {
  if (!data) {
    command(value);
    return;
  }
  if (!characterRam_) {
    const int index = address_ >= 64 ? kLineLength + address_ - 64 : address_;
    if (index >= 0 && index < 2 * kLineLength) ram_[size_t(index)] = static_cast<unsigned char>(value);
    if (shiftOnWrite_) shift_ += increment_ ? 1 : -1;
  }
  step(increment_ ? 1 : -1);
}

void CharacterLcd::command(unsigned value) {
  if (value & 0x80) {  // set the address
    characterRam_ = false;
    address_ = int(value & 0x7F);
    if (address_ >= 64 + kLineLength) address_ = 64 + kLineLength - 1;
    else if (address_ >= kLineLength && address_ < 64) address_ = kLineLength - 1;
  } else if (value & 0x40) {
    characterRam_ = true;
  } else if (value & 0x20) {  // function set
    const bool eight = value & 0x10;
    if (eight != eightBit_) haveHigh_ = false;
    eightBit_ = eight;
    twoLines_ = value & 0x08;
  } else if (value & 0x10) {  // shift the display, or move the cursor
    const int by = value & 0x04 ? 1 : -1;
    if (value & 0x08) shift_ -= by;
    else step(by);
  } else if (value & 0x08) {
    on_ = value & 0x04;
    cursor_ = value & 0x02;
    blink_ = value & 0x01;
  } else if (value & 0x04) {
    increment_ = value & 0x02;
    shiftOnWrite_ = value & 0x01;
  } else if (value & 0x02) {  // home
    characterRam_ = false;
    address_ = shift_ = 0;
  } else if (value & 0x01) {  // clear
    ram_.fill(' ');
    characterRam_ = false;
    address_ = shift_ = 0;
    increment_ = true;
  }
}

std::string CharacterLcd::line(int row) const {
  std::string text(kColumns, ' ');
  if (!powered() || !on_ || (row > 0 && !twoLines_)) return text;
  for (int column = 0; column < kColumns; ++column) {
    const int at = (((column + shift_) % kLineLength) + kLineLength) % kLineLength;
    const unsigned char c = ram_[size_t(row * kLineLength + at)];
    text[size_t(column)] = c >= 0x20 && c < 0x7F ? char(c) : c < 0x10 ? ' ' : '?';  // custom characters show blank
  }
  return text;
}

bool CharacterLcd::display(DisplayText& out) const {
  out.lines = {line(0), line(1)};
  out.lit = lit_;
  return true;
}

std::string CharacterLcd::state() const {
  if (!powered()) return "no power";
  if (!on_) return "display off";
  std::string text = line(0);
  while (!text.empty() && text.back() == ' ') text.pop_back();
  return text.empty() ? "blank" : text;
}

// ---- temperature sensor -----------------------------------------------------

Tmp36::Tmp36(std::vector<NodeId> pins) : ChipOf(std::move(pins), 1, 3) {
  quiescentOhms_ = 100e3;  // 50 uA
  outputOhms_ = 10.0;
  addOutput(2, false);
}

void Tmp36::setKnob(double position) { celsius_ = CatalogEntry::temperatureC(position); }

void Tmp36::update(const Solution&, double) {
  setVolts(2, 0.5 + 0.010 * celsius_);
}

std::string Tmp36::state() const {
  if (!powered()) return "no power";
  return std::to_string(int(std::lround(celsius_))) + " C";
}

// ---- motion sensor ----------------------------------------------------------

MotionSensor::MotionSensor(std::vector<NodeId> pins) : ChipOf(std::move(pins), 1, 3) {
  quiescentOhms_ = 100e3;
  outputOhms_ = 100.0;
  addOutput(2, false);
}

void MotionSensor::update(const Solution&, double) {
  setVolts(2, motion_ ? 3.3 : 0.0);  // it has its own 3.3 V regulator
}

// ---- joystick ---------------------------------------------------------------

Joystick::Joystick(std::vector<NodeId> pins) : ChipOf(std::move(pins), 2, 1) {
  quiescentOhms_ = 5e3;  // the two 10 k tracks, side by side
  outputOhms_ = 1000.0;  // a wiper is not a stiff source
  addOutput(3, false);
  addOutput(4, false);
  addOutput(5, false);
  drive(5, false);
}

void Joystick::update(const Solution&, double) {
  setLevel(3, x_);
  setLevel(4, 0.5);
  drive(5, pressed_);  // pressed: SW to ground
}

std::string Joystick::state() const {
  return "X " + std::to_string(int(std::lround(x_ * 100.0))) + " %" + (pressed_ ? ", pressed" : "");
}

// ---- motor driver -----------------------------------------------------------

namespace {
constexpr double kBridgeDrop = 1.4;  // volts lost in the upper transistor
struct HalfBridge {
  int enable, in, out;
};
constexpr HalfBridge kBridges[4] = {{1, 2, 3}, {1, 7, 6}, {9, 10, 11}, {9, 15, 14}};
}  // namespace

MotorDriver293::MotorDriver293(std::vector<NodeId> pins) : ChipOf(std::move(pins), 16, 4) {
  quiescentOhms_ = 1000.0;
  outputOhms_ = 2.0;
  for (const HalfBridge& b : kBridges) {
    addOutput(b.out, false, 8, kBridgeDrop);  // a high output is driven from VS, not from the logic supply
    drive(b.out, false);
  }
}

void MotorDriver293::update(const Solution& sol, double) {
  const bool supplied = volts(sol, 8) > kBridgeDrop;  // without a motor supply there is nothing to drive high with
  state_ = "outputs";
  for (const HalfBridge& b : kBridges) {
    const bool enabled = isHigh(sol, b.enable), up = isHigh(sol, b.in);
    drive(b.out, enabled);
    set(b.out, up && supplied);
    state_ += !enabled ? " -" : up ? " H" : " L";
  }
}

}  // namespace bsim
