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

  // Every function below is called by Lua with the chip as its first upvalue.
  static Microcontroller& chip(lua_State* L) {
    return *static_cast<Microcontroller*>(lua_touserdata(L, lua_upvalueindex(1)));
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

  // Called by Lua every so many instructions: time for the circuit to catch up.
  static void outOfBudget(lua_State* L, lua_Debug*) { lua_yield(L, 0); }

  void define(Microcontroller& mc, const char* name, lua_CFunction function) {
    lua_pushlightuserdata(L, &mc);
    lua_pushcclosure(L, function, 1);
    lua_setglobal(L, name);
  }
  void define(const char* name, lua_Integer value) {
    lua_pushinteger(L, value);
    lua_setglobal(L, name);
  }

  // Loads the program. Returns the error, or an empty string.
  std::string start(Microcontroller& mc) {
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
    define("HIGH", 1);
    define("LOW", 0);
    define("INPUT", kInput);
    define("OUTPUT", kOutput);
    define("INPUT_PULLUP", kInputPullUp);
    for (const auto& [name, number] : mc.layout_.names) define(name.c_str(), number);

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
  for (Pin& p : io_) p = Pin{p.physical};
  console_.clear();
  error_.clear();
  clock_ = wakeAt_ = 0.0;
  runtime_ = std::make_unique<Runtime>();
  error_ = runtime_->start(*this);
  fresh_ = true;
}

void Microcontroller::update(const Solution& sol, double dt) {
  if (!wasPowered_) restart();  // power has just arrived
  wasPowered_ = true;
  clock_ += dt;
  if (error_.empty() && clock_ >= wakeAt_) {
    reading_ = &sol;
    error_ = runtime_->resume(fresh_);  // the first time, this passes the program to the main loop
    fresh_ = false;
    reading_ = nullptr;
  }
  applyOutputs();
}

// Turns each pin's mode into what the Chip base drives.
void Microcontroller::applyOutputs() {
  for (const Pin& p : io_) {
    const bool driven = p.mode == Mode::Output || p.mode == Mode::Pwm || p.mode == Mode::Tone;
    drive(p.physical, driven);
    bool high = p.high;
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
