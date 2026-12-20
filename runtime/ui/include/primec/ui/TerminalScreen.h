#pragma once

// Pure C++ VT100 / xterm-256color / 24-bit TrueColor terminal screen grid,
// ring scrollback buffer, and UTF-8 + ANSI escape parser (zero platform UI dependencies).

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace primec::ui {

enum TerminalStyleFlags : uint8_t {
  kTerminalStyleNone = 0,
  kTerminalStyleBold = 1u << 0,
  kTerminalStyleDim = 1u << 1,
  kTerminalStyleItalic = 1u << 2,
  kTerminalStyleUnderline = 1u << 3,
  kTerminalStyleInverse = 1u << 4,
};

enum class TerminalCursorShape : uint8_t {
  Block = 0,
  Underline = 1,
  Bar = 2,
};

struct TerminalColor {
  enum class Kind : uint8_t {
    Default = 0,
    Indexed = 1,
    TrueColor = 2,
  };

  Kind kind = Kind::Default;
  uint8_t index = 0;
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;

  static TerminalColor defaultColor() { return {}; }
  static TerminalColor indexed(uint8_t idx) {
    TerminalColor c;
    c.kind = Kind::Indexed;
    c.index = idx;
    return c;
  }
  static TerminalColor trueColor(uint8_t red, uint8_t green, uint8_t blue) {
    TerminalColor c;
    c.kind = Kind::TrueColor;
    c.r = red;
    c.g = green;
    c.b = blue;
    return c;
  }

  bool operator==(const TerminalColor &other) const = default;
};

struct TerminalCell {
  char32_t codepoint = U' ';
  uint8_t flags = kTerminalStyleNone;
  uint8_t width = 1; // 1 = single-width, 2 = wide leading cell, 0 = wide trailing cell
  TerminalColor fg;
  TerminalColor bg;

  bool operator==(const TerminalCell &other) const = default;
};

using TerminalLine = std::vector<TerminalCell>;

class TerminalScreen {
public:
  static constexpr int kDefaultRows = 24;
  static constexpr int kDefaultCols = 80;
  static constexpr size_t kDefaultMaxScrollback = 4000;

  TerminalScreen(int rows = kDefaultRows,
                 int cols = kDefaultCols,
                 size_t maxScrollback = kDefaultMaxScrollback);

  void reset();
  void clear(bool preservePromptLine = false);
  void resize(int newRows, int newCols);

  void feed(std::string_view utf8Bytes);
  std::string takePendingResponses();

  int rows() const { return rows_; }
  int cols() const { return cols_; }
  int cursorRow() const { return cursorRow_; }
  int cursorCol() const { return cursorCol_; }
  bool cursorVisible() const { return cursorVisible_; }
  TerminalCursorShape cursorShape() const { return cursorShape_; }
  bool synchronizedOutput() const { return synchronizedOutput_; }
  bool bracketedPaste() const { return bracketedPaste_; }
  bool appCursorKeys() const { return appCursorKeys_; }
  bool alternateScreen() const { return altScreen_; }
  bool mouseTrackingNormal() const { return mouseTrackingNormal_; }
  bool mouseTrackingButton() const { return mouseTrackingButton_; }
  bool mouseTrackingAny() const { return mouseTrackingAny_; }
  bool mouseTrackingActive() const {
    return mouseTrackingNormal_ || mouseTrackingButton_ || mouseTrackingAny_;
  }
  bool sgrMouseMode() const { return sgrMouseMode_; }
  bool alternateScrollMode() const { return alternateScrollMode_; }
  bool focusReporting() const { return focusReporting_; }
  const std::string &title() const { return title_; }
  const std::string &workingDirectory() const { return workingDirectory_; }

  size_t scrollbackSize() const { return altScreen_ ? 0 : scrollback_.size(); }
  int totalLines() const { return static_cast<int>(scrollbackSize()) + rows_; }

  // Accesses a visual line in [0, totalLines()): scrollback lines come first, then visible rows.
  const TerminalLine &visualLine(int visualIndex) const;
  const TerminalLine &screenRow(int row) const;
  const TerminalCell &cellAt(int row, int col) const;

  // Returns scrollback + visible plain text (newline-joined, trailing blank columns and trailing empty rows trimmed).
  std::string getText() const;

  // Extracts plain text in inclusive visual coordinates (startRow, startCol) .. (endRow, endCol).
  std::string getSelectionText(int startVisualRow, int startCol, int endVisualRow, int endCol) const;

private:
  struct PenStyle {
    uint8_t flags = kTerminalStyleNone;
    TerminalColor fg;
    TerminalColor bg;
  };

  struct SavedCursor {
    int row = 0;
    int col = 0;
    PenStyle pen;
    bool wrapPending = false;
  };

  enum class ParserState : uint8_t {
    Normal = 0,
    Escape,
    EscapeIntermediate,
    Csi,
    Osc,
    OscEscape,
    StringIgnore,
    StringIgnoreEscape,
  };

  std::vector<TerminalLine> &activeGrid() { return altScreen_ ? altGrid_ : primaryGrid_; }
  const std::vector<TerminalLine> &activeGrid() const { return altScreen_ ? altGrid_ : primaryGrid_; }

  TerminalCell blankCell() const;
  TerminalLine makeBlankLine(int cols) const;
  static TerminalLine makeDefaultLine(int cols);

  void processByte(uint8_t byte);
  void flushIncompleteUtf8();
  void handleControl(uint8_t byte);
  void putCodepoint(char32_t cp);
  void lineFeed();
  void reverseIndex();
  void scrollUpRegion(int top, int bottom, int count, bool pushToScrollback);
  void scrollDownRegion(int top, int bottom, int count);
  void pushScrollbackLine(TerminalLine line);

  void dispatchEscape(uint8_t byte);
  void dispatchCsi(uint8_t finalByte);
  void applySgr();
  void applyDecMode(int mode, bool enable);
  void enterAlternateScreen(bool clearAlt);
  void leaveAlternateScreen();
  void saveCursor(SavedCursor &slot) const;
  void restoreCursor(const SavedCursor &slot);
  void finishOsc(std::string_view terminator);

  int rows_ = kDefaultRows;
  int cols_ = kDefaultCols;
  size_t maxScrollback_ = kDefaultMaxScrollback;

  std::deque<TerminalLine> scrollback_;
  std::vector<TerminalLine> primaryGrid_;
  std::vector<TerminalLine> altGrid_;

  int cursorRow_ = 0;
  int cursorCol_ = 0;
  bool wrapPending_ = false;
  int scrollTop_ = 0;
  int scrollBottom_ = kDefaultRows - 1;

  PenStyle pen_;
  SavedCursor savedPrimary_;
  SavedCursor savedAlt_;
  SavedCursor savedDec1049_;

  bool altScreen_ = false;
  bool cursorVisible_ = true;
  TerminalCursorShape cursorShape_ = TerminalCursorShape::Block;
  bool synchronizedOutput_ = false;
  bool bracketedPaste_ = false;
  bool appCursorKeys_ = false;
  bool autoWrap_ = true;
  bool decGraphics_ = false;
  bool mouseTrackingNormal_ = false;
  bool mouseTrackingButton_ = false;
  bool mouseTrackingAny_ = false;
  bool sgrMouseMode_ = false;
  bool alternateScrollMode_ = true;
  bool focusReporting_ = false;
  char32_t lastGraphicChar_ = U' ';

  std::string title_;
  std::string workingDirectory_;
  std::string pendingResponses_;

  // UTF-8 decoding state across chunk boundaries.
  char32_t utf8Codepoint_ = 0;
  uint32_t utf8MinCodepoint_ = 0;
  uint8_t utf8Remaining_ = 0;

  // Escape / CSI / OSC state across chunk boundaries.
  ParserState state_ = ParserState::Normal;
  char escIntermediate_ = 0;
  char csiPrivate_ = 0;
  char csiIntermediate_ = 0;
  std::string csiRaw_;
  std::string oscBuffer_;
};

// Appends a single Unicode codepoint as UTF-8 bytes into `out`.
void appendCodepointUtf8(char32_t cp, std::string &out);
// Display cell width (0 for combining marks/controls, 2 for CJK/fullwidth/emoji, 1 otherwise).
int terminalCodepointWidth(char32_t cp);

} // namespace primec::ui
