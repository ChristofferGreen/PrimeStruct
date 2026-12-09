#pragma once

// A position in a text as the compiler reports it (a diagnostic's span, the raise lint's findings): the line from 1 and
// the column from 1, counted in UTF-8 bytes. `ps_ui_text_view_replace_range` takes positions this way, so the headless
// backend and the native ones turn them into a byte offset with the same rule.

#include <cstddef>
#include <string>

namespace primec::ui {

// The byte offset of the position `line`, `column` in `text`. A line past the last is the end of the text and a column
// past the end of its line is the end of the line, before its line break. False when the line or column is below 1 or
// the offset is not on a code point boundary.
inline bool textPositionOffset(const std::string &text, int line, int column, size_t &offset) {
  if (line < 1 || column < 1) {
    return false;
  }
  size_t lineStart = 0;
  for (int at = 1; at < line; ++at) {
    const size_t next = text.find('\n', lineStart);
    if (next == std::string::npos) {
      offset = text.size();
      return true;
    }
    lineStart = next + 1;
  }
  size_t lineEnd = text.find('\n', lineStart);
  lineEnd = lineEnd == std::string::npos ? text.size() : lineEnd;
  offset = lineStart + static_cast<size_t>(column - 1);
  if (offset > lineEnd) {
    offset = lineEnd;
  }
  // A continuation byte (10xxxxxx) means the offset is inside a code point.
  return offset >= text.size() || (static_cast<unsigned char>(text[offset]) & 0xC0U) != 0x80U;
}

} // namespace primec::ui
