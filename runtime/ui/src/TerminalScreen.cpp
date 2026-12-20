#include "primec/ui/TerminalScreen.h"

#include "TerminalAnsi.h"

#include <algorithm>

namespace primec::ui {

namespace {

constexpr int kMinRows = 1;
constexpr int kMaxRows = 500;
constexpr int kMinCols = 2;
constexpr int kMaxCols = 1000;
constexpr size_t kMaxCsiBytes = 256;
constexpr size_t kMaxOscBytes = 4096;

using terminal_detail::appendTrimmedLineText;
using terminal_detail::applySgrParameters;
using terminal_detail::clearBrokenWideNeighbors;
using terminal_detail::lineIsBlank;
using terminal_detail::mapDecSpecialGraphic;
using terminal_detail::parseCsiParams;

} // namespace

TerminalScreen::TerminalScreen(int rows, int cols, size_t maxScrollback)
    : rows_(std::clamp(rows, kMinRows, kMaxRows)),
      cols_(std::clamp(cols, kMinCols, kMaxCols)),
      maxScrollback_(maxScrollback) {
  reset();
}

TerminalCell TerminalScreen::blankCell() const {
  TerminalCell cell;
  cell.codepoint = U' ';
  cell.width = 1;
  cell.flags = kTerminalStyleNone;
  cell.fg = TerminalColor::defaultColor();
  cell.bg = pen_.bg;
  return cell;
}

TerminalLine TerminalScreen::makeBlankLine(int cols) const {
  return TerminalLine(static_cast<size_t>(std::max(cols, 1)), blankCell());
}

TerminalLine TerminalScreen::makeDefaultLine(int cols) {
  return TerminalLine(static_cast<size_t>(std::max(cols, 1)), TerminalCell{});
}

void TerminalScreen::reset() {
  scrollback_.clear();
  primaryGrid_.assign(static_cast<size_t>(rows_), makeDefaultLine(cols_));
  altGrid_.assign(static_cast<size_t>(rows_), makeDefaultLine(cols_));
  cursorRow_ = 0;
  cursorCol_ = 0;
  wrapPending_ = false;
  scrollTop_ = 0;
  scrollBottom_ = rows_ - 1;
  pen_ = PenStyle{};
  savedPrimary_ = SavedCursor{};
  savedAlt_ = SavedCursor{};
  savedDec1049_ = SavedCursor{};
  altScreen_ = false;
  cursorVisible_ = true;
  cursorShape_ = TerminalCursorShape::Block;
  synchronizedOutput_ = false;
  bracketedPaste_ = false;
  appCursorKeys_ = false;
  autoWrap_ = true;
  decGraphics_ = false;
  mouseTrackingNormal_ = false;
  mouseTrackingButton_ = false;
  mouseTrackingAny_ = false;
  sgrMouseMode_ = false;
  alternateScrollMode_ = true;
  focusReporting_ = false;
  lastGraphicChar_ = U' ';
  title_.clear();
  workingDirectory_.clear();
  pendingResponses_.clear();
  utf8Codepoint_ = 0;
  utf8MinCodepoint_ = 0;
  utf8Remaining_ = 0;
  state_ = ParserState::Normal;
  escIntermediate_ = 0;
  csiPrivate_ = 0;
  csiIntermediate_ = 0;
  csiRaw_.clear();
  oscBuffer_.clear();
}

void TerminalScreen::clear(bool preservePromptLine) {
  scrollback_.clear();
  auto &grid = activeGrid();
  if (preservePromptLine && !altScreen_ && cursorRow_ >= 0 && cursorRow_ < rows_ &&
      (!lineIsBlank(grid[static_cast<size_t>(cursorRow_)]) || cursorCol_ > 0)) {
    TerminalLine promptLine = grid[static_cast<size_t>(cursorRow_)];
    grid.assign(static_cast<size_t>(rows_), makeDefaultLine(cols_));
    grid[0] = std::move(promptLine);
    cursorRow_ = 0;
    cursorCol_ = std::clamp(cursorCol_, 0, cols_ - 1);
    wrapPending_ = false;
    return;
  }
  grid.assign(static_cast<size_t>(rows_), makeDefaultLine(cols_));
  cursorRow_ = 0;
  cursorCol_ = 0;
  wrapPending_ = false;
}

void TerminalScreen::resize(int newRows, int newCols) {
  newRows = std::clamp(newRows, kMinRows, kMaxRows);
  newCols = std::clamp(newCols, kMinCols, kMaxCols);
  if (newRows == rows_ && newCols == cols_) {
    return;
  }

  auto resizeColumns = [&](TerminalLine &line) {
    if (newCols < static_cast<int>(line.size()) && newCols > 0 &&
        line[static_cast<size_t>(newCols - 1)].width == 2) {
      line[static_cast<size_t>(newCols - 1)].codepoint = U' ';
      line[static_cast<size_t>(newCols - 1)].width = 1;
    }
    line.resize(static_cast<size_t>(newCols), TerminalCell{});
  };

  for (TerminalLine &line : scrollback_) {
    resizeColumns(line);
  }

  int primaryCursorRow = altScreen_ ? savedDec1049_.row : cursorRow_;
  if (newRows < rows_ && primaryCursorRow >= newRows) {
    const int shift = std::min(rows_, primaryCursorRow - newRows + 1);
    for (int i = 0; i < shift; ++i) {
      pushScrollbackLine(std::move(primaryGrid_[static_cast<size_t>(i)]));
    }
    primaryGrid_.erase(primaryGrid_.begin(), primaryGrid_.begin() + shift);
    primaryCursorRow = std::max(0, primaryCursorRow - shift);
  } else if (newRows > rows_ && !scrollback_.empty() && primaryCursorRow == rows_ - 1) {
    const int pull = std::min(static_cast<int>(scrollback_.size()), newRows - rows_);
    for (int i = 0; i < pull; ++i) {
      primaryGrid_.insert(primaryGrid_.begin(), std::move(scrollback_.back()));
      scrollback_.pop_back();
      ++primaryCursorRow;
    }
  }
  primaryGrid_.resize(static_cast<size_t>(newRows), makeDefaultLine(newCols));
  for (TerminalLine &line : primaryGrid_) {
    resizeColumns(line);
  }
  altGrid_.resize(static_cast<size_t>(newRows), makeDefaultLine(newCols));
  for (TerminalLine &line : altGrid_) {
    resizeColumns(line);
  }

  rows_ = newRows;
  cols_ = newCols;
  scrollTop_ = 0;
  scrollBottom_ = rows_ - 1;
  wrapPending_ = false;

  if (altScreen_) {
    savedDec1049_.row = std::clamp(primaryCursorRow, 0, rows_ - 1);
    savedDec1049_.col = std::clamp(savedDec1049_.col, 0, cols_ - 1);
    cursorRow_ = std::clamp(cursorRow_, 0, rows_ - 1);
  } else {
    cursorRow_ = std::clamp(primaryCursorRow, 0, rows_ - 1);
  }
  cursorCol_ = std::clamp(cursorCol_, 0, cols_ - 1);
  savedPrimary_.row = std::clamp(savedPrimary_.row, 0, rows_ - 1);
  savedPrimary_.col = std::clamp(savedPrimary_.col, 0, cols_ - 1);
  savedAlt_.row = std::clamp(savedAlt_.row, 0, rows_ - 1);
  savedAlt_.col = std::clamp(savedAlt_.col, 0, cols_ - 1);
}

void TerminalScreen::feed(std::string_view utf8Bytes) {
  for (char ch : utf8Bytes) {
    processByte(static_cast<uint8_t>(ch));
  }
}

std::string TerminalScreen::takePendingResponses() {
  std::string out = std::move(pendingResponses_);
  pendingResponses_.clear();
  return out;
}

void TerminalScreen::flushIncompleteUtf8() {
  if (utf8Remaining_ != 0) {
    utf8Remaining_ = 0;
    utf8Codepoint_ = 0;
    utf8MinCodepoint_ = 0;
    putCodepoint(U'\uFFFD');
  }
}

void TerminalScreen::processByte(uint8_t byte) {
  switch (state_) {
  case ParserState::Osc:
    if (byte == 0x07 || byte == 0x9C) {
      finishOsc(byte == 0x07 ? std::string_view("\x07", 1) : std::string_view("\x1b\\", 2));
      state_ = ParserState::Normal;
    } else if (byte == 0x1B) {
      state_ = ParserState::OscEscape;
    } else if (byte == 0x18 || byte == 0x1A) {
      oscBuffer_.clear();
      state_ = ParserState::Normal;
    } else if (oscBuffer_.size() < kMaxOscBytes) {
      oscBuffer_.push_back(static_cast<char>(byte));
    }
    return;

  case ParserState::OscEscape:
    finishOsc(std::string_view("\x1b\\", 2));
    if (byte == '\\') {
      state_ = ParserState::Normal;
    } else {
      state_ = ParserState::Escape;
      dispatchEscape(byte);
    }
    return;

  case ParserState::StringIgnore:
    if (byte == 0x07 || byte == 0x9C || byte == 0x18 || byte == 0x1A) {
      state_ = ParserState::Normal;
    } else if (byte == 0x1B) {
      state_ = ParserState::StringIgnoreEscape;
    }
    return;

  case ParserState::StringIgnoreEscape:
    if (byte == '\\') {
      state_ = ParserState::Normal;
    } else {
      state_ = ParserState::Escape;
      dispatchEscape(byte);
    }
    return;

  case ParserState::Escape:
    if (byte == 0x1B) {
      return;
    }
    if (byte < 0x20) {
      handleControl(byte);
      return;
    }
    dispatchEscape(byte);
    return;

  case ParserState::EscapeIntermediate:
    if (byte == 0x1B) {
      state_ = ParserState::Escape;
      return;
    }
    if (byte < 0x20) {
      handleControl(byte);
      return;
    }
    if (escIntermediate_ == '(') {
      decGraphics_ = (byte == '0');
    } else if (escIntermediate_ == '#' && byte == '8') {
      auto &grid = activeGrid();
      for (int r = 0; r < rows_; ++r) {
        for (int c = 0; c < cols_; ++c) {
          TerminalCell cell;
          cell.codepoint = U'E';
          cell.width = 1;
          grid[static_cast<size_t>(r)][static_cast<size_t>(c)] = cell;
        }
      }
      cursorRow_ = 0;
      cursorCol_ = 0;
      wrapPending_ = false;
    }
    state_ = ParserState::Normal;
    return;

  case ParserState::Csi:
    if (byte == 0x1B) {
      state_ = ParserState::Escape;
      return;
    }
    if (byte == 0x18 || byte == 0x1A) {
      state_ = ParserState::Normal;
      return;
    }
    if (byte < 0x20) {
      handleControl(byte);
      return;
    }
    if (byte == 0x7F) {
      return;
    }
    if (csiRaw_.empty() && csiPrivate_ == 0 && (byte == '?' || byte == '>' || byte == '!' || byte == '=')) {
      csiPrivate_ = static_cast<char>(byte);
      return;
    }
    if (byte >= 0x30 && byte <= 0x3F) {
      if (csiRaw_.size() < kMaxCsiBytes) {
        csiRaw_.push_back(static_cast<char>(byte));
      }
      return;
    }
    if (byte >= 0x20 && byte <= 0x2F) {
      csiIntermediate_ = static_cast<char>(byte);
      return;
    }
    if (byte >= 0x40 && byte <= 0x7E) {
      dispatchCsi(byte);
    }
    state_ = ParserState::Normal;
    return;

  case ParserState::Normal:
    break;
  }

  if (utf8Remaining_ > 0) {
    if ((byte & 0xC0u) == 0x80u) {
      utf8Codepoint_ = (utf8Codepoint_ << 6) | (byte & 0x3Fu);
      --utf8Remaining_;
      if (utf8Remaining_ == 0) {
        const char32_t cp =
            (utf8Codepoint_ < utf8MinCodepoint_ || utf8Codepoint_ > 0x10FFFF ||
             (utf8Codepoint_ >= 0xD800 && utf8Codepoint_ <= 0xDFFF))
                ? U'\uFFFD'
                : utf8Codepoint_;
        utf8Codepoint_ = 0;
        utf8MinCodepoint_ = 0;
        putCodepoint(cp);
      }
      return;
    }
    flushIncompleteUtf8();
  }

  if (byte == 0x1B) {
    state_ = ParserState::Escape;
  } else if (byte < 0x20 || byte == 0x7F) {
    handleControl(byte);
  } else if (byte < 0x80) {
    putCodepoint(decGraphics_ ? mapDecSpecialGraphic(static_cast<char32_t>(byte))
                              : static_cast<char32_t>(byte));
  } else if (byte >= 0xC2 && byte <= 0xDF) {
    utf8Codepoint_ = byte & 0x1Fu;
    utf8MinCodepoint_ = 0x80;
    utf8Remaining_ = 1;
  } else if (byte >= 0xE0 && byte <= 0xEF) {
    utf8Codepoint_ = byte & 0x0Fu;
    utf8MinCodepoint_ = 0x800;
    utf8Remaining_ = 2;
  } else if (byte >= 0xF0 && byte <= 0xF4) {
    utf8Codepoint_ = byte & 0x07u;
    utf8MinCodepoint_ = 0x10000;
    utf8Remaining_ = 3;
  } else {
    putCodepoint(U'\uFFFD');
  }
}

void TerminalScreen::handleControl(uint8_t byte) {
  switch (byte) {
  case '\r':
    cursorCol_ = 0;
    wrapPending_ = false;
    break;
  case '\n':
  case '\v':
  case '\f':
    wrapPending_ = false;
    lineFeed();
    break;
  case '\b':
    if (wrapPending_) {
      wrapPending_ = false;
    } else if (cursorCol_ > 0) {
      --cursorCol_;
    }
    break;
  case '\t':
    wrapPending_ = false;
    cursorCol_ = std::min(cols_ - 1, ((cursorCol_ / 8) + 1) * 8);
    break;
  case 0x0F:
    decGraphics_ = false;
    break;
  default:
    break;
  }
}

void TerminalScreen::putCodepoint(char32_t cp) {
  const int w = terminalCodepointWidth(cp);
  if (w == 0) {
    return;
  }
  lastGraphicChar_ = cp;

  if (wrapPending_) {
    wrapPending_ = false;
    if (autoWrap_) {
      cursorCol_ = 0;
      lineFeed();
    }
  }

  if (w == 2 && cursorCol_ == cols_ - 1) {
    if (!autoWrap_) {
      return;
    }
    TerminalLine &curLine = activeGrid()[static_cast<size_t>(cursorRow_)];
    clearBrokenWideNeighbors(curLine, cursorCol_);
    curLine[static_cast<size_t>(cursorCol_)] = blankCell();
    cursorCol_ = 0;
    lineFeed();
  }

  TerminalLine &line = activeGrid()[static_cast<size_t>(cursorRow_)];
  clearBrokenWideNeighbors(line, cursorCol_);
  if (w == 2 && cursorCol_ + 1 < cols_) {
    clearBrokenWideNeighbors(line, cursorCol_ + 1);
  }

  line[static_cast<size_t>(cursorCol_)] =
      TerminalCell{cp, pen_.flags, static_cast<uint8_t>(w), pen_.fg, pen_.bg};
  if (w == 2 && cursorCol_ + 1 < cols_) {
    line[static_cast<size_t>(cursorCol_ + 1)] =
        TerminalCell{0, pen_.flags, 0, pen_.fg, pen_.bg};
  }

  if (cursorCol_ + w >= cols_) {
    cursorCol_ = cols_ - 1;
    wrapPending_ = autoWrap_;
  } else {
    cursorCol_ += w;
  }
}

void TerminalScreen::lineFeed() {
  if (cursorRow_ == scrollBottom_) {
    scrollUpRegion(scrollTop_, scrollBottom_, 1,
                   !altScreen_ && scrollTop_ == 0 && scrollBottom_ == rows_ - 1);
  } else if (cursorRow_ + 1 < rows_) {
    ++cursorRow_;
  }
}

void TerminalScreen::reverseIndex() {
  wrapPending_ = false;
  if (cursorRow_ == scrollTop_) {
    scrollDownRegion(scrollTop_, scrollBottom_, 1);
  } else if (cursorRow_ > 0) {
    --cursorRow_;
  }
}

void TerminalScreen::pushScrollbackLine(TerminalLine line) {
  if (maxScrollback_ == 0) {
    return;
  }
  if (scrollback_.size() >= maxScrollback_) {
    scrollback_.pop_front();
  }
  scrollback_.push_back(std::move(line));
}

void TerminalScreen::scrollUpRegion(int top, int bottom, int count, bool pushToScrollback) {
  top = std::clamp(top, 0, rows_ - 1);
  bottom = std::clamp(bottom, top, rows_ - 1);
  count = std::clamp(count, 1, bottom - top + 1);
  auto &grid = activeGrid();
  for (int i = 0; i < count; ++i) {
    if (pushToScrollback && !altScreen_) {
      pushScrollbackLine(std::move(grid[static_cast<size_t>(top + i)]));
    }
  }
  for (int r = top; r <= bottom - count; ++r) {
    grid[static_cast<size_t>(r)] = std::move(grid[static_cast<size_t>(r + count)]);
  }
  for (int r = bottom - count + 1; r <= bottom; ++r) {
    grid[static_cast<size_t>(r)] = makeBlankLine(cols_);
  }
}

void TerminalScreen::scrollDownRegion(int top, int bottom, int count) {
  top = std::clamp(top, 0, rows_ - 1);
  bottom = std::clamp(bottom, top, rows_ - 1);
  count = std::clamp(count, 1, bottom - top + 1);
  auto &grid = activeGrid();
  for (int r = bottom; r >= top + count; --r) {
    grid[static_cast<size_t>(r)] = std::move(grid[static_cast<size_t>(r - count)]);
  }
  for (int r = top; r < top + count; ++r) {
    grid[static_cast<size_t>(r)] = makeBlankLine(cols_);
  }
}

void TerminalScreen::dispatchEscape(uint8_t byte) {
  switch (byte) {
  case '[':
    csiPrivate_ = 0;
    csiIntermediate_ = 0;
    csiRaw_.clear();
    state_ = ParserState::Csi;
    return;
  case ']':
    oscBuffer_.clear();
    state_ = ParserState::Osc;
    return;
  case 'P':
  case 'X':
  case '^':
  case '_':
    state_ = ParserState::StringIgnore;
    return;
  case '(':
  case ')':
  case '*':
  case '+':
  case '-':
  case '.':
  case '/':
  case '#':
  case ' ':
    escIntermediate_ = static_cast<char>(byte);
    state_ = ParserState::EscapeIntermediate;
    return;
  case '7':
    saveCursor(altScreen_ ? savedAlt_ : savedPrimary_);
    break;
  case '8':
    restoreCursor(altScreen_ ? savedAlt_ : savedPrimary_);
    break;
  case 'D':
    wrapPending_ = false;
    lineFeed();
    break;
  case 'E':
    cursorCol_ = 0;
    wrapPending_ = false;
    lineFeed();
    break;
  case 'M':
    reverseIndex();
    break;
  case 'c':
    reset();
    return;
  default:
    break;
  }
  state_ = ParserState::Normal;
}

void TerminalScreen::dispatchCsi(uint8_t finalByte) {
  if (csiIntermediate_ != 0) {
    if (csiPrivate_ == 0 && csiIntermediate_ == ' ' && finalByte == 'q') {
      const std::vector<int> params = parseCsiParams(csiRaw_, 0);
      const int ps = params.empty() ? 0 : params[0];
      if (ps >= 0 && ps <= 2) {
        cursorShape_ = TerminalCursorShape::Block;
      } else if (ps == 3 || ps == 4) {
        cursorShape_ = TerminalCursorShape::Underline;
      } else if (ps == 5 || ps == 6) {
        cursorShape_ = TerminalCursorShape::Bar;
      }
    }
    return;
  }
  if (csiPrivate_ == '?') {
    if (finalByte == 'h' || finalByte == 'l') {
      const bool enable = (finalByte == 'h');
      for (int mode : parseCsiParams(csiRaw_, 0)) {
        applyDecMode(mode, enable);
      }
    } else if (finalByte == 'n') {
      const std::vector<int> params = parseCsiParams(csiRaw_, 0);
      if (!params.empty() && params[0] == 6) {
        pendingResponses_ +=
            "\x1b[?" + std::to_string(cursorRow_ + 1) + ";" + std::to_string(cursorCol_ + 1) + "R";
      }
    }
    return;
  }
  if (csiPrivate_ == '>') {
    if (finalByte == 'c') {
      const std::vector<int> params = parseCsiParams(csiRaw_, 0);
      if (params.empty() || params[0] == 0) {
        pendingResponses_ += "\x1b[>1;10;0c";
      }
    }
    return;
  }
  if (csiPrivate_ != 0) {
    return;
  }

  const std::vector<int> params = parseCsiParams(csiRaw_, 0);
  auto paramOr = [&](size_t idx, int fallback) {
    return (idx < params.size() && params[idx] > 0) ? params[idx] : fallback;
  };
  auto &grid = activeGrid();

  switch (finalByte) {
  case 'A':
    wrapPending_ = false;
    cursorRow_ = std::max(cursorRow_ >= scrollTop_ ? scrollTop_ : 0, cursorRow_ - paramOr(0, 1));
    break;
  case 'B':
    wrapPending_ = false;
    cursorRow_ =
        std::min(cursorRow_ <= scrollBottom_ ? scrollBottom_ : rows_ - 1, cursorRow_ + paramOr(0, 1));
    break;
  case 'C':
    wrapPending_ = false;
    cursorCol_ = std::min(cols_ - 1, cursorCol_ + paramOr(0, 1));
    break;
  case 'D':
    wrapPending_ = false;
    cursorCol_ = std::max(0, cursorCol_ - paramOr(0, 1));
    break;
  case 'E':
    wrapPending_ = false;
    cursorCol_ = 0;
    cursorRow_ = std::min(rows_ - 1, cursorRow_ + paramOr(0, 1));
    break;
  case 'F':
    wrapPending_ = false;
    cursorCol_ = 0;
    cursorRow_ = std::max(0, cursorRow_ - paramOr(0, 1));
    break;
  case 'G':
  case '`':
    wrapPending_ = false;
    cursorCol_ = std::clamp(paramOr(0, 1) - 1, 0, cols_ - 1);
    break;
  case 'H':
  case 'f':
    wrapPending_ = false;
    cursorRow_ = std::clamp(paramOr(0, 1) - 1, 0, rows_ - 1);
    cursorCol_ = std::clamp(paramOr(1, 1) - 1, 0, cols_ - 1);
    break;
  case 'd':
    wrapPending_ = false;
    cursorRow_ = std::clamp(paramOr(0, 1) - 1, 0, rows_ - 1);
    break;
  case 'J': {
    wrapPending_ = false;
    const int mode = params.empty() ? 0 : params[0];
    const TerminalCell blank = blankCell();
    if (mode == 0) {
      TerminalLine &cur = grid[static_cast<size_t>(cursorRow_)];
      clearBrokenWideNeighbors(cur, cursorCol_);
      for (int c = cursorCol_; c < cols_; ++c) {
        cur[static_cast<size_t>(c)] = blank;
      }
      for (int r = cursorRow_ + 1; r < rows_; ++r) {
        grid[static_cast<size_t>(r)].assign(static_cast<size_t>(cols_), blank);
      }
    } else if (mode == 1) {
      for (int r = 0; r < cursorRow_; ++r) {
        grid[static_cast<size_t>(r)].assign(static_cast<size_t>(cols_), blank);
      }
      TerminalLine &cur = grid[static_cast<size_t>(cursorRow_)];
      clearBrokenWideNeighbors(cur, cursorCol_);
      for (int c = 0; c <= cursorCol_ && c < cols_; ++c) {
        cur[static_cast<size_t>(c)] = blank;
      }
    } else if (mode == 2) {
      for (int r = 0; r < rows_; ++r) {
        grid[static_cast<size_t>(r)].assign(static_cast<size_t>(cols_), blank);
      }
    } else if (mode == 3 && !altScreen_) {
      scrollback_.clear();
    }
    break;
  }
  case 'K': {
    wrapPending_ = false;
    const int mode = params.empty() ? 0 : params[0];
    const TerminalCell blank = blankCell();
    TerminalLine &cur = grid[static_cast<size_t>(cursorRow_)];
    if (mode == 0) {
      clearBrokenWideNeighbors(cur, cursorCol_);
      for (int c = cursorCol_; c < cols_; ++c) {
        cur[static_cast<size_t>(c)] = blank;
      }
    } else if (mode == 1) {
      clearBrokenWideNeighbors(cur, cursorCol_);
      for (int c = 0; c <= cursorCol_ && c < cols_; ++c) {
        cur[static_cast<size_t>(c)] = blank;
      }
    } else if (mode == 2) {
      cur.assign(static_cast<size_t>(cols_), blank);
    }
    break;
  }
  case 'X': {
    wrapPending_ = false;
    const int count = std::min(cols_ - cursorCol_, paramOr(0, 1));
    const TerminalCell blank = blankCell();
    TerminalLine &cur = grid[static_cast<size_t>(cursorRow_)];
    clearBrokenWideNeighbors(cur, cursorCol_);
    if (cursorCol_ + count - 1 < cols_) {
      clearBrokenWideNeighbors(cur, cursorCol_ + count - 1);
    }
    for (int i = 0; i < count; ++i) {
      cur[static_cast<size_t>(cursorCol_ + i)] = blank;
    }
    break;
  }
  case '@': {
    wrapPending_ = false;
    const int count = std::min(cols_ - cursorCol_, paramOr(0, 1));
    const TerminalCell blank = blankCell();
    TerminalLine &cur = grid[static_cast<size_t>(cursorRow_)];
    clearBrokenWideNeighbors(cur, cursorCol_);
    for (int c = cols_ - 1; c >= cursorCol_ + count; --c) {
      cur[static_cast<size_t>(c)] = cur[static_cast<size_t>(c - count)];
    }
    for (int c = cursorCol_; c < cursorCol_ + count; ++c) {
      cur[static_cast<size_t>(c)] = blank;
    }
    if (cur[static_cast<size_t>(cols_ - 1)].width == 2) {
      cur[static_cast<size_t>(cols_ - 1)] = blank;
    }
    break;
  }
  case 'P': {
    wrapPending_ = false;
    const int count = std::min(cols_ - cursorCol_, paramOr(0, 1));
    const TerminalCell blank = blankCell();
    TerminalLine &cur = grid[static_cast<size_t>(cursorRow_)];
    clearBrokenWideNeighbors(cur, cursorCol_);
    if (cursorCol_ + count < cols_) {
      clearBrokenWideNeighbors(cur, cursorCol_ + count);
    }
    for (int c = cursorCol_; c < cols_ - count; ++c) {
      cur[static_cast<size_t>(c)] = cur[static_cast<size_t>(c + count)];
    }
    for (int c = cols_ - count; c < cols_; ++c) {
      cur[static_cast<size_t>(c)] = blank;
    }
    break;
  }
  case 'L':
    wrapPending_ = false;
    if (cursorRow_ >= scrollTop_ && cursorRow_ <= scrollBottom_) {
      scrollDownRegion(cursorRow_, scrollBottom_, paramOr(0, 1));
    }
    break;
  case 'M':
    wrapPending_ = false;
    if (cursorRow_ >= scrollTop_ && cursorRow_ <= scrollBottom_) {
      scrollUpRegion(cursorRow_, scrollBottom_, paramOr(0, 1), false);
    }
    break;
  case 'S':
    scrollUpRegion(scrollTop_, scrollBottom_, paramOr(0, 1),
                   !altScreen_ && scrollTop_ == 0 && scrollBottom_ == rows_ - 1);
    break;
  case 'T':
    scrollDownRegion(scrollTop_, scrollBottom_, paramOr(0, 1));
    break;
  case 'b': {
    const int count = std::min(cols_ * rows_, paramOr(0, 1));
    for (int i = 0; i < count; ++i) {
      putCodepoint(lastGraphicChar_);
    }
    break;
  }
  case 'r': {
    const int top = paramOr(0, 1) - 1;
    const int bottom = paramOr(1, rows_) - 1;
    if (top >= 0 && bottom < rows_ && top < bottom) {
      scrollTop_ = top;
      scrollBottom_ = bottom;
    } else {
      scrollTop_ = 0;
      scrollBottom_ = rows_ - 1;
    }
    cursorRow_ = 0;
    cursorCol_ = 0;
    wrapPending_ = false;
    break;
  }
  case 's':
    saveCursor(altScreen_ ? savedAlt_ : savedPrimary_);
    break;
  case 'u':
    restoreCursor(altScreen_ ? savedAlt_ : savedPrimary_);
    break;
  case 'm':
    applySgr();
    break;
  case 'c':
    if (params.empty() || params[0] == 0) {
      pendingResponses_ += "\x1b[?62;22c";
    }
    break;
  case 'n':
    if (!params.empty() && params[0] == 6) {
      pendingResponses_ +=
          "\x1b[" + std::to_string(cursorRow_ + 1) + ";" + std::to_string(cursorCol_ + 1) + "R";
    } else if (!params.empty() && params[0] == 5) {
      pendingResponses_ += "\x1b[0n";
    }
    break;
  default:
    break;
  }
}

void TerminalScreen::applySgr() { applySgrParameters(csiRaw_, pen_.flags, pen_.fg, pen_.bg); }

void TerminalScreen::applyDecMode(int mode, bool enable) {
  switch (mode) {
  case 1:
    appCursorKeys_ = enable;
    break;
  case 7:
    autoWrap_ = enable;
    if (!enable) {
      wrapPending_ = false;
    }
    break;
  case 25:
    cursorVisible_ = enable;
    break;
  case 47:
  case 1047:
    if (enable) {
      enterAlternateScreen(mode == 1047);
    } else {
      leaveAlternateScreen();
    }
    break;
  case 1048:
    if (enable) {
      saveCursor(savedDec1049_);
    } else {
      restoreCursor(savedDec1049_);
    }
    break;
  case 1049:
    if (enable) {
      saveCursor(savedDec1049_);
      enterAlternateScreen(true);
    } else {
      leaveAlternateScreen();
      restoreCursor(savedDec1049_);
    }
    break;
  case 1000:
    mouseTrackingNormal_ = enable;
    break;
  case 1002:
    mouseTrackingButton_ = enable;
    break;
  case 1003:
    mouseTrackingAny_ = enable;
    break;
  case 1004:
    focusReporting_ = enable;
    break;
  case 1006:
    sgrMouseMode_ = enable;
    break;
  case 1007:
    alternateScrollMode_ = enable;
    break;
  case 2004:
    bracketedPaste_ = enable;
    break;
  case 2026:
    synchronizedOutput_ = enable;
    break;
  default:
    break;
  }
}

void TerminalScreen::enterAlternateScreen(bool clearAlt) {
  if (!altScreen_) {
    altScreen_ = true;
    if (clearAlt) {
      altGrid_.assign(static_cast<size_t>(rows_), makeDefaultLine(cols_));
    }
    cursorRow_ = 0;
    cursorCol_ = 0;
    wrapPending_ = false;
    scrollTop_ = 0;
    scrollBottom_ = rows_ - 1;
  }
}

void TerminalScreen::leaveAlternateScreen() {
  if (altScreen_) {
    altScreen_ = false;
    scrollTop_ = 0;
    scrollBottom_ = rows_ - 1;
    cursorRow_ = std::clamp(cursorRow_, 0, rows_ - 1);
    cursorCol_ = std::clamp(cursorCol_, 0, cols_ - 1);
    wrapPending_ = false;
  }
}

void TerminalScreen::saveCursor(SavedCursor &slot) const {
  slot.row = cursorRow_;
  slot.col = cursorCol_;
  slot.pen = pen_;
  slot.wrapPending = wrapPending_;
}

void TerminalScreen::restoreCursor(const SavedCursor &slot) {
  cursorRow_ = std::clamp(slot.row, 0, rows_ - 1);
  cursorCol_ = std::clamp(slot.col, 0, cols_ - 1);
  pen_ = slot.pen;
  wrapPending_ = slot.wrapPending;
}

void TerminalScreen::finishOsc(std::string_view terminator) {
  const size_t semi = oscBuffer_.find(';');
  if (semi != std::string::npos) {
    const std::string_view code(oscBuffer_.data(), semi);
    const std::string_view payload(oscBuffer_.data() + semi + 1, oscBuffer_.size() - semi - 1);
    if (code == "0" || code == "2") {
      title_.assign(payload);
    } else if (code == "7") {
      workingDirectory_.assign(payload);
    } else if (code == "10" && payload == "?") {
      pendingResponses_ += "\x1b]10;rgb:e5e5/e9e9/f0f0";
      pendingResponses_.append(terminator);
    } else if (code == "11" && payload == "?") {
      pendingResponses_ += "\x1b]11;rgb:1414/1616/1b1b";
      pendingResponses_.append(terminator);
    }
  }
  oscBuffer_.clear();
}

const TerminalLine &TerminalScreen::visualLine(int visualIndex) const {
  static const TerminalLine kEmptyLine;
  const int sb = static_cast<int>(scrollbackSize());
  if (visualIndex < 0 || visualIndex >= sb + rows_) {
    return kEmptyLine;
  }
  return visualIndex < sb ? scrollback_[static_cast<size_t>(visualIndex)]
                          : activeGrid()[static_cast<size_t>(visualIndex - sb)];
}

const TerminalLine &TerminalScreen::screenRow(int row) const {
  static const TerminalLine kEmptyLine;
  const auto &grid = activeGrid();
  return (row >= 0 && row < static_cast<int>(grid.size())) ? grid[static_cast<size_t>(row)] : kEmptyLine;
}

const TerminalCell &TerminalScreen::cellAt(int row, int col) const {
  static const TerminalCell kEmptyCell;
  const TerminalLine &line = screenRow(row);
  return (col >= 0 && col < static_cast<int>(line.size())) ? line[static_cast<size_t>(col)] : kEmptyCell;
}

std::string TerminalScreen::getText() const {
  const int total = static_cast<int>(scrollbackSize()) + rows_;
  int lastNonEmpty = -1;
  for (int i = total - 1; i >= 0; --i) {
    if (!lineIsBlank(visualLine(i))) {
      lastNonEmpty = i;
      break;
    }
  }
  if (lastNonEmpty < 0) {
    return {};
  }
  std::string out;
  for (int i = 0; i <= lastNonEmpty; ++i) {
    if (i > 0) {
      out.push_back('\n');
    }
    appendTrimmedLineText(visualLine(i), out);
  }
  return out;
}

std::string TerminalScreen::getSelectionText(int startVisualRow,
                                             int startCol,
                                             int endVisualRow,
                                             int endCol) const {
  const int total = totalLines();
  if (total <= 0) {
    return {};
  }
  if (startVisualRow > endVisualRow || (startVisualRow == endVisualRow && startCol > endCol)) {
    std::swap(startVisualRow, endVisualRow);
    std::swap(startCol, endCol);
  }
  startVisualRow = std::clamp(startVisualRow, 0, total - 1);
  endVisualRow = std::clamp(endVisualRow, 0, total - 1);
  startCol = std::clamp(startCol, 0, cols_ - 1);
  endCol = std::clamp(endCol, 0, cols_ - 1);

  std::string out;
  for (int r = startVisualRow; r <= endVisualRow; ++r) {
    if (r > startVisualRow) {
      out.push_back('\n');
    }
    const TerminalLine &line = visualLine(r);
    const int c0 = (r == startVisualRow) ? startCol : 0;
    const int c1 = (r == endVisualRow) ? std::min(endCol, static_cast<int>(line.size()) - 1)
                                       : static_cast<int>(line.size()) - 1;
    std::string rowText;
    for (int c = c0; c <= c1; ++c) {
      const TerminalCell &cell = line[static_cast<size_t>(c)];
      if (cell.width != 0 && cell.codepoint != 0) {
        appendCodepointUtf8(cell.codepoint, rowText);
      }
    }
    if (r < endVisualRow || endCol >= cols_ - 1) {
      while (!rowText.empty() && rowText.back() == ' ') {
        rowText.pop_back();
      }
    }
    out += rowText;
  }
  return out;
}

} // namespace primec::ui
