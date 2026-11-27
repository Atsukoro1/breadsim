// The parts every catalog starts with: the passives, and a few common
// semiconductors so the app is usable without any library files.

#include "bsim/catalog/catalog.hpp"

namespace bsim {

namespace {

// Device parameters for the built-in semiconductors, in SPICE .model syntax so
// they go through the same importer as files the user brings. These are the
// commonly published figures for each part; only the parameters the solver
// models are used (see importSpice).
const char* const kBuiltInModels = R"(
* Diodes
.model 1N4148 D(Is=2.52n Rs=.568 N=1.752 Cjo=4p M=.4 tt=20n Iave=200m Vpk=75)
.model 1N4007 D(Is=7.02767n Rs=0.0341512 N=1.80803 Eg=1.05743 Xti=5 Bv=1000
+ Ibv=5e-08 Cjo=1e-11 Vj=0.7 M=0.5 Fc=0.5 Tt=1e-07)
.model 1N5819 D(Is=31.7u Rs=.051 N=1.373 Cjo=110p M=.35 Eg=.69 Xti=2 Iave=1 Vpk=40)
* LEDs; the emission coefficient sets the forward voltage of each colour
.model LED_RED    D(Is=93.2p Rs=42m N=3.73 Bv=4 Ibv=10u Cjo=2.97p Vj=.75 M=.333 Tt=4.32u)
.model LED_YELLOW D(Is=93.2p Rs=42m N=4.10 Bv=4 Ibv=10u)
.model LED_GREEN  D(Is=93.2p Rs=42m N=4.61 Bv=4 Ibv=10u Cjo=2.97p Vj=.75 M=.333 Tt=4.32u)
.model LED_BLUE   D(Is=93.2p Rs=42m N=7.47 Bv=5 Ibv=30u Cjo=2.97p Vj=.75 M=.333 Tt=4.32u)
.model LED_WHITE  D(Is=93.2p Rs=42m N=6.70 Bv=5 Ibv=30u)
* Transistors
.model 2N3904 NPN(Is=1E-14 Vaf=100 Bf=300 Ikf=0.4 Xtb=1.5 Br=4 Cjc=4E-12 Cje=8E-12
+ Rb=20 Rc=0.1 Re=0.1 Tr=250E-9 Tf=350E-12 Itf=1 Vtf=2 Xtf=3)
.model 2N2222 NPN(Is=1E-14 Vaf=100 Bf=200 Ikf=0.3 Xtb=1.5 Br=3 Cjc=8E-12 Cje=25E-12
+ Tr=100E-9 Tf=400E-12 Itf=1 Vtf=2 Xtf=3 Rb=10 Rc=.3 Re=.2)
.model BC547B NPN(Is=2.39E-14 Nf=1.008 Ise=3.545E-15 Ne=1.541 Bf=294.3 Ikf=0.1357
+ Vaf=63.2 Nr=1.004 Isc=6.272E-14 Nc=1.243 Br=7.946 Ikr=0.1144 Var=25.9 Rb=1 Re=0.4683 Rc=0.85)
.model 2N3906 PNP(Is=1E-14 Vaf=100 Bf=200 Ikf=0.4 Xtb=1.5 Br=4 Cjc=4.5E-12 Cje=10E-12
+ Rb=20 Rc=0.1 Re=0.1 Tr=250E-9 Tf=350E-12 Itf=1 Vtf=2 Xtf=3)
.model BC557B PNP(Is=3.83E-14 Nf=1.008 Ise=1.22E-14 Ne=1.528 Bf=344.4 Ikf=0.08039
+ Vaf=21.11 Nr=1.005 Isc=2.85E-13 Nc=1.28 Br=14.84 Ikr=0.047 Var=32.02 Rb=1 Re=0.6202 Rc=0.5713)
)";

CatalogEntry part(const char* name, const char* label, const char* category, const char* description, PartKind kind) {
  CatalogEntry e;
  e.name = name;
  e.label = label;
  e.category = category;
  e.description = description;
  e.kind = kind;
  return e;
}

CatalogEntry passive(const char* name, const char* description, PartKind kind, double value) {
  CatalogEntry e = part(name, name, "Basics", description, kind);
  e.value = value;
  return e;
}

CatalogEntry diode(const char* name, const char* description, unsigned color, double maxCurrent) {
  CatalogEntry e = part(name, name, "Basics", description, PartKind::Diode);
  e.color = color;
  e.maxCurrent = maxCurrent;
  return e;
}

CatalogEntry led(const char* name, const char* label, const char* description, unsigned color) {
  CatalogEntry e = part(name, label, "LEDs", description, PartKind::Led);
  e.color = color;
  e.maxCurrent = 0.05;
  return e;
}

CatalogEntry transistor(const char* name, const char* description, const char* pinout) {
  CatalogEntry e = part(name, name, "Basics", description, PartKind::Transistor);
  e.pinout = pinout;
  return e;
}

// Splits "A B C" into its words.
std::vector<std::string> words(const char* text) {
  std::vector<std::string> out;
  std::string word;
  for (const char* c = text;; ++c) {
    if (*c == ' ' || *c == 0) {
      if (!word.empty()) out.push_back(word);
      word.clear();
      if (*c == 0) break;
    } else {
      word += *c;
    }
  }
  return out;
}

// A module: legs in a row (`pinNames`, first leg first), played by the behavioural model `model`
// and drawn as `shape`.
CatalogEntry module(const char* name, const char* label, const char* category, const char* description, PartKind kind,
                    const char* model, const char* shape, const char* pinNames) {
  CatalogEntry e = part(name, label, category, description, kind);
  e.pinNames = words(pinNames);
  e.legs = e.pinCount = int(e.pinNames.size());
  e.chipModel = model;
  e.shape = shape;
  if (kind == PartKind::Chip) e.chip = ChipType::Logic;
  return e;
}

// A DIP part. `pinNames` is a space-separated list, pin 1 first.
CatalogEntry dip(const char* name, const char* label, const char* category, const char* description, ChipType type,
                 const char* pinNames) {
  CatalogEntry e = part(name, label, category, description, PartKind::Chip);
  e.chip = type;
  e.pinNames = words(pinNames);
  e.pinCount = int(e.pinNames.size());
  return e;
}

// A behavioural chip: `model` picks the code in devices/chips that plays it.
CatalogEntry logic(const char* name, const char* label, const char* description, const char* model, const char* pinNames,
                   const char* spec = "") {
  CatalogEntry e = dip(name, label, "Chips", description, ChipType::Logic, pinNames);
  e.chipModel = model;
  e.chipSpec = spec;
  return e;
}

// The three ways a 14-pin gate chip is laid out.
const char* const kQuadGates74 = "1A 1B 1Y 2A 2B 2Y GND 3Y 3A 3B 4Y 4A 4B VCC";    // 7400, 7408, 7432, 7486
const char* const kQuadGates40 = "1A 1B 1Y 2Y 2A 2B VSS 3A 3B 3Y 4Y 4A 4B VDD";    // 4001, 4011, 4070, 4071, 4081, 4093
const char* const kHexInverter = "1A 1Y 2A 2Y 3A 3Y GND 4Y 4A 5Y 5A 6Y 6A VCC";    // 7404, 7414
const char* const kHexInverter40 = "1A 1Y 2A 2Y 3A 3Y VSS 4Y 4A 5Y 5A 6Y 6A VDD";  // 4069
const char* const kQuad74Layout = "1,2>3 4,5>6 9,10>8 12,13>11";
const char* const kQuad40Layout = "1,2>3 5,6>4 8,9>10 12,13>11";
const char* const kHexLayout = "1>2 3>4 5>6 9>8 11>10 13>12";

CatalogEntry gates(const char* name, const char* description, const char* function, const char* layout, const char* pinNames) {
  return logic(name, name, description, "gates", pinNames, (std::string(function) + " " + layout).c_str());
}

}  // namespace

void Catalog::addBuiltInParts() {
  add(passive("Resistor", "470 ohm, change with [ ]", PartKind::Resistor, 470.0));
  add(passive("Capacitor", "100 uF, change with [ ]", PartKind::Capacitor, 100e-6));
  add(passive("Potentiometer", "10 k, turn with [ ]", PartKind::Potentiometer, 10e3));
  add(passive("Switch", "click to toggle", PartKind::Switch, 0.0));
  CatalogEntry button = passive("Push button", "closed only while you hold it", PartKind::Switch, 0.0);
  button.momentary = true;
  add(button);

  // Sound: both are plain resistances to the solver; the app turns their voltage into audio.
  CatalogEntry buzzer = part("Buzzer", "Buzzer", "Sound and sensors", "beeps when given 3 V or more", PartKind::Sounder);
  buzzer.sounder = CatalogEntry::Sounder::Buzzer;
  buzzer.value = 300.0;
  add(buzzer);
  CatalogEntry speaker = part("Speaker", "Piezo speaker", "Sound and sensors", "plays the waveform across it", PartKind::Sounder);
  speaker.sounder = CatalogEntry::Sounder::Speaker;
  speaker.value = 1000.0;
  add(speaker);

  // A small DC motor: a resistance to the solver; the app spins it by its voltage.
  CatalogEntry motor = part("Motor", "DC motor", "Sound and sensors", "spins faster with more voltage, either way round", PartKind::Motor);
  motor.value = 60.0;
  add(motor);

  // Sensors: resistors whose value follows light or heat. Set the level with [ and ].
  CatalogEntry ldr = part("LDR", "Light sensor", "Sound and sensors", "photoresistor: 1 M dark, 1 k bright; [ ] sets the light", PartKind::Sensor);
  ldr.sensor = CatalogEntry::Sensor::Light;
  add(ldr);
  CatalogEntry ntc = part("Thermistor", "Thermistor", "Sound and sensors", "NTC, 10 k at 25 C; [ ] sets the temperature", PartKind::Sensor);
  ntc.sensor = CatalogEntry::Sensor::Heat;
  add(ntc);
  CatalogEntry water = part("Water sensor", "Water sensor", "Sound and sensors", "two bare tracks: 10 M dry, 10 k under water; [ ] sets how wet", PartKind::Sensor);
  water.sensor = CatalogEntry::Sensor::Water;
  add(water);

  // Switches with a different action.
  CatalogEntry slide = module("Slide switch", "Slide switch", "Basics", "the middle leg joins one side or the other; click to slide",
                              PartKind::Switch, "spdt", "slide", "A COM B");
  add(slide);
  CatalogEntry tilt = part("Tilt switch", "Tilt switch", "Sound and sensors", "closes when tipped over; click to tip it", PartKind::Switch);
  tilt.shape = "tilt";
  add(tilt);

  // Modules: sensors and movers with electronics of their own. Legs are named in the order they stand.
  CatalogEntry sonar = module("HC-SR04", "Ultrasonic sensor", "Sound and sensors",
                              "distance: pulse TRIG, ECHO answers 58 us per cm; [ ] sets the distance", PartKind::Sensor, "hcsr04",
                              "hcsr04", "VCC TRIG ECHO GND");
  sonar.sensor = CatalogEntry::Sensor::Distance;
  add(sonar);
  CatalogEntry tmp36 = module("TMP36", "TMP36 temperature", "Sound and sensors",
                              "legs V+ - Vout - GND: 0.5 V plus 10 mV per C; [ ] sets the temperature", PartKind::Sensor, "tmp36",
                              "tmp36", "V+ VOUT GND");
  tmp36.sensor = CatalogEntry::Sensor::Temperature;
  add(tmp36);
  add(module("PIR sensor", "PIR motion sensor", "Sound and sensors", "legs VCC - OUT - GND: OUT is 3.3 V while there is motion; click for motion",
             PartKind::Switch, "pir", "pir", "VCC OUT GND"));
  CatalogEntry joystick = module("Joystick", "Joystick", "Sound and sensors", "GND +5V VRx VRy SW; [ ] pushes it along X", PartKind::Sensor,
                                 "joystick", "joystick", "GND +5V VRx VRy SW");
  joystick.sensor = CatalogEntry::Sensor::Joystick;
  add(joystick);
  add(diode("1N4148", "small signal diode", 0xC8641E, 0.45));
  add(diode("1N4007", "rectifier diode, 1 A", 0x202020, 0.0));
  add(diode("1N5819", "Schottky diode, low drop", 0x202020, 0.0));

  add(led("LED_RED", "Red LED", "about 1.8 V", 0xFF4632));
  add(led("LED_YELLOW", "Yellow LED", "about 2.0 V", 0xFFC81E));
  add(led("LED_GREEN", "Green LED", "about 2.2 V", 0x3CE65A));
  add(led("LED_BLUE", "Blue LED", "about 3.4 V", 0x3C78FF));
  add(led("LED_WHITE", "White LED", "about 3.1 V", 0xF0F0FF));

  add(transistor("2N3904", "NPN transistor, legs E-B-C", "EBC"));
  add(transistor("2N2222", "NPN transistor, legs E-B-C", "EBC"));
  add(transistor("BC547B", "NPN transistor, legs C-B-E", "CBE"));
  add(transistor("2N3906", "PNP transistor, legs E-B-C", "EBC"));
  add(transistor("BC557B", "PNP transistor, legs C-B-E", "CBE"));

  importSpice(kBuiltInModels);  // fills in the electrical models of the parts above

  // Displays. Their LEDs use the red LED's model; the bar graph and RGB LED name their own.
  const DiodeModel red = find("LED_RED")->diode;
  CatalogEntry rgb = part("RGB_LED", "RGB LED", "Displays", "legs R - common - G - B, common cathode", PartKind::RgbLed);
  rgb.pinNames = {"R", "COM", "G", "B"};
  add(rgb);
  CatalogEntry seven = dip("7SEG_RED", "7-segment display", "Displays", "red, common cathode", ChipType::SevenSegment,
                           "e d COM c dp b a COM f g");
  seven.dipBottom = 'g';  // wider than a chip: its pin rows are six holes apart
  seven.dipTop = 'c';
  seven.diode = red;
  seven.color = 0xFF3A2A;
  add(seven);
  CatalogEntry bar = dip("LED_BAR", "LED bar graph", "Displays", "ten red LEDs, anodes on pins 1-10", ChipType::BarGraph,
                         "A1 A2 A3 A4 A5 A6 A7 A8 A9 A10 K10 K9 K8 K7 K6 K5 K4 K3 K2 K1");
  bar.diode = red;
  bar.color = 0xFF3A2A;
  add(bar);

  // Chips. These are behavioural models (see devices/chip.hpp), not datasheet transistor models.
  // Pin layouts were checked against the manufacturers' datasheets on 2026-11-27: Texas
  // Instruments for the 74HC, CD4000, LM358, LM393 and NE555 parts (onsemi for the 74HC160),
  // Kingbright for the displays.
  CatalogEntry relay = dip("Relay", "Relay", "Chips", "a 400 ohm coil switches COM from NC to NO at 5 V", ChipType::Relay,
                           "COIL - - COM NO NC - COIL");
  add(relay);

  // Microcontrollers: chips that run the program you write for them (E opens the editor).
  const char* const blink =
      "-- Blinks an LED on pin 0.\n"
      "function setup()\n"
      "  pinMode(0, OUTPUT)\n"
      "end\n"
      "\n"
      "function loop()\n"
      "  digitalWrite(0, HIGH)\n"
      "  delay(500)\n"
      "  digitalWrite(0, LOW)\n"
      "  delay(500)\n"
      "end\n";
  CatalogEntry micro8 = dip("Micro 8", "Micro 8", "Chips", "programmable: 5 pins, write its code with E", ChipType::Microcontroller,
                            "RST D3 D4 GND D0 D1 D2 VCC");
  micro8.chipModel = "micro8";
  micro8.defaultCode = blink;
  add(micro8);
  CatalogEntry micro28 = dip("Micro 28", "Micro 28", "Chips", "programmable: 20 pins, write its code with E", ChipType::Microcontroller,
                             "RST D0 D1 D2 D3 D4 VCC GND X1 X2 D5 D6 D7 D8 D9 D10 D11 D12 D13 AVCC AREF GND A0 A1 A2 A3 A4 A5");
  micro28.chipModel = "micro28";
  micro28.defaultCode = blink;
  add(micro28);

  // An Arduino Nano: the same programs, on a board with its own 5 V regulator. Pin 1 is TX1; the
  // rows are six holes apart, like the 7-segment display's.
  const char* const nanoBlink =
      "-- Blinks the LED on the board (pin 13).\n"
      "function setup()\n"
      "  pinMode(13, OUTPUT)\n"
      "end\n"
      "\n"
      "function loop()\n"
      "  digitalWrite(13, HIGH)\n"
      "  delay(500)\n"
      "  digitalWrite(13, LOW)\n"
      "  delay(500)\n"
      "end\n";
  CatalogEntry nano = dip("Nano", "Arduino Nano", "Chips", "programmable board: 7-12 V on VIN, 5 V logic, write its code with E",
                          ChipType::Microcontroller,
                          "TX1 RX0 RST GND D2 D3 D4 D5 D6 D7 D8 D9 D10 D11 D12 D13 3V3 AREF A0 A1 A2 A3 A4 A5 A6 A7 5V RST GND VIN");
  nano.chipModel = "nano";
  nano.shape = "nano";
  nano.dipBottom = 'g';
  nano.dipTop = 'c';
  nano.defaultCode = nanoBlink;
  add(nano);
  add(module("LCD 16x2", "LCD 16x2", "Displays", "HD44780 character display; LiquidCrystal(rs, en, d4, d5, d6, d7) writes to it",
             PartKind::Chip, "hd44780", "lcd", "VSS VDD V0 RS RW E D0 D1 D2 D3 D4 D5 D6 D7 A K"));

  add(logic("NE555", "555 timer", "timer: blinkers, pulses, oscillators", "555", "GND TRIG OUT RESET CTRL THRES DISCH VCC"));

  // Counters.
  add(logic("CD4017", "4017 counter", "counts to ten, one output at a time", "4017",
            "Q5 Q1 Q0 Q2 Q6 Q7 Q3 VSS Q8 Q4 Q9 CO INH CLK RESET VDD"));
  add(logic("CD4026", "4026 counter", "counts to ten, drives a 7-segment display", "4026",
            "CLK INH DEI DEO CO f g VSS d a e b c UC RESET VDD"));
  add(logic("CD4040", "4040 counter", "twelve-stage binary counter (divider)", "4040",
            "Q12 Q6 Q5 Q7 Q4 Q3 Q2 VSS Q1 CLK RESET Q9 Q8 Q10 Q11 VDD"));
  const char* syncCounterPins = "CLR CLK A B C D ENP GND LOAD ENT QD QC QB QA RCO VCC";
  add(logic("74HC160", "74HC160", "decade counter with load", "74160", syncCounterPins));
  add(logic("74HC161", "74HC161", "4-bit binary counter with load", "74161", syncCounterPins));
  add(logic("74HC163", "74HC163", "4-bit binary counter, clocked clear", "74163", syncCounterPins));

  // Flip-flops and shift registers.
  add(logic("74HC74", "74HC74", "two D flip-flops", "7474", "1CLR 1D 1CLK 1PRE 1Q 1Qn GND 2Qn 2Q 2PRE 2CLK 2D 2CLR VCC"));
  add(logic("CD4013", "4013 flip-flops", "two D flip-flops", "4013", "1Q 1Qn 1CLK 1RST 1D 1SET VSS 2SET 2D 2RST 2CLK 2Qn 2Q VDD"));
  add(logic("74HC595", "74HC595", "shift register: 8 outputs from 3 wires", "74595",
            "QB QC QD QE QF QG QH GND QH' SRCLR SRCLK RCLK OE SER QA VCC"));
  add(logic("74HC164", "74HC164", "shift register, serial in, 8 out", "74164", "A B QA QB QC QD GND CLK CLR QE QF QG QH VCC"));

  // Decoders, selectors, arithmetic.
  add(logic("74HC138", "74HC138", "3-to-8 decoder, outputs active low", "74138", "A B C G2A G2B G1 Y7 GND Y6 Y5 Y4 Y3 Y2 Y1 Y0 VCC"));
  add(logic("74HC139", "74HC139", "two 2-to-4 decoders", "74139", "1G 1A 1B 1Y0 1Y1 1Y2 1Y3 GND 2Y3 2Y2 2Y1 2Y0 2B 2A 2G VCC"));
  add(logic("74HC151", "74HC151", "8-to-1 selector", "74151", "D3 D2 D1 D0 Y W G GND C B A D7 D6 D5 D4 VCC"));
  add(logic("74HC157", "74HC157", "four 2-to-1 selectors", "74157", "SEL 1A 1B 1Y 2A 2B 2Y GND 3Y 3B 3A 4Y 4B 4A G VCC"));
  add(logic("74HC283", "74HC283", "4-bit adder", "74283", "S2 B2 A2 S1 A1 B1 C0 GND C4 S4 B4 A4 S3 A3 B3 VCC"));
  add(logic("CD4511", "4511 decoder", "binary digit in, 7-segment display out", "4511",
            "B C LT BL LE D A VSS e d c b a g f VDD"));

  // Gates: one line each.
  add(gates("74HC00", "four NAND gates", "nand", kQuad74Layout, kQuadGates74));
  add(gates("74HC02", "four NOR gates", "nor", "2,3>1 5,6>4 8,9>10 11,12>13", "1Y 1A 1B 2Y 2A 2B GND 3A 3B 3Y 4A 4B 4Y VCC"));
  add(gates("74HC04", "six inverters", "not", kHexLayout, kHexInverter));
  add(gates("74HC08", "four AND gates", "and", kQuad74Layout, kQuadGates74));
  add(gates("74HC10", "three 3-input NAND gates", "nand", "1,2,13>12 3,4,5>6 9,10,11>8", "1A 1B 2A 2B 2C 2Y GND 3Y 3A 3B 3C 1Y 1C VCC"));
  add(gates("74HC11", "three 3-input AND gates", "and", "1,2,13>12 3,4,5>6 9,10,11>8", "1A 1B 2A 2B 2C 2Y GND 3Y 3A 3B 3C 1Y 1C VCC"));
  add(gates("74HC14", "six Schmitt inverters", "schmitt-not", kHexLayout, kHexInverter));
  add(gates("74HC20", "two 4-input NAND gates", "nand", "1,2,4,5>6 9,10,12,13>8", "1A 1B NC 1C 1D 1Y GND 2Y 2A 2B NC 2C 2D VCC"));
  add(gates("74HC27", "three 3-input NOR gates", "nor", "1,2,13>12 3,4,5>6 9,10,11>8", "1A 1B 2A 2B 2C 2Y GND 3Y 3A 3B 3C 1Y 1C VCC"));
  add(gates("74HC30", "one 8-input NAND gate", "nand", "1,2,3,4,5,6,11,12>8", "A B C D E F GND Y NC NC G H NC VCC"));
  add(gates("74HC32", "four OR gates", "or", kQuad74Layout, kQuadGates74));
  add(gates("74HC86", "four XOR gates", "xor", kQuad74Layout, kQuadGates74));
  add(gates("CD4001", "four NOR gates", "nor", kQuad40Layout, kQuadGates40));
  add(gates("CD4011", "four NAND gates", "nand", kQuad40Layout, kQuadGates40));
  add(gates("CD4069", "six inverters", "not", kHexLayout, kHexInverter40));
  add(gates("CD4070", "four XOR gates", "xor", kQuad40Layout, kQuadGates40));
  add(gates("CD4071", "four OR gates", "or", kQuad40Layout, kQuadGates40));
  add(gates("CD4081", "four AND gates", "and", kQuad40Layout, kQuadGates40));
  add(gates("CD4093", "four Schmitt NAND gates", "schmitt-nand", kQuad40Layout, kQuadGates40));

  CatalogEntry driver = logic("L293D", "L293D motor driver", "four half-bridges: two motors, either way round", "l293d",
                              "EN1 IN1 OUT1 GND GND OUT2 IN2 VS EN2 IN3 OUT3 GND GND OUT4 IN4 VSS");
  driver.category = "Motors and power";
  add(driver);

  add(module("Servo SG90", "Servo", "Motors and power", "legs GND - V+ - signal: a 1 to 2 ms pulse sets the angle", PartKind::Chip, "servo",
             "servo", "GND V+ SIG"));
  CatalogEntry reg = module("7805", "5 V regulator", "Motors and power", "legs IN - GND - OUT: 5 V out from 7 V or more in", PartKind::Chip,
                            "", "7805", "IN GND OUT");
  reg.chip = ChipType::Regulator;
  reg.value = 5.0;
  add(reg);

  // Analogue.
  add(dip("LM358", "LM358 op-amp", "Chips", "two op-amps, single supply", ChipType::OpAmpDual,
          "OUTA INA- INA+ GND INB+ INB- OUTB VCC"));
  add(logic("LM393", "LM393 comparator", "two comparators, open-collector outputs", "393", "OUTA INA- INA+ GND INB+ INB- OUTB VCC"));
}

}  // namespace bsim
