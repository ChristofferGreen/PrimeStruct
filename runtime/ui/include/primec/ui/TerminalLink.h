#pragma once

// Pure C++ terminal `file[:line[:col]]` link detector for `TerminalLine` grids and UTF-8 lines.

#include "primec/ui/TerminalScreen.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace primec::ui {

struct TerminalFileLink {
  std::string path;
  int32_t line = 0; // 1-based line number, or 0 when unspecified
  int32_t col = 0;  // 1-based column number, or 0 when unspecified
  int startCol = 0; // inclusive start index (byte index for string_view, cell index for TerminalLine)
  int endCol = 0;   // exclusive end index (byte index for string_view, cell index for TerminalLine)

  bool operator==(const TerminalFileLink &other) const = default;
};

// Extracts a plausible file[:line[:col]] link around UTF-8 byte offset `utf8ColumnIndex` in `lineText`.
std::optional<TerminalFileLink> extractTerminalFileLink(std::string_view lineText, int utf8ColumnIndex);

// Extracts a plausible file[:line[:col]] link around grid cell column `cellCol` in `cells`
// (`startCol` and `endCol` are cell column indices in `cells`).
std::optional<TerminalFileLink> extractTerminalFileLink(const TerminalLine &cells, int cellCol);

// Formats `"<path>\x1F<line>\x1F<col>"` for `PS_UI_EVENT_TERMINAL_LINK_CLICKED`.
std::string formatTerminalFileLinkPayload(const TerminalFileLink &link);

} // namespace primec::ui
