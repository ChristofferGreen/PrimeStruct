#pragma once

// Internal ANSI/CSI parameter, SGR attribute, and Unicode cell-width helpers for TerminalScreen.

#include "primec/ui/TerminalScreen.h"

#include <string>
#include <string_view>
#include <vector>

namespace primec::ui::terminal_detail {

char32_t mapDecSpecialGraphic(char32_t cp);
bool lineIsBlank(const TerminalLine &line);
void appendTrimmedLineText(const TerminalLine &line, std::string &out);
void clearBrokenWideNeighbors(TerminalLine &line, int col);
std::vector<int> parseCsiParams(std::string_view raw, int defaultEmpty = 0);
void applySgrParameters(std::string_view raw, uint8_t &flags, TerminalColor &fg, TerminalColor &bg);

} // namespace primec::ui::terminal_detail
