#include "bsim/devices/chips.hpp"

namespace bsim {

Chip* makeChip(Circuit& c, const std::string& model, const std::string& spec, const std::vector<NodeId>& pins) {
  if (model == "gates") return &c.add<LogicGates>(spec, pins);
  if (model == "555") return &c.add<Timer555>(pins);
  if (model == "4017") return &c.add<Counter4017>(pins);
  if (model == "4026") return &c.add<Counter4026>(pins);
  if (model == "4040") return &c.add<RippleCounter4040>(pins);
  if (model == "74160") return &c.add<SyncCounter>(SyncCounter::Kind::Decade160, pins);
  if (model == "74161") return &c.add<SyncCounter>(SyncCounter::Kind::Binary161, pins);
  if (model == "74163") return &c.add<SyncCounter>(SyncCounter::Kind::Binary163, pins);
  if (model == "7474") return &c.add<DFlipFlops>(DFlipFlops::Kind::Ttl7474, pins);
  if (model == "4013") return &c.add<DFlipFlops>(DFlipFlops::Kind::Cmos4013, pins);
  if (model == "74595") return &c.add<ShiftRegister595>(pins);
  if (model == "74164") return &c.add<ShiftRegister164>(pins);
  if (model == "74138") return &c.add<Decoder138>(pins);
  if (model == "74139") return &c.add<Decoder139>(pins);
  if (model == "74151") return &c.add<Mux151>(pins);
  if (model == "74157") return &c.add<Mux157>(pins);
  if (model == "74283") return &c.add<Adder283>(pins);
  if (model == "4511") return &c.add<SegmentDecoder4511>(pins);
  if (model == "393") return &c.add<Comparators393>(pins);
  if (model == "servo") return &c.add<Servo>(pins);
  if (model == "hcsr04") return &c.add<UltrasonicSensor>(pins);
  if (model == "hd44780") return &c.add<CharacterLcd>(pins);
  if (model == "tmp36") return &c.add<Tmp36>(pins);
  if (model == "pir") return &c.add<MotionSensor>(pins);
  if (model == "joystick") return &c.add<Joystick>(pins);
  if (model == "l293d") return &c.add<MotorDriver293>(pins);
  return nullptr;
}

}  // namespace bsim
