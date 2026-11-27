#include "code_editor.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include "style.hpp"

using namespace bsim;

namespace {

constexpr float kPad = 18.0f, kGutter = 46.0f, kSideWidth = 300.0f, kTitle = 46.0f, kFooter = 34.0f;
const Color kPaper = {12, 14, 18, 255}, kKeyword = {255, 204, 72, 255}, kComment = {120, 160, 126, 255};
const Color kString = {150, 200, 255, 255}, kNumber = {236, 150, 120, 255}, kBuiltIn = {126, 232, 190, 255};

bool held(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }
bool control() { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER); }

bool isWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

bool oneOf(const std::string& word, std::initializer_list<const char*> list) {
  return std::any_of(list.begin(), list.end(), [&](const char* w) { return word == w; });
}

Color colourOf(const std::string& word) {
  if (oneOf(word, {"function", "end", "if", "then", "else", "elseif", "while", "do", "for", "in", "local", "return", "and", "or",
                   "not", "true", "false", "nil", "repeat", "until", "break"}))
    return kKeyword;
  if (oneOf(word, {"pinMode", "digitalWrite", "digitalRead", "analogRead", "analogWrite", "tone", "noTone", "delay", "millis",
                   "micros", "print", "HIGH", "LOW", "INPUT", "OUTPUT", "INPUT_PULLUP", "setup", "loop"}))
    return kBuiltIn;
  if (!word.empty() && std::isdigit(static_cast<unsigned char>(word[0]))) return kNumber;
  return ui::kText;
}

// Lua names the program in its messages: `[string "program"]:3: ...` reads better as `line 3: ...`.
std::string plain(std::string state) {
  const std::string tag = "[string \"program\"]:";
  for (size_t at; (at = state.find(tag)) != std::string::npos;) state.replace(at, tag.size(), "line ");
  return state;
}

// The line an error message points at, or -1.
int errorLine(const std::string& state) {
  const size_t at = state.find("line ");
  return state.rfind("error", 0) == 0 && at != std::string::npos ? std::atoi(state.c_str() + at + 5) : -1;
}

// Breaks text into lines no wider than `width`, at spaces where it can.
std::vector<std::string> wrap(const gfx::Renderer& g, const std::string& text, float size, float width) {
  std::vector<std::string> out;
  std::string current;
  size_t i = 0;
  while (i < text.size()) {
    size_t end = text.find(' ', i);
    if (end == std::string::npos) end = text.size();
    std::string word = text.substr(i, end - i);
    i = end + 1;
    while (g.width(word.c_str(), size) > width && word.size() > 1) {  // one word longer than a line: cut it
      size_t n = word.size();
      while (n > 1 && g.width(word.substr(0, n).c_str(), size) > width) --n;
      if (!current.empty()) out.push_back(current);
      current.clear();
      out.push_back(word.substr(0, n));
      word.erase(0, n);
    }
    const std::string tried = current.empty() ? word : current + " " + word;
    if (g.width(tried.c_str(), size) > width && !current.empty()) {
      out.push_back(current);
      current = word;
    } else {
      current = tried;
    }
  }
  if (!current.empty()) out.push_back(current);
  return out;
}

}  // namespace

// ---- the text ---------------------------------------------------------------

bool CodeEditor::show(int partId) {
  const Part* p = model_.find(partId);
  if (!p || p->kind != PartKind::Chip || model_.entryOf(*p)->chip != ChipType::Microcontroller) return false;
  part_ = partId;
  setText(p->code);
  changed_ = false;
  open = true;
  return true;
}

void CodeEditor::close() {
  if (open && changed_) upload();
  open = false;
}

void CodeEditor::upload() {
  model_.setCode(part_, text());
  changed_ = false;
}

void CodeEditor::setText(const std::string& text) {
  lines_.assign(1, "");
  row_ = column_ = top_ = left_ = 0;
  anchor_.reset();
  rawInsert(text);
  row_ = column_ = top_ = left_ = 0;
  undo_.clear();
  redo_.clear();
  finding_ = false;
}

// ---- undo, selection, find --------------------------------------------------

void CodeEditor::remember(bool typing) {
  const double now = GetTime();
  const bool joins = typing && !undo_.empty() && now - lastTyped_ < 0.8;
  lastTyped_ = typing ? now : -10.0;
  if (joins) return;
  undo_.push_back({lines_, {row_, column_}});
  if (undo_.size() > 200) undo_.erase(undo_.begin());
  redo_.clear();
}

void CodeEditor::undo() {
  if (undo_.empty()) return;
  redo_.push_back({lines_, {row_, column_}});
  lines_ = undo_.back().lines;
  anchor_.reset();
  moveTo(undo_.back().cursor.row, undo_.back().cursor.column);
  undo_.pop_back();
  lastTyped_ = -10.0;
  changed_ = true;
}

void CodeEditor::redo() {
  if (redo_.empty()) return;
  undo_.push_back({lines_, {row_, column_}});
  lines_ = redo_.back().lines;
  anchor_.reset();
  moveTo(redo_.back().cursor.row, redo_.back().cursor.column);
  redo_.pop_back();
  changed_ = true;
}

void CodeEditor::selection(Position& from, Position& to) const {
  const Position cursor{row_, column_}, other = anchor_.value_or(cursor);
  from = std::min(cursor, other);
  to = std::max(cursor, other);
}

std::string CodeEditor::selectedText() const {
  if (!hasSelection()) return "";
  Position from, to;
  selection(from, to);
  std::string out;
  for (int row = from.row; row <= to.row; ++row) {
    const std::string& l = lines_[size_t(row)];
    const size_t a = row == from.row ? size_t(from.column) : 0, b = row == to.row ? size_t(to.column) : l.size();
    out += l.substr(a, b - a);
    if (row < to.row) out += "\n";
  }
  return out;
}

void CodeEditor::deleteSelection() {
  if (!hasSelection()) {
    anchor_.reset();
    return;
  }
  Position from, to;
  selection(from, to);
  lines_[size_t(from.row)] = lines_[size_t(from.row)].substr(0, size_t(from.column)) + lines_[size_t(to.row)].substr(size_t(to.column));
  lines_.erase(lines_.begin() + from.row + 1, lines_.begin() + to.row + 1);
  anchor_.reset();
  row_ = from.row;
  column_ = from.column;
  changed_ = true;
  keepCursorVisible();
}

void CodeEditor::selectAll() {
  anchor_ = Position{0, 0};
  moveTo(int(lines_.size()) - 1, 1 << 20, true);
}

bool CodeEditor::find(const std::string& query, bool forward) {
  if (query.empty()) return false;
  const int count = int(lines_.size());
  Position from, to;
  selection(from, to);
  // Start just past the current match (or cursor) and go round once.
  for (int step = 0; step <= count; ++step) {
    const int row = ((forward ? from.row + step : from.row - step) % count + count) % count;
    const std::string& l = lines_[size_t(row)];
    size_t at;
    if (forward) at = l.find(query, step == 0 ? size_t(from.column) + (hasSelection() ? 1 : 0) : 0);
    else at = step == 0 ? (from.column > 0 ? l.rfind(query, size_t(from.column) - 1) : std::string::npos) : l.rfind(query);
    if (at == std::string::npos) continue;
    anchor_ = Position{row, int(at)};
    moveTo(row, int(at + query.size()), true);
    return true;
  }
  return false;
}

void CodeEditor::insert(const std::string& text) {
  remember(text.size() == 1 && text != "\n" && !hasSelection());
  deleteSelection();
  rawInsert(text);
}

std::string CodeEditor::text() const {
  std::string out;
  for (const std::string& l : lines_) out += l + "\n";
  return out;
}

void CodeEditor::rawInsert(const std::string& text) {
  for (char c : text) {
    if (c == '\n') {
      line().insert(size_t(column_), "");
      const std::string rest = line().substr(size_t(column_));
      line().erase(size_t(column_));
      lines_.insert(lines_.begin() + row_ + 1, rest);
      ++row_;
      column_ = 0;
    } else if (c == '\t') {
      line().insert(size_t(column_), "  ");
      column_ += 2;
    } else if (c >= 32 && c < 127) {
      line().insert(size_t(column_), 1, c);
      ++column_;
    }
  }
  // A program that ends in a newline should not grow an empty line each time it is opened.
  if (text.size() > 1 && text.back() == '\n' && row_ == int(lines_.size()) - 1 && lines_.back().empty() && lines_.size() > 1) {
    lines_.pop_back();
    --row_;
    column_ = int(line().size());
  }
  changed_ = true;
  keepCursorVisible();
}

// Enter: the new line starts as far in as the one above, and one step further after a line that opens a block.
void CodeEditor::newLine() {
  const std::string before = line().substr(0, size_t(column_));
  size_t indent = before.find_first_not_of(' ');
  if (indent == std::string::npos) indent = before.size();
  size_t last = before.find_last_not_of(' ');
  const std::string tail = last == std::string::npos ? "" : before.substr(0, last + 1);
  auto endsWith = [&](const char* word) {
    const size_t n = std::strlen(word);
    return tail.size() >= n && tail.compare(tail.size() - n, n, word) == 0 && (tail.size() == n || !isWord(tail[tail.size() - n - 1]));
  };
  const bool opens = endsWith("then") || endsWith("do") || endsWith("else") || endsWith("repeat") ||
                     (before.find("function") != std::string::npos && !tail.empty() && tail.back() == ')');
  insert("\n" + std::string(indent + (opens ? 2 : 0), ' '));
}

void CodeEditor::erase(bool forward) {
  remember();
  if (hasSelection()) {
    deleteSelection();
    return;
  }
  anchor_.reset();
  if (forward) {
    if (column_ < int(line().size())) {
      line().erase(size_t(column_), 1);
    } else if (row_ + 1 < int(lines_.size())) {
      line() += lines_[size_t(row_) + 1];
      lines_.erase(lines_.begin() + row_ + 1);
    } else {
      return;
    }
  } else if (column_ > 0) {
    // In the indent, backspace takes a whole step.
    const bool inIndent = line().find_first_not_of(' ') >= size_t(column_);
    const int n = inIndent && column_ % 2 == 0 ? 2 : 1;
    line().erase(size_t(column_ - n), size_t(n));
    column_ -= n;
  } else if (row_ > 0) {
    column_ = int(lines_[size_t(row_) - 1].size());
    lines_[size_t(row_) - 1] += line();
    lines_.erase(lines_.begin() + row_);
    --row_;
  } else {
    return;
  }
  changed_ = true;
  keepCursorVisible();
}

void CodeEditor::moveTo(int row, int column, bool extend) {
  if (extend && !anchor_) anchor_ = Position{row_, column_};
  if (!extend) anchor_.reset();
  row_ = std::clamp(row, 0, int(lines_.size()) - 1);
  column_ = std::clamp(column, 0, int(line().size()));
  keepCursorVisible();
}

void CodeEditor::keepCursorVisible() {
  const Layout l = layout();
  const int columns = std::max(8, int((l.code.width - kGutter - 12.0f) / l.advance));
  top_ = std::clamp(top_, std::max(0, row_ - l.visibleRows + 1), row_);
  left_ = std::clamp(left_, std::max(0, column_ - columns + 1), column_);
  if (column_ < columns - 1) left_ = 0;
}

// ---- input ------------------------------------------------------------------

void CodeEditor::handleKeys() {
  const bool ctrl = control();
  const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
  const bool enter = held(KEY_ENTER) || held(KEY_KP_ENTER);

  // ---- the find bar takes the typing while it is open ----
  if (finding_) {
    if (IsKeyPressed(KEY_ESCAPE)) {
      finding_ = false;
      return;
    }
    for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
      if (c >= 32 && c < 127 && !ctrl) {
        query_ += char(c);
        anchor_.reset();  // search again from where the cursor is
        find(query_);
      }
    if (held(KEY_BACKSPACE) && !query_.empty()) query_.pop_back();
    if (enter || IsKeyPressed(KEY_F3)) find(query_, !shift);
    if (ctrl && IsKeyPressed(KEY_F)) finding_ = false;
    return;
  }

  if (IsKeyPressed(KEY_ESCAPE)) {
    close();
    return;
  }
  if (ctrl && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_S))) {
    upload();
  } else if (ctrl && IsKeyPressed(KEY_V)) {
    if (const char* clip = GetClipboardText()) insert(clip);
  } else if (ctrl && (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_X))) {
    // With nothing selected, the whole program is copied.
    SetClipboardText(hasSelection() ? selectedText().c_str() : text().c_str());
    if (IsKeyPressed(KEY_X) && hasSelection()) {
      remember();
      deleteSelection();
    }
  } else if (ctrl && IsKeyPressed(KEY_A)) {
    selectAll();
  } else if (ctrl && (IsKeyPressed(KEY_Y) || (shift && held(KEY_Z)))) {
    redo();
  } else if (ctrl && held(KEY_Z)) {
    undo();
  } else if (ctrl && IsKeyPressed(KEY_F)) {
    finding_ = true;
    if (hasSelection() && selectedText().find('\n') == std::string::npos) query_ = selectedText();
  } else if (IsKeyPressed(KEY_F3)) {
    find(query_, !shift);
  } else if (!ctrl) {
    for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
      if (c >= 32 && c < 127) insert(std::string(1, char(c)));
    if (enter) newLine();
    if (held(KEY_TAB)) insert("  ");
  }
  if (held(KEY_BACKSPACE)) erase(false);
  if (held(KEY_DELETE)) erase(true);

  // Moving the cursor. With Shift it stretches the selection; without, an arrow leaves the selection at that end.
  if (held(KEY_LEFT)) {
    Position from, to;
    selection(from, to);
    if (hasSelection() && !shift) moveTo(from.row, from.column);
    else if (column_ > 0) moveTo(row_, column_ - 1, shift);
    else if (row_ > 0) moveTo(row_ - 1, int(lines_[size_t(row_) - 1].size()), shift);
  }
  if (held(KEY_RIGHT)) {
    Position from, to;
    selection(from, to);
    if (hasSelection() && !shift) moveTo(to.row, to.column);
    else if (column_ < int(line().size())) moveTo(row_, column_ + 1, shift);
    else if (row_ + 1 < int(lines_.size())) moveTo(row_ + 1, 0, shift);
  }
  if (held(KEY_UP)) moveTo(row_ - 1, column_, shift);
  if (held(KEY_DOWN)) moveTo(row_ + 1, column_, shift);
  const int page = std::max(1, layout().visibleRows - 2);
  if (held(KEY_PAGE_UP)) moveTo(row_ - page, column_, shift);
  if (held(KEY_PAGE_DOWN)) moveTo(row_ + page, column_, shift);
  if (IsKeyPressed(KEY_HOME)) moveTo(ctrl ? 0 : row_, 0, shift);
  if (IsKeyPressed(KEY_END)) moveTo(ctrl ? int(lines_.size()) - 1 : row_, 1 << 20, shift);

  // The mouse: press to put the cursor, drag to select.
  const Layout l = layout();
  const Vector2 mouse = GetMousePosition();
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, l.code)) {
    const Position at = positionAt(mouse);
    const int keepTop = top_;
    moveTo(at.row, at.column, shift);
    top_ = keepTop;  // a click never scrolls
    dragging_ = true;
  }
  if (dragging_ && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
    const Position at = positionAt(mouse);
    if (!(at == Position{row_, column_})) moveTo(at.row, at.column, true);
  }
  if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) dragging_ = false;

  const float wheel = GetMouseWheelMove();
  if (wheel != 0.0f) {
    const int last = std::max(0, int(lines_.size()) - l.visibleRows);
    top_ = std::clamp(top_ - int(std::lround(wheel * 3.0f)), 0, last);
  }
}

CodeEditor::Position CodeEditor::positionAt(Vector2 mouse) const {
  const Layout l = layout();
  const int row = std::clamp(top_ + int(std::floor((mouse.y - l.code.y - 8.0f) / l.lineHeight)), 0, int(lines_.size()) - 1);
  const int column = left_ + int(std::lround((mouse.x - l.code.x - kGutter) / l.advance));
  return {row, std::clamp(column, 0, int(lines_[size_t(row)].size()))};
}

void CodeEditor::click(Vector2 mouse) {
  if (!CheckCollisionPointRec(mouse, layout().panel)) close();  // a click on the bench puts the editor away
}

// ---- drawing ----------------------------------------------------------------

CodeEditor::Layout CodeEditor::layout() const {
  Layout l;
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight());
  const float w = std::min(W - 48.0f, 1180.0f), h = std::min(H - 150.0f, 760.0f);
  l.panel = {std::round((W - w) / 2), std::round(std::max(16.0f, (H - 96.0f - h) / 2)), w, h};
  l.code = {l.panel.x + kPad, l.panel.y + kTitle, w - 3 * kPad - kSideWidth, h - kTitle - kFooter};
  l.side = {l.code.x + l.code.width + kPad, l.code.y, kSideWidth, l.code.height};
  l.size = 16.0f;
  l.advance = g_.codeAdvance(l.size);
  l.lineHeight = 21.0f;
  l.visibleRows = std::max(1, int((l.code.height - 14.0f) / l.lineHeight));
  return l;
}

// One line of program, coloured: comments, strings, keywords, the chip's own functions, numbers.
void CodeEditor::drawLine(const std::string& text, float x, float y, float size, float advance) const {
  size_t i = 0;
  auto put = [&](size_t from, size_t to, Color c) {
    if (to > from) g_.code(text.substr(from, to - from).c_str(), x + float(from) * advance, y, size, c);
  };
  while (i < text.size()) {
    const char c = text[i];
    if (c == '-' && i + 1 < text.size() && text[i + 1] == '-') {
      put(i, text.size(), kComment);
      return;
    }
    if (c == '"' || c == '\'') {
      size_t end = text.find(c, i + 1);
      end = end == std::string::npos ? text.size() : end + 1;
      put(i, end, kString);
      i = end;
    } else if (isWord(c)) {
      size_t end = i;
      while (end < text.size() && isWord(text[end])) ++end;
      put(i, end, colourOf(text.substr(i, end - i)));
      i = end;
    } else {
      size_t end = i;
      while (end < text.size() && !isWord(text[end]) && text[end] != '"' && text[end] != '\'' &&
             !(text[end] == '-' && end + 1 < text.size() && text[end + 1] == '-'))
        ++end;
      put(i, end, ui::kDim);
      i = end;
    }
  }
}

void CodeEditor::draw() const {
  if (!open) return;
  const Part* p = model_.find(part_);
  if (!p) return;
  const CatalogEntry* e = model_.entryOf(*p);
  const Layout l = layout();
  const std::string state = plain(model_.chipState(part_));
  const bool failed = state.rfind("error", 0) == 0;
  const int badLine = changed_ ? -1 : errorLine(state);  // once the text is edited, the line number is stale

  DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {0, 0, 0, 110});
  ui::fillRound(l.panel, 10, {24, 27, 34, 250});
  ui::strokeRound(l.panel, 10, 2, ui::kSlotEdge);
  g_.text(TextFormat("%s  program", e->label.c_str()), l.panel.x + kPad, l.panel.y + 13, 20, ui::kText, true);
  const char* note = changed_ ? "edited, not uploaded" : "uploaded";
  g_.text(note, l.panel.x + l.panel.width - kPad - g_.width(note, 14), l.panel.y + 17, 14, changed_ ? ui::kGold : ui::kDim);

  // ---- the program ----
  ui::fillRound(l.code, 6, kPaper);
  BeginScissorMode(int(l.code.x), int(l.code.y), int(l.code.width), int(l.code.height));
  const float textX = l.code.x + kGutter - float(left_) * l.advance;
  for (int i = 0; i < l.visibleRows + 1 && top_ + i < int(lines_.size()); ++i) {
    const int row = top_ + i;
    const float y = l.code.y + 8.0f + float(i) * l.lineHeight;
    if (row + 1 == badLine) DrawRectangleRec({l.code.x, y - 2, l.code.width, l.lineHeight}, {150, 40, 34, 120});
    else if (row == row_ && !hasSelection()) DrawRectangleRec({l.code.x, y - 2, l.code.width, l.lineHeight}, {255, 255, 255, 12});
    if (hasSelection()) {
      Position from, to;
      selection(from, to);
      if (row >= from.row && row <= to.row) {
        const int a = row == from.row ? from.column : 0;
        const int b = row == to.row ? to.column : int(lines_[size_t(row)].size()) + 1;  // +1: the line break is selected too
        const float x0 = std::max(textX + float(a) * l.advance, l.code.x + kGutter - 2);
        DrawRectangleRec({x0, y - 2, std::max(0.0f, textX + float(b) * l.advance - x0), l.lineHeight}, {70, 110, 190, 150});
      }
    }
    BeginScissorMode(int(l.code.x + kGutter - 2), int(l.code.y), int(l.code.width - kGutter), int(l.code.height));
    drawLine(lines_[size_t(row)], textX, y, l.size, l.advance);
    BeginScissorMode(int(l.code.x), int(l.code.y), int(l.code.width), int(l.code.height));
    const char* number = TextFormat("%d", row + 1);
    g_.code(number, l.code.x + kGutter - 12 - g_.codeAdvance(13) * float(std::strlen(number)), y + 2, 13,
            row + 1 == badLine ? ui::kWarn : Color{96, 102, 116, 255});
  }
  if (std::fmod(GetTime(), 1.0) < 0.6 && row_ >= top_ && row_ <= top_ + l.visibleRows) {
    const float x = textX + float(column_) * l.advance, y = l.code.y + 8.0f + float(row_ - top_) * l.lineHeight;
    if (x >= l.code.x + kGutter - 2) DrawRectangleRec({std::round(x), y - 1, 2, l.lineHeight - 3}, ui::kGold);
  }
  EndScissorMode();

  if (finding_) {  // the find bar, over the top right corner of the program
    const Rectangle bar = {l.code.x + l.code.width - 330, l.code.y + 8, 320, 34};
    ui::fillRound(bar, 6, {40, 44, 54, 255});
    ui::strokeRound(bar, 6, 1.5f, ui::kGold);
    g_.text("Find", bar.x + 10, bar.y + 9, 13, ui::kDim);
    const std::string shown = g_.fit(query_, 14, bar.width - 150);
    g_.code(shown.c_str(), bar.x + 48, bar.y + 9, 14, ui::kText);
    if (std::fmod(GetTime(), 1.0) < 0.6) DrawRectangleRec({bar.x + 49 + g_.codeAdvance(14) * float(shown.size()), bar.y + 8, 2, 18}, ui::kGold);
    const char* hint = !query_.empty() && !hasSelection() ? "not found" : "Enter next";
    g_.text(hint, bar.x + bar.width - 10 - g_.width(hint, 12), bar.y + 10, 12, !query_.empty() && !hasSelection() ? ui::kWarn : ui::kDim);
  }

  // ---- the side column: status, pins, what the chip printed ----
  float y = l.side.y;
  const float sw = l.side.width;
  auto heading = [&](const char* s) {
    g_.text(s, l.side.x, y, 12, ui::kDim, true);
    y += 19;
  };
  heading("CHIP");
  for (const std::string& part : wrap(g_, state.empty() ? "no power" : state, 14, sw)) {
    g_.text(part.c_str(), l.side.x, y, 14, failed ? ui::kWarn : state == "running" ? ui::kGood : ui::kText);
    y += 18;
    if (y > l.side.y + 130) break;
  }
  y += 10;

  heading("PINS");
  // Program pin numbers and where they are on the package: "0 = pin 5".
  std::vector<std::pair<int, std::string>> named;  // sorted: D pins by number, then the A pins
  for (size_t i = 0; i < e->pinNames.size(); ++i) {
    const std::string& name = e->pinNames[i];
    if (name.size() < 2 || (name[0] != 'D' && name[0] != 'A') || !std::isdigit(static_cast<unsigned char>(name[1]))) continue;
    const int number = std::atoi(name.c_str() + 1);
    named.push_back({name[0] == 'D' ? number : 100 + number,
                     (name[0] == 'D' ? name.substr(1) : name) + "\xC2\xB7pin\xC2\xB7" + std::to_string(i + 1)});
  }
  std::sort(named.begin(), named.end());
  std::string pins;
  for (const auto& entry : named) pins += (pins.empty() ? "" : "   ") + entry.second;
  for (std::string part : wrap(g_, pins, 13, sw)) {
    for (size_t at; (at = part.find("\xC2\xB7")) != std::string::npos;) part.replace(at, 2, " ");
    g_.text(part.c_str(), l.side.x, y, 13, ui::kText);
    y += 17;
  }
  y += 10;

  heading("FUNCTIONS");
  for (const char* s : {"pinMode(pin, OUTPUT)", "digitalWrite(pin, HIGH)", "digitalRead(pin)   0 or 1", "analogRead(pin)   0..1023",
                        "analogWrite(pin, 0..255)", "tone(pin, hertz)  noTone(pin)", "delay(ms)  millis()  print(...)",
                        "servoWrite(pin, 0..180)", "pulseIn(pin, HIGH)   microseconds",
                        "lcd = LiquidCrystal(rs, en, d4, d5, d6, d7)", "lcd:begin(16, 2)  lcd:print(x)",
                        "lcd:setCursor(col, row)  lcd:clear()"}) {
    g_.code(s, l.side.x, y, 12, {170, 178, 192, 255});
    y += 16;
  }
  y += 10;

  heading("PRINTED");
  const std::vector<std::string> console = model_.chipConsole(part_);
  const float bottom = l.side.y + l.side.height;
  const Rectangle box = {l.side.x, y, sw, std::max(20.0f, bottom - y)};
  ui::fillRound(box, 6, kPaper);
  const int room = std::max(1, int((box.height - 10) / 16));
  const int from = std::max(0, int(console.size()) - room);
  BeginScissorMode(int(box.x), int(box.y), int(box.width), int(box.height));
  for (int i = from; i < int(console.size()); ++i)
    g_.code(console[size_t(i)].c_str(), box.x + 8, box.y + 6 + float(i - from) * 16, 12, ui::kText);
  if (console.empty()) g_.text("nothing yet: print(\"hello\")", box.x + 8, box.y + 6, 12, {96, 102, 116, 255});
  EndScissorMode();

  // ---- the keys ----
  const std::string keys = g_.fit("Ctrl+Enter  upload and run      Esc  close (uploads changes)      Ctrl+Z  undo      Ctrl+F  find      Ctrl+C / V  copy, paste",
                                  13, l.panel.width - 2 * kPad);
  g_.text(keys.c_str(), l.panel.x + kPad, l.panel.y + l.panel.height - 25, 13, ui::kDim);
}
