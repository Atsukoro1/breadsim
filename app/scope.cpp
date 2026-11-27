#include "scope.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "bsim/board/storage.hpp"
#include "picking.hpp"
#include "style.hpp"

using namespace bsim;

namespace {

constexpr double kTimeBases[] = {0.2e-3, 0.5e-3, 1e-3, 2e-3, 5e-3, 10e-3, 20e-3, 50e-3, 100e-3, 200e-3};  // seconds per division
constexpr int kTimeBaseCount = int(sizeof kTimeBases / sizeof kTimeBases[0]);
constexpr int kColumns = 10, kRows = 8;  // divisions
const Color kScreen = {10, 14, 16, 255}, kGrid = {44, 62, 60, 255};

// Where the trace crosses its middle going up, with a little hysteresis so noise does not count.
std::vector<size_t> risingCrossings(const std::vector<float>& v, size_t from, size_t to, float low, float high) {
  std::vector<size_t> out;
  const float span = high - low;
  if (span < 0.05f) return out;  // flat: nothing repeats
  const float mid = (low + high) / 2, arm = mid - 0.15f * span;
  bool armed = false;
  for (size_t i = from; i < to; ++i) {
    if (v[i] < arm) armed = true;
    else if (armed && v[i] >= mid) {
      out.push_back(i);
      armed = false;
    }
  }
  return out;
}

std::string volts(double v) { return TextFormat("%.2f V", std::fabs(v) < 0.005 ? 0.0 : v); }

std::string hertz(double f) {
  if (f <= 0) return "-";
  return f >= 1000 ? TextFormat("%.2f kHz", f / 1000) : TextFormat(f >= 100 ? "%.0f Hz" : "%.1f Hz", f);
}

}  // namespace

Color Scope::colourOf(int channel) { return channel == 0 ? Color{255, 204, 72, 255} : Color{104, 200, 255, 255}; }

double Scope::secondsPerDivision() const {
  if (timeBase_ >= 0) return kTimeBases[timeBase_];
  // Automatic: the shortest time base that still shows two whole cycles of the first repeating channel.
  for (int ch = 0; ch < BoardModel::kProbes; ++ch) {
    const double f = reading(ch).hertz;
    if (f <= 0) continue;
    for (double base : kTimeBases)
      if (base * kColumns >= 2.2 / f) return base;
    return kTimeBases[kTimeBaseCount - 1];
  }
  return 5e-3;
}

Rectangle Scope::rect() const {
  const float W = float(GetScreenWidth());
  const float w = std::min(470.0f, W - 36.0f);
  return {W - 18 - w, 84, w, 390};
}

void Scope::handleKeys() {
  // The first press takes over from the automatic choice, starting from what it had picked.
  int current = timeBase_;
  for (int i = 0; current < 0 && i < kTimeBaseCount; ++i)
    if (kTimeBases[i] == secondsPerDivision()) current = i;
  if (IsKeyPressed(KEY_COMMA)) timeBase_ = std::max(0, current - 1);
  if (IsKeyPressed(KEY_PERIOD)) timeBase_ = std::min(kTimeBaseCount - 1, current + 1);
  if (IsKeyPressed(KEY_SLASH)) timeBase_ = -1;
}

bool Scope::clickBench(const Camera3D& camera, Vector2 mouse) {
  if (!open || pick::hitAt(model_, camera, mouse).id >= 0) return false;  // a click on a part selects it, as always
  const std::optional<HoleRef> hole = pick::holeAt(model_, camera, mouse);
  if (!hole) return false;
  const int channel = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) ? 1 : 0;
  const std::optional<HoleRef> was = model_.probe(channel);
  model_.setProbe(channel, was && *was == *hole ? std::nullopt : hole);
  return true;
}

Scope::Reading Scope::reading(int channel) const {
  Reading r;
  const std::optional<HoleRef> hole = model_.probe(channel);
  const std::vector<float>& v = model_.probeTrace(channel);
  if (!hole || v.empty()) return r;
  r.connected = model_.holeVoltage(*hole).has_value();
  // Figures over one second at most, so that slow signals still give a frequency.
  const size_t n = v.size(), from = n - std::min(n, size_t(std::lround(1.0 / model_.stepSeconds())));
  r.now = v.back();
  r.low = r.high = v[from];
  double sum = 0;
  for (size_t i = from; i < n; ++i) {
    r.low = std::min(r.low, double(v[i]));
    r.high = std::max(r.high, double(v[i]));
    sum += v[i];
  }
  r.mean = sum / double(n - from);
  const std::vector<size_t> edges = risingCrossings(v, from, n, float(r.low), float(r.high));
  if (edges.size() >= 2) {
    r.hertz = double(edges.size() - 1) / (double(edges.back() - edges.front()) * model_.stepSeconds());
    size_t above = 0;
    const float mid = float(r.low + r.high) / 2;
    for (size_t i = edges.front(); i < edges.back(); ++i) above += v[i] >= mid;
    r.duty = double(above) / double(edges.back() - edges.front());
  }
  return r;
}

void Scope::draw() const {
  if (!open) return;
  const Rectangle panel = rect();
  ui::fillRound(panel, 10, {24, 27, 34, 244});
  ui::strokeRound(panel, 10, 2, ui::kSlotEdge);
  g_.text("Scope", panel.x + 14, panel.y + 10, 17, ui::kText, true);
  const char* base = TextFormat(secondsPerDivision() < 1e-3 ? "%.1f ms / div%s" : "%.0f ms / div%s", secondsPerDivision() * 1e3,
                                timeBase_ < 0 ? "  (auto)" : "");
  g_.text(base, panel.x + panel.width - 14 - g_.width(base, 13), panel.y + 13, 13, ui::kDim);

  const Rectangle screen = {panel.x + 14, panel.y + 38, panel.width - 28, 190};
  DrawRectangleRec(screen, kScreen);
  for (int i = 0; i <= kColumns; ++i) {
    const float x = std::round(screen.x + screen.width * float(i) / kColumns);
    DrawLineEx({x, screen.y}, {x, screen.y + screen.height}, 1, kGrid);
  }
  for (int i = 0; i <= kRows; ++i) {
    const float y = std::round(screen.y + screen.height * float(i) / kRows);
    DrawLineEx({screen.x, y}, {screen.x + screen.width, y}, 1, kGrid);
  }

  // How many samples fill the screen, and where the picture starts: at a rising edge of the
  // first connected channel, so that a repeating signal stands still.
  const size_t window = size_t(std::max(2.0, std::round(secondsPerDivision() * kColumns / model_.stepSeconds())));
  size_t length = 0;
  for (int ch = 0; ch < BoardModel::kProbes; ++ch)
    if (model_.probe(ch)) length = length ? std::min(length, model_.probeTrace(ch).size()) : model_.probeTrace(ch).size();
  size_t start = length > window ? length - window : 0;
  float low = -0.2f, high = 1.0f;
  bool any = false;
  for (int ch = 0; ch < BoardModel::kProbes; ++ch) {
    if (!model_.probe(ch)) continue;
    const std::vector<float>& v = model_.probeTrace(ch);
    const size_t offset = v.size() - length;  // channels set at different times have different lengths
    for (size_t i = start; i < length; ++i) {
      low = any ? std::min(low, v[offset + i]) : std::min(-0.2f, v[offset + i]);
      high = any ? std::max(high, v[offset + i]) : std::max(1.0f, v[offset + i]);
      any = true;
    }
  }
  for (int ch = 0; ch < BoardModel::kProbes && length > window; ++ch) {
    if (!model_.probe(ch)) continue;
    const std::vector<float>& v = model_.probeTrace(ch);
    const size_t offset = v.size() - length, from = length > 3 * window ? length - 3 * window : 0;
    float lo = v[offset + from], hi = lo;
    for (size_t i = from; i < length; ++i) lo = std::min(lo, v[offset + i]), hi = std::max(hi, v[offset + i]);
    std::vector<float> part(v.begin() + long(offset), v.end());
    const std::vector<size_t> edges = risingCrossings(part, from, length - window, lo, hi);
    if (!edges.empty()) {
      start = edges.back();
      break;
    }
  }

  // The vertical scale: the smallest round volts per division that fits everything.
  double perDivision = 0.1;
  for (double step : {0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0})
    if ((perDivision = step) * kRows >= double(high) - std::floor(double(low) / step) * step) break;
  const double bottom = std::floor(double(low) / perDivision) * perDivision, top = bottom + perDivision * kRows;
  auto yOf = [&](float volt) { return screen.y + screen.height * float((top - double(volt)) / (top - bottom)); };
  if (bottom < 0 && top > 0) DrawLineEx({screen.x, yOf(0)}, {screen.x + screen.width, yOf(0)}, 1, {90, 120, 116, 255});

  BeginScissorMode(int(screen.x), int(screen.y), int(screen.width), int(screen.height));
  for (int ch = 0; ch < BoardModel::kProbes; ++ch) {
    if (!model_.probe(ch)) continue;
    const std::vector<float>& v = model_.probeTrace(ch);
    const size_t offset = v.size() - length, end = std::min(length, start + window);
    if (end < start + 2) continue;
    Vector2 previous{};
    for (size_t i = start; i < end; ++i) {
      const Vector2 point = {screen.x + screen.width * float(i - start) / float(window - 1), yOf(v[offset + i])};
      if (i > start) DrawLineEx(previous, point, 2, colourOf(ch));
      previous = point;
    }
  }
  EndScissorMode();
  const char* scale = TextFormat("%.1f V / div   %.1f to %.1f V", perDivision, bottom, top);
  g_.text(scale, screen.x, screen.y + screen.height + 5, 12, ui::kDim);

  // ---- the readouts: one column per channel, as a voltmeter and a frequency counter ----
  float y = screen.y + screen.height + 28;
  const float column = (panel.width - 28) / 2;
  Reading readings[BoardModel::kProbes];
  for (int ch = 0; ch < BoardModel::kProbes; ++ch) {
    const float x = panel.x + 14 + column * float(ch);
    const std::optional<HoleRef> hole = model_.probe(ch);
    const Reading r = readings[ch] = reading(ch);
    DrawRectangleRec({x, y + 3, 10, 10}, colourOf(ch));
    if (!hole) {
      g_.text(ch == 0 ? "click a hole" : "Shift + click a hole", x + 16, y, 13, ui::kDim);
      continue;
    }
    g_.text(TextFormat("%s   %s", holeToText(*hole).c_str(), r.connected ? volts(r.now).c_str() : "not connected"), x + 16, y, 14,
            ui::kText, true);
    if (!r.connected) continue;
    g_.text(TextFormat("%s to %s", volts(r.low).c_str(), volts(r.high).c_str()), x, y + 22, 13, ui::kDim);
    g_.text(TextFormat("average %s", volts(r.mean).c_str()), x, y + 40, 13, ui::kDim);
    if (r.hertz > 0) g_.text(TextFormat("%s   on %.0f %%", hertz(r.hertz).c_str(), r.duty * 100), x, y + 58, 13, ui::kText);
    else g_.text("steady", x, y + 58, 13, ui::kDim);
  }
  y += 82;
  if (readings[0].connected && readings[1].connected) {
    const char* between = TextFormat("between the probes   %s", volts(readings[0].now - readings[1].now).c_str());
    g_.text(between, panel.x + 14, y, 13, ui::kText);
  }
  const std::string keys = g_.fit(",  .   time base     /   auto     click a probe's hole to take it away", 12, panel.width - 28);
  g_.text(keys.c_str(), panel.x + 14, panel.y + panel.height - 21, 12, {120, 126, 140, 255});
}
