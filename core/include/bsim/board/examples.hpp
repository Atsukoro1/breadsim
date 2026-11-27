#pragma once

#include <string_view>
#include <vector>

#include "bsim/board/board_model.hpp"

namespace bsim {

// Ready-made circuits. Each clears the board first.

struct SwitchDemo {
  int led = -1, sw = -1, resistor = -1, feed = -1;
};
// Battery, resistor, LED and switch, with a capacitor that makes the LED fade out.
SwitchDemo buildSwitchDemo(BoardModel& m);

struct Blinker {
  int led1 = -1, led2 = -1, q1 = -1, q2 = -1;
};
// Two-transistor astable multivibrator: the LEDs take turns, a few times a second.
Blinker buildBlinker(BoardModel& m);

struct Counter {
  int timer = -1, counter = -1, display = -1;
};
// A 555 ticks about 1.4 times a second; a 4026 counts the ticks and shows the count on a 7-segment display.
Counter buildCounter(BoardModel& m);

struct Chaser {
  int timer = -1, counter = -1, bar = -1;
};
// A 555 clocks a 4017, whose ten outputs light the bars of a bar graph one after another.
Chaser buildChaser(BoardModel& m);

struct BinaryCounter {
  int timer = -1, counter = -1;
  int leds[4] = {-1, -1, -1, -1};  // least significant bit first
};
// A 555 clocks a 74HC161; four LEDs show its count in binary.
BinaryCounter buildBinaryCounter(BoardModel& m);

struct Dimmer {
  int amp = -1, pot = -1, led = -1;
};
// A potentiometer sets a voltage, an op-amp follows it, and an LED on the op-amp's output shows it as brightness.
Dimmer buildDimmer(BoardModel& m);

struct Theremin {
  int timer = -1, sensor = -1, button = -1, speaker = -1;
};
// A 555 makes a tone whose pitch follows a light sensor; a push button lets it through to a speaker.
Theremin buildTheremin(BoardModel& m);

struct WaterAlarm {
  int micro = -1, sensor = -1, led = -1, buzzer = -1;
};
// A microcontroller reads a water sensor: it blinks an LED slowly while dry and sounds a buzzer when wet.
WaterAlarm buildWaterAlarm(BoardModel& m);
extern const char* const kWaterAlarmProgram;

struct RelayDemo {
  int relay = -1, button = -1, motor = -1, led = -1;
};
// A push button works a relay; the relay switches a motor on and a "ready" LED off.
RelayDemo buildRelayDemo(BoardModel& m);

struct ServoDemo {
  int nano = -1, pot = -1, servo = -1;
};
// An Arduino Nano, powered from the battery through VIN, reads a potentiometer and turns a servo to match.
// The potentiometer and the servo both run from the Nano's 5V pin.
ServoDemo buildServoDemo(BoardModel& m);
extern const char* const kServoProgram;

struct ParkingSensor {
  int nano = -1, sonar = -1, lcd = -1, buzzer = -1;
};
// A Nano measures distance with an ultrasonic sensor, shows it on a character display and sounds a buzzer
// when something is closer than 20 cm.
ParkingSensor buildParkingSensor(BoardModel& m);
extern const char* const kParkingProgram;

// Every example, for menus.
struct Example {
  const char* id;       // short and stable: "counter"
  const char* title;    // for a button
  const char* summary;  // one line on what it shows
  void (*build)(BoardModel&);
};
const std::vector<Example>& examples();
int exampleIndex(std::string_view id);  // -1 if there is no such example

}  // namespace bsim
