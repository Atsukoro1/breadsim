#include <algorithm>
#include <cmath>

#include <cstdlib>

// Lua is built as C++ here (see CMakeLists.txt), so its headers are included as they are, not through lua.hpp.
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include "bsim/devices/chips.hpp"

namespace bsim {

namespace {

constexpr int kInstructionsPerStep = 1000;  // how much program runs in one 0.1 ms step
constexpr double kPwmHertz = 490.0;         // what analogWrite switches at, as on an Arduino
constexpr double kPullUpOhms = 30e3;
constexpr size_t kConsoleLines = 60;
constexpr size_t kMemoryLimit = 8u << 20;   // bytes a program may hold; past that, allocation fails

// Constants the program sees.
constexpr int kInput = 0, kOutput = 1, kInputPullUp = 2;
constexpr int kRising = 1, kFalling = 2, kChange = 3;
constexpr int kSerialBitSteps = 4;            // steps per serial bit: 2500 bits a second at 0.1 ms steps
constexpr int kHandlerInstructions = 20000;   // an interrupt handler that runs longer than this is stopped

// Functions written in Lua itself, on top of the pin functions. delay(0) waits one step,
// which is how long a pin takes to change and the chip at the other end to notice.
const char* const kPrelude = R"lua(
MSBFIRST, LSBFIRST = 1, 0
function delayMicroseconds(us) delay(us / 1000) end
function shiftOut(data, clock, order, value)
  value = math.floor(value)
  for i = 0, 7 do
    local n = order == MSBFIRST and 7 - i or i
    digitalWrite(clock, LOW)
    digitalWrite(data, (value >> n) & 1)
    delay(0)
    digitalWrite(clock, HIGH)
    delay(0)
  end
  digitalWrite(clock, LOW)
end
function shiftIn(data, clock, order)
  local value = 0
  for i = 0, 7 do
    digitalWrite(clock, HIGH)
    delay(0) delay(0)
    local n = order == MSBFIRST and 7 - i or i
    value = value | (digitalRead(data) << n)
    digitalWrite(clock, LOW)
    delay(0)
  end
  return value
end
function pulseIn(pin, level, timeout)
  timeout = timeout or 1000
  local start, called = millis(), micros()
  local seen = __pulse(pin, level)
  while true do
    local count, width, began = __pulse(pin, level)
    if count ~= seen then
      if began >= called then return width end  -- a pulse already under way when asked does not count
      seen = count
    end
    if millis() - start > timeout then return 0 end
    delay(0)
  end
end

-- A character display with the HD44780 controller, driven through four data wires (or eight).
local Lcd = {}
Lcd.__index = Lcd
function LiquidCrystal(rs, en, ...)
  local data = {...}
  if #data ~= 4 and #data ~= 8 then error("LiquidCrystal(rs, en, d4, d5, d6, d7)", 2) end
  return setmetatable({rs = rs, en = en, data = data, control = 0x0C}, Lcd)
end
function Lcd:_put(bits)
  for i, pin in ipairs(self.data) do digitalWrite(pin, (bits >> (i - 1)) & 1) end
  digitalWrite(self.en, HIGH)
  delay(0)
  digitalWrite(self.en, LOW)  -- the display takes the byte as E falls
  delay(0)
end
function Lcd:_send(value, rs)
  value = math.floor(value) & 255
  digitalWrite(self.rs, rs)
  if #self.data == 8 then self:_put(value) else self:_put(value >> 4) self:_put(value & 15) end
end
function Lcd:command(value) self:_send(value, LOW) end
function Lcd:write(value) self:_send(value, HIGH) end
function Lcd:begin(columns, rows)
  pinMode(self.rs, OUTPUT)
  pinMode(self.en, OUTPUT)
  for _, pin in ipairs(self.data) do pinMode(pin, OUTPUT) end
  digitalWrite(self.rs, LOW)
  digitalWrite(self.en, LOW)
  delay(1)
  -- Whatever state the controller is in, three "8-bit" requests bring it to a known one.
  if #self.data == 4 then
    self:_put(3) self:_put(3) self:_put(3) self:_put(2)
    self:command(0x28)
  else
    self:command(0x38) self:command(0x38) self:command(0x38)
  end
  self.control = 0x0C
  self:command(self.control)
  self:command(0x01)
  self:command(0x06)
end
function Lcd:clear() self:command(0x01) end
function Lcd:home() self:command(0x02) end
function Lcd:setCursor(column, row)
  self:command(0x80 + (math.floor(row) == 1 and 0x40 or 0) + math.floor(column))
end
function Lcd:print(value)
  local text = tostring(value)
  for i = 1, #text do self:write(text:byte(i)) end
  return #text
end
function Lcd:_control(bit, on)
  self.control = on and (self.control | bit) or (self.control & ~bit)
  self:command(self.control)
end
function Lcd:display() self:_control(4, true) end
function Lcd:noDisplay() self:_control(4, false) end
function Lcd:cursor() self:_control(2, true) end
function Lcd:noCursor() self:_control(2, false) end
function Lcd:blink() self:_control(1, true) end
function Lcd:noBlink() self:_control(1, false) end
function Lcd:scrollDisplayLeft() self:command(0x18) end
function Lcd:scrollDisplayRight() self:command(0x1C) end
)lua";

// Runs the program: its top level, then setup() once, then loop() for ever.
const char* const kMainLoop = R"(
local program = ...
program()
if type(setup) == "function" then setup() end
if type(loop) ~= "function" then
  while true do delay(1000) end
end
while true do loop() end
)";

}  // namespace

// ---- the Lua side -----------------------------------------------------------

struct Microcontroller::Runtime {
  lua_State* L = nullptr;
  lua_State* thread = nullptr;  // the coroutine the program runs in
  Microcontroller* owner = nullptr;  // the chip this program runs on
  size_t allocated = 0;

  ~Runtime() {
    if (L) lua_close(L);
  }

  static void* allocate(void* self, void* block, size_t oldSize, size_t newSize) {
    Runtime* r = static_cast<Runtime*>(self);
    if (!block) oldSize = 0;  // Lua passes a type tag there for new objects
    if (newSize == 0) {
      r->allocated -= oldSize;
      std::free(block);
      return nullptr;
    }
    if (r->allocated - oldSize + newSize > kMemoryLimit) return nullptr;
    void* fresh = std::realloc(block, newSize);
    if (fresh) r->allocated += newSize - oldSize;
    return fresh;
  }

  // Every function below is called by Lua with this runtime as its first upvalue.
  static Microcontroller& chip(lua_State* L) {
    return *static_cast<Runtime*>(lua_touserdata(L, lua_upvalueindex(1)))->owner;
  }
  static Pin& pin(lua_State* L, int argument) {
    Microcontroller& mc = chip(L);
    const lua_Integer n = luaL_checkinteger(L, argument);
    if (n < 0 || n >= lua_Integer(mc.io_.size())) luaL_error(L, "there is no pin %d on this chip", int(n));
    return mc.io_[size_t(n)];
  }

  static int pinMode(lua_State* L) {
    Pin& p = pin(L, 1);
    const lua_Integer mode = luaL_checkinteger(L, 2);
    p.mode = mode == kOutput ? Mode::Output : mode == kInputPullUp ? Mode::InputPullUp : Mode::Input;
    return 0;
  }
  static int digitalWrite(lua_State* L) {
    Pin& p = pin(L, 1);
    const bool high = lua_isboolean(L, 2) ? lua_toboolean(L, 2) : luaL_checkinteger(L, 2) != 0;
    // As on an Arduino: writing to an input pin switches its pull-up; otherwise the pin is driven.
    if (p.mode == Mode::Input || p.mode == Mode::InputPullUp) {
      p.mode = high ? Mode::InputPullUp : Mode::Input;
    } else {
      p.mode = Mode::Output;
      p.high = high;
    }
    return 0;
  }
  static int digitalRead(lua_State* L) {
    Microcontroller& mc = chip(L);
    const Pin& p = pin(L, 1);
    lua_pushinteger(L, mc.reading_ && mc.isHigh(*mc.reading_, p.physical) ? 1 : 0);
    return 1;
  }
  static int analogRead(lua_State* L) {
    Microcontroller& mc = chip(L);
    const Pin& p = pin(L, 1);
    double fraction = 0.0;
    if (mc.reading_ && mc.supply(*mc.reading_) > 0.0) fraction = mc.volts(*mc.reading_, p.physical) / mc.supply(*mc.reading_);
    lua_pushinteger(L, lua_Integer(std::lround(std::clamp(fraction, 0.0, 1.0) * 1023.0)));
    return 1;
  }
  static int analogWrite(lua_State* L) {
    Pin& p = pin(L, 1);
    p.duty = std::clamp(double(luaL_checknumber(L, 2)) / 255.0, 0.0, 1.0);
    p.mode = Mode::Pwm;
    return 0;
  }
  static int tone(lua_State* L) {
    Pin& p = pin(L, 1);
    p.hertz = std::max(0.0, double(luaL_checknumber(L, 2)));
    p.mode = Mode::Tone;
    return 0;
  }
  static int noTone(lua_State* L) {
    Pin& p = pin(L, 1);
    p.mode = Mode::Output;
    p.high = false;
    return 0;
  }
  // servoWrite(pin, 0..180): a control pulse of 1 to 2 ms every 20 ms, as a hobby servo wants.
  static void servo(Pin& p, double micros) {
    if (p.mode != Mode::Servo) p.servoPhase = 0.0;
    p.mode = Mode::Servo;
    p.servoMicros = std::clamp(micros, 400.0, 2600.0);
  }
  static int servoWrite(lua_State* L) {
    servo(pin(L, 1), 1000.0 + std::clamp(double(luaL_checknumber(L, 2)), 0.0, 180.0) / 180.0 * 1000.0);
    return 0;
  }
  static int servoWriteMicroseconds(lua_State* L) {
    servo(pin(L, 1), double(luaL_checknumber(L, 2)));
    return 0;
  }
  static int servoDetach(lua_State* L) {
    Pin& p = pin(L, 1);
    if (p.mode == Mode::Servo) {
      p.mode = Mode::Output;
      p.high = false;
    }
    return 0;
  }
  // For pulseIn: how many pulses of that level the pin has seen, and the width and start of the last, in microseconds.
  static int pulse(lua_State* L) {
    Pin& p = pin(L, 1);
    const bool high = lua_isboolean(L, 2) ? lua_toboolean(L, 2) : luaL_optinteger(L, 2, 1) != 0;
    p.metering = true;
    const PulseMeter& m = p.meter[high ? 1 : 0];
    lua_pushinteger(L, m.count);
    lua_pushinteger(L, lua_Integer(std::llround(m.micros)));
    lua_pushinteger(L, lua_Integer(m.startedAt * 1e6));
    return 3;
  }
  static int delay(lua_State* L) {
    Microcontroller& mc = chip(L);
    mc.wakeAt_ = mc.clock_ + std::max(0.0, double(luaL_checknumber(L, 1))) / 1000.0;
    return lua_yield(L, 0);  // the chip resumes the program when the time has passed
  }
  static int millis(lua_State* L) {
    lua_pushinteger(L, lua_Integer(chip(L).clock_ * 1e3));
    return 1;
  }
  static int micros(lua_State* L) {
    lua_pushinteger(L, lua_Integer(chip(L).clock_ * 1e6));
    return 1;
  }
  static int print(lua_State* L) {
    Microcontroller& mc = chip(L);
    std::string line;
    for (int i = 1; i <= lua_gettop(L); ++i) {
      if (i > 1) line += "  ";
      line += luaL_tolstring(L, i, nullptr);
      lua_pop(L, 1);
    }
    mc.console_.push_back(line);
    if (mc.console_.size() > kConsoleLines) mc.console_.erase(mc.console_.begin());
    return 0;
  }

  static int attachInterrupt(lua_State* L) {
    Pin& p = pin(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const lua_Integer trigger = luaL_optinteger(L, 3, kChange);
    if (p.handler >= 0) luaL_unref(L, LUA_REGISTRYINDEX, p.handler);
    lua_pushvalue(L, 2);
    p.handler = luaL_ref(L, LUA_REGISTRYINDEX);
    p.trigger = int(trigger);
    return 0;
  }
  static int detachInterrupt(lua_State* L) {
    Pin& p = pin(L, 1);
    if (p.handler >= 0) luaL_unref(L, LUA_REGISTRYINDEX, p.handler);
    p.handler = -1;
    return 0;
  }
  // serialWrite(pin, 65) or serialWrite(pin, "text"): queued, and sent a bit at a time.
  static int serialWrite(lua_State* L) {
    Pin& p = pin(L, 1);
    if (lua_type(L, 2) == LUA_TNUMBER) {
      p.sending.push_back(static_cast<unsigned char>(luaL_checkinteger(L, 2) & 0xFF));
    } else {
      size_t length = 0;
      const char* text = luaL_checklstring(L, 2, &length);
      for (size_t i = 0; i < length; ++i) p.sending.push_back(static_cast<unsigned char>(text[i]));
    }
    // A line that was not serial before must first be seen idling high, or the first start bit has no edge.
    if (p.mode != Mode::SerialOut) p.sendStep = -1 - 3 * kSerialBitSteps;
    p.mode = Mode::SerialOut;
    return 0;
  }
  static int serialAvailable(lua_State* L) {
    Pin& p = pin(L, 1);
    p.listening = true;
    lua_pushinteger(L, lua_Integer(p.received.size()));
    return 1;
  }
  // The next byte received, or -1 if there is none yet.
  static int serialRead(lua_State* L) {
    Pin& p = pin(L, 1);
    p.listening = true;
    if (p.received.empty()) {
      lua_pushinteger(L, -1);
    } else {
      lua_pushinteger(L, p.received.front());
      p.received.pop_front();
    }
    return 1;
  }

  // An interrupt handler runs to its end at once, so it must be short.
  static void handlerTooSlow(lua_State* L, lua_Debug*) { luaL_error(L, "an interrupt handler ran too long"); }
  // Calls the Lua function behind a registry reference. Returns an error, or an empty string.
  std::string call(int reference) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, reference);
    lua_sethook(L, handlerTooSlow, LUA_MASKCOUNT, kHandlerInstructions);
    const int status = lua_pcall(L, 0, 0, 0);
    lua_sethook(L, nullptr, 0, 0);
    if (status == LUA_OK) return "";
    const char* message = lua_tostring(L, -1);
    std::string text = message ? message : "error in an interrupt handler";
    lua_pop(L, 1);
    return text;
  }

  // Called by Lua every so many instructions: time for the circuit to catch up.
  static void outOfBudget(lua_State* L, lua_Debug*) { lua_yield(L, 0); }

  void define(Microcontroller&, const char* name, lua_CFunction function) {
    lua_pushlightuserdata(L, this);
    lua_pushcclosure(L, function, 1);
    lua_setglobal(L, name);
  }
  void define(const char* name, lua_Integer value) {
    lua_pushinteger(L, value);
    lua_setglobal(L, name);
  }

  // Loads the program. Returns the error, or an empty string.
  std::string start(Microcontroller& mc) {
    owner = &mc;
    L = lua_newstate(allocate, this);
    if (!L) return "out of memory";
    // Only what a microcontroller would have: no files, no operating system.
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L, 4);
    for (const char* unsafe : {"dofile", "loadfile", "load", "require", "collectgarbage"}) {
      lua_pushnil(L);
      lua_setglobal(L, unsafe);
    }

    define(mc, "pinMode", pinMode);
    define(mc, "digitalWrite", digitalWrite);
    define(mc, "digitalRead", digitalRead);
    define(mc, "analogRead", analogRead);
    define(mc, "analogWrite", analogWrite);
    define(mc, "tone", tone);
    define(mc, "noTone", noTone);
    define(mc, "delay", delay);
    define(mc, "millis", millis);
    define(mc, "micros", micros);
    define(mc, "print", print);
    define(mc, "attachInterrupt", attachInterrupt);
    define(mc, "detachInterrupt", detachInterrupt);
    define(mc, "serialWrite", serialWrite);
    define(mc, "serialAvailable", serialAvailable);
    define(mc, "serialRead", serialRead);
    define(mc, "servoWrite", servoWrite);
    define(mc, "servoWriteMicroseconds", servoWriteMicroseconds);
    define(mc, "servoDetach", servoDetach);
    define(mc, "__pulse", pulse);
    define("RISING", kRising);
    define("FALLING", kFalling);
    define("CHANGE", kChange);
    define("HIGH", 1);
    define("LOW", 0);
    define("INPUT", kInput);
    define("OUTPUT", kOutput);
    define("INPUT_PULLUP", kInputPullUp);
    for (const auto& [name, number] : mc.layout_.names) define(name.c_str(), number);

    if (luaL_dostring(L, kPrelude) != LUA_OK) return lua_tostring(L, -1);

    thread = lua_newthread(L);  // stays on L's stack, so it is not collected
    if (luaL_loadstring(thread, kMainLoop) != LUA_OK) return lua_tostring(thread, -1);
    if (luaL_loadbuffer(thread, mc.program_.data(), mc.program_.size(), "program") != LUA_OK) return lua_tostring(thread, -1);
    lua_sethook(thread, outOfBudget, LUA_MASKCOUNT, kInstructionsPerStep);
    return "";
  }

  // Runs the program until it pauses. Returns an error, "finished", or an empty string while it is still going.
  std::string resume(bool first) {
    int results = 0;
    const int status = lua_resume(thread, L, first ? 1 : 0, &results);
    if (status == LUA_YIELD) {
      lua_pop(thread, results);
      return "";
    }
    if (status == LUA_OK) return "finished";
    const char* message = lua_tostring(thread, -1);
    return message ? message : "error";
  }
};

// ---- the chip ---------------------------------------------------------------

Microcontroller::Layout Microcontroller::small() {
  // ATtiny85: 1 RESET, 2 D3, 3 D4, 4 GND, 5 D0, 6 D1, 7 D2, 8 VCC.
  return {8, 4, {5, 6, 7, 2, 3}, {{"A1", 2}, {"A2", 4}, {"A3", 3}}};
}

Microcontroller::Layout Microcontroller::big() {
  // ATmega328: D0-D4 on pins 2-6, D5-D13 on pins 11-19, A0-A5 (also D14-D19) on pins 23-28. 7 VCC, 8 GND.
  Layout l{7, 8, {2, 3, 4, 5, 6, 11, 12, 13, 14, 15, 16, 17, 18, 19, 23, 24, 25, 26, 27, 28}, {}};
  for (int i = 0; i < 6; ++i) l.names.push_back({"A" + std::to_string(i), 14 + i});
  return l;
}

Microcontroller::Layout Microcontroller::nano() {
  // Arduino Nano, numbered as a DIP: 1 TX1 (D1), 2 RX0 (D0), 3 RST, 4 GND, 5-15 D2-D12, then back up the
  // other side 16 D13, 17 3V3, 18 AREF, 19-26 A0-A7, 27 5V, 28 RST, 29 GND, 30 VIN. It runs from its 5V pin.
  Layout l{27, 29, {2, 1}, {}};
  for (int d = 2; d <= 13; ++d) l.digital.push_back(d + 3);
  for (int a = 0; a < 8; ++a) {
    l.digital.push_back(19 + a);
    l.names.push_back({"A" + std::to_string(a), 14 + a});
  }
  return l;
}

Microcontroller::Microcontroller(Layout layout, std::vector<NodeId> pins, std::string program)
    : Chip(std::move(pins), layout.supplyPin, layout.groundPin), layout_(std::move(layout)), program_(std::move(program)) {
  outputOhms_ = 25.0;
  quiescentOhms_ = 2000.0;  // a few milliamps of its own
  for (int physical : layout_.digital) {
    Pin p;
    p.physical = physical;
    io_.push_back(p);
    addOutput(physical, false);
    drive(physical, false);  // every pin starts as an input
  }
}

Microcontroller::~Microcontroller() = default;

void Microcontroller::restart() {
  for (Pin& p : io_) {
    const int physical = p.physical;
    p = Pin{};
    p.physical = physical;
  }
  console_.clear();
  error_.clear();
  clock_ = wakeAt_ = 0.0;
  runtime_ = std::make_unique<Runtime>();
  error_ = runtime_->start(*this);
  fresh_ = true;
}

void Microcontroller::inherit(Chip& old) {
  Microcontroller* same = dynamic_cast<Microcontroller*>(&old);
  if (!same || same->program_ != program_ || same->io_.size() != io_.size()) return;  // a new program starts from the top
  inheritBase(old);
  io_ = std::move(same->io_);
  runtime_ = std::move(same->runtime_);
  if (runtime_) runtime_->owner = this;
  console_ = std::move(same->console_);
  error_ = same->error_;
  wasPowered_ = same->wasPowered_;
  fresh_ = same->fresh_;
  clock_ = same->clock_;
  wakeAt_ = same->wakeAt_;
}

void Microcontroller::update(const Solution& sol, double dt) {
  if (!wasPowered_) restart();  // power has just arrived
  wasPowered_ = true;
  clock_ += dt;
  reading_ = &sol;
  if (error_.empty() && !fresh_) watchPins(sol, dt);
  if (error_.empty() && clock_ >= wakeAt_) {
    error_ = runtime_->resume(fresh_);  // the first time, this passes the program to the main loop
    fresh_ = false;
  }
  reading_ = nullptr;
  applyOutputs(dt);
}

// Once a step, before the program runs: receive serial bits and call interrupt handlers.
void Microcontroller::watchPins(const Solution& sol, double dt) {
  for (Pin& p : io_) {
    const bool level = isHigh(sol, p.physical);
    if (p.metering) {
      const double fraction = std::clamp(volts(sol, p.physical) / supply(sol), 0.0, 1.0);
      for (int which = 0; which < 2; ++which) {
        PulseMeter& m = p.meter[which];
        const double part = which == 1 ? fraction : 1.0 - fraction;  // how much of this step was at that level
        if (m.in) {
          m.sum += part;
          if (part <= 0.5) {  // over; a last step partly at the level has been counted for that part
            m.in = false;
            ++m.count;
            m.micros = m.sum * dt * 1e6;
            m.startedAt = m.began;
          }
        } else if (part <= 0.5) {
          m.armed = true;  // seen away from the level, so the next pulse is a whole one
        } else if (m.armed) {
          m.in = true;
          m.sum = part;
          m.began = clock_;
        }
      }
    }
    if (p.listening) {
      if (p.receiveStep < 0) {
        if (p.was && !level) {  // the start bit begins
          p.receiveStep = 0;
          p.receiveByte = 0;
        }
      } else {
        ++p.receiveStep;
        // Sample each data bit in its middle, then check the stop bit.
        for (int bit = 0; bit < 8; ++bit)
          if (p.receiveStep == kSerialBitSteps * (bit + 1) + kSerialBitSteps / 2 && level) p.receiveByte |= 1u << bit;
        if (p.receiveStep >= kSerialBitSteps * 9 + kSerialBitSteps / 2) {
          if (level) p.received.push_back(static_cast<unsigned char>(p.receiveByte));  // a low stop bit: not a byte
          if (p.received.size() > 256) p.received.pop_front();
          p.receiveStep = -1;
        }
      }
    }
    const bool rose = level && !p.was, fell = !level && p.was;
    p.was = level;
    if (p.handler >= 0 && ((rose && p.trigger != kFalling) || (fell && p.trigger != kRising))) {
      error_ = runtime_->call(p.handler);
      if (!error_.empty()) return;
    }
  }
}

// Turns each pin's mode into what the Chip base drives.
void Microcontroller::applyOutputs(double dt) {
  for (Pin& p : io_) {
    if (p.mode == Mode::Servo) {
      // High from the start of each 20 ms frame for the pulse's width. A step is 0.1 ms, far coarser than a
      // servo resolves, so the step the pulse ends in is driven to the fraction of it the pulse covers:
      // the area under the pulse is right, and that is what the servo measures.
      drive(p.physical, true);
      setLevel(p.physical, std::clamp((p.servoMicros * 1e-6 - p.servoPhase) / dt, 0.0, 1.0));
      p.servoPhase += dt;
      if (p.servoPhase >= 0.020 - 1e-9) p.servoPhase = 0.0;
      continue;
    }
    const bool driven = p.mode != Mode::Input && p.mode != Mode::InputPullUp;
    drive(p.physical, driven);
    bool high = p.high;
    if (p.mode == Mode::SerialOut) {
      // The line idles high. A byte is a low start bit, eight data bits lowest first, and a high stop bit.
      high = true;
      if (p.sendStep < -1) ++p.sendStep;  // still idling before the first byte
      else if (p.sendStep < 0 && !p.sending.empty()) p.sendStep = 0;
      if (p.sendStep >= 0) {
        const int bit = p.sendStep / kSerialBitSteps;
        high = bit == 0 ? false : bit == 9 ? true : (p.sending.front() >> (bit - 1)) & 1;
        if (++p.sendStep == 10 * kSerialBitSteps) {
          p.sending.pop_front();
          p.sendStep = -1;
        }
      }
    }
    if (p.mode == Mode::Pwm) high = std::fmod(clock_ * kPwmHertz, 1.0) < p.duty;
    if (p.mode == Mode::Tone) high = p.hertz > 0.0 && std::fmod(clock_ * p.hertz, 1.0) < 0.5;
    set(p.physical, high);
  }
}

void Microcontroller::stamp(StampContext& ctx) {
  Chip::stamp(ctx);
  if (!powered()) {
    wasPowered_ = false;  // next time power arrives, the program starts over
    return;
  }
  for (const Pin& p : io_)
    if (p.mode == Mode::InputPullUp) ctx.sys.conductance(node(p.physical), supplyNode(), 1.0 / kPullUpOhms);
}

std::string Microcontroller::state() const {
  if (!powered()) return "no power";
  if (error_.empty()) return "running";
  if (error_ == "finished") return "program ended";
  return "error: " + error_;
}

}  // namespace bsim
