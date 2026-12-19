#include "TerminalAnsi.h"

#include <algorithm>

namespace primec::ui {

namespace {

bool isCombiningMark(char32_t cp) {
  return (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) ||
         (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
         (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xFE20 && cp <= 0xFE2F) ||
         cp == 0x200D;
}

bool isWideCodepoint(char32_t cp) {
  return (cp >= 0x1100 && cp <= 0x115F) || cp == 0x2329 || cp == 0x232A ||
         (cp >= 0x2E80 && cp <= 0x303E) || (cp >= 0x3040 && cp <= 0xA4CF && cp != 0x303F) ||
         (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF) ||
         (cp >= 0xFE10 && cp <= 0xFE19) || (cp >= 0xFE30 && cp <= 0xFE6F) ||
         (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6) ||
         (cp >= 0x1F300 && cp <= 0x1F64F) || (cp >= 0x1F680 && cp <= 0x1F6FF) ||
         (cp >= 0x1F900 && cp <= 0x1F9FF) || (cp >= 0x20000 && cp <= 0x3FFFD);
}

std::vector<int> parseSubParams(std::string_view token) {
  std::vector<int> subs;
  size_t pos = 0;
  while (pos <= token.size()) {
    const size_t next = token.find(':', pos);
    const std::string_view part =
        (next == std::string_view::npos) ? token.substr(pos) : token.substr(pos, next - pos);
    if (part.empty()) {
      subs.push_back(-1);
    } else {
      int value = 0;
      bool hasDigit = false;
      for (char ch : part) {
        if (ch >= '0' && ch <= '9') {
          hasDigit = true;
          value = std::min(99999, value * 10 + (ch - '0'));
        }
      }
      subs.push_back(hasDigit ? value : -1);
    }
    if (next == std::string_view::npos) {
      break;
    }
    pos = next + 1;
  }
  return subs;
}

} // namespace

void appendCodepointUtf8(char32_t cp, std::string &out) {
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    cp = U'\uFFFD';
  }
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else {
    out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  }
}

int terminalCodepointWidth(char32_t cp) {
  if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0) || isCombiningMark(cp)) {
    return 0;
  }
  return isWideCodepoint(cp) ? 2 : 1;
}

namespace terminal_detail {

char32_t mapDecSpecialGraphic(char32_t cp) {
  switch (cp) {
  case U'j':
    return U'\u2518'; // ┘
  case U'k':
    return U'\u2510'; // ┐
  case U'l':
    return U'\u250C'; // ┌
  case U'm':
    return U'\u2514'; // └
  case U'n':
    return U'\u253C'; // ┼
  case U'q':
    return U'\u2500'; // ─
  case U't':
    return U'\u251C'; // ├
  case U'u':
    return U'\u2524'; // ┤
  case U'v':
    return U'\u2534'; // ┴
  case U'w':
    return U'\u252C'; // ┬
  case U'x':
    return U'\u2502'; // │
  case U'a':
    return U'\u2592'; // ▒
  case U'`':
    return U'\u25C6'; // ◆
  default:
    return cp;
  }
}

bool lineIsBlank(const TerminalLine &line) {
  for (const TerminalCell &cell : line) {
    if (cell.width != 0 && cell.codepoint != U' ' && cell.codepoint != 0) {
      return false;
    }
  }
  return true;
}

void appendTrimmedLineText(const TerminalLine &line, std::string &out) {
  int lastNonBlank = -1;
  for (int c = static_cast<int>(line.size()) - 1; c >= 0; --c) {
    const TerminalCell &cell = line[static_cast<size_t>(c)];
    if (cell.width != 0 && cell.codepoint != U' ' && cell.codepoint != 0) {
      lastNonBlank = c;
      break;
    }
  }
  for (int c = 0; c <= lastNonBlank; ++c) {
    const TerminalCell &cell = line[static_cast<size_t>(c)];
    if (cell.width == 0 || cell.codepoint == 0) {
      continue;
    }
    appendCodepointUtf8(cell.codepoint, out);
  }
}

void clearBrokenWideNeighbors(TerminalLine &line, int col) {
  const int cols = static_cast<int>(line.size());
  if (col < 0 || col >= cols) {
    return;
  }
  if (line[static_cast<size_t>(col)].width == 2 && col + 1 < cols &&
      line[static_cast<size_t>(col + 1)].width == 0) {
    line[static_cast<size_t>(col + 1)].codepoint = U' ';
    line[static_cast<size_t>(col + 1)].width = 1;
  } else if (line[static_cast<size_t>(col)].width == 0 && col > 0 &&
             line[static_cast<size_t>(col - 1)].width == 2) {
    line[static_cast<size_t>(col - 1)].codepoint = U' ';
    line[static_cast<size_t>(col - 1)].width = 1;
    line[static_cast<size_t>(col)].codepoint = U' ';
    line[static_cast<size_t>(col)].width = 1;
  }
}

std::vector<int> parseCsiParams(std::string_view raw, int defaultEmpty) {
  std::vector<int> params;
  if (raw.empty()) {
    return params;
  }
  size_t pos = 0;
  while (pos <= raw.size()) {
    const size_t next = raw.find(';', pos);
    const std::string_view token =
        (next == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, next - pos);
    if (token.empty()) {
      params.push_back(defaultEmpty);
    } else {
      int value = 0;
      bool hasDigit = false;
      for (char ch : token) {
        if (ch == ':') {
          break;
        }
        if (ch >= '0' && ch <= '9') {
          hasDigit = true;
          value = std::min(99999, value * 10 + (ch - '0'));
        }
      }
      params.push_back(hasDigit ? value : defaultEmpty);
    }
    if (next == std::string_view::npos) {
      break;
    }
    pos = next + 1;
  }
  return params;
}

void applySgrParameters(std::string_view raw, uint8_t &flags, TerminalColor &fg, TerminalColor &bg) {
  if (raw.empty()) {
    flags = kTerminalStyleNone;
    fg = TerminalColor::defaultColor();
    bg = TerminalColor::defaultColor();
    return;
  }

  std::vector<std::string_view> tokens;
  size_t pos = 0;
  while (pos <= raw.size()) {
    const size_t next = raw.find(';', pos);
    tokens.push_back(next == std::string_view::npos ? raw.substr(pos) : raw.substr(pos, next - pos));
    if (next == std::string_view::npos) {
      break;
    }
    pos = next + 1;
  }

  for (size_t i = 0; i < tokens.size(); ++i) {
    const std::vector<int> subs = parseSubParams(tokens[i]);
    const int code = (subs.empty() || subs[0] < 0) ? 0 : subs[0];

    if (code == 0) {
      flags = kTerminalStyleNone;
      fg = TerminalColor::defaultColor();
      bg = TerminalColor::defaultColor();
    } else if (code == 1) {
      flags = static_cast<uint8_t>((flags | kTerminalStyleBold) & ~kTerminalStyleDim);
    } else if (code == 2) {
      flags = static_cast<uint8_t>((flags | kTerminalStyleDim) & ~kTerminalStyleBold);
    } else if (code == 3) {
      flags |= kTerminalStyleItalic;
    } else if (code == 4) {
      if (subs.size() >= 2 && subs[1] == 0) {
        flags &= static_cast<uint8_t>(~kTerminalStyleUnderline);
      } else {
        flags |= kTerminalStyleUnderline;
      }
    } else if (code == 7) {
      flags |= kTerminalStyleInverse;
    } else if (code == 22) {
      flags &= static_cast<uint8_t>(~(kTerminalStyleBold | kTerminalStyleDim));
    } else if (code == 23) {
      flags &= static_cast<uint8_t>(~kTerminalStyleItalic);
    } else if (code == 24) {
      flags &= static_cast<uint8_t>(~kTerminalStyleUnderline);
    } else if (code == 27) {
      flags &= static_cast<uint8_t>(~kTerminalStyleInverse);
    } else if (code >= 30 && code <= 37) {
      fg = TerminalColor::indexed(static_cast<uint8_t>(code - 30));
    } else if (code == 39) {
      fg = TerminalColor::defaultColor();
    } else if (code >= 40 && code <= 47) {
      bg = TerminalColor::indexed(static_cast<uint8_t>(code - 40));
    } else if (code == 49) {
      bg = TerminalColor::defaultColor();
    } else if (code >= 90 && code <= 97) {
      fg = TerminalColor::indexed(static_cast<uint8_t>(8 + (code - 90)));
    } else if (code >= 100 && code <= 107) {
      bg = TerminalColor::indexed(static_cast<uint8_t>(8 + (code - 100)));
    } else if (code == 38 || code == 48) {
      TerminalColor &target = (code == 38) ? fg : bg;
      if (subs.size() >= 3 && subs[1] == 5) {
        target = TerminalColor::indexed(static_cast<uint8_t>(std::clamp(subs[2], 0, 255)));
      } else if (subs.size() >= 5 && subs[1] == 2) {
        const size_t base = subs.size() >= 6 ? 3 : 2;
        target = TerminalColor::trueColor(static_cast<uint8_t>(std::clamp(subs[base], 0, 255)),
                                          static_cast<uint8_t>(std::clamp(subs[base + 1], 0, 255)),
                                          static_cast<uint8_t>(std::clamp(subs[base + 2], 0, 255)));
      } else if (i + 1 < tokens.size()) {
        const std::vector<int> modeSub = parseSubParams(tokens[i + 1]);
        const int mode = (modeSub.empty() || modeSub[0] < 0) ? 0 : modeSub[0];
        if (mode == 5 && i + 2 < tokens.size()) {
          const std::vector<int> idxSub = parseSubParams(tokens[i + 2]);
          const int idx = (idxSub.empty() || idxSub[0] < 0) ? 0 : idxSub[0];
          target = TerminalColor::indexed(static_cast<uint8_t>(std::clamp(idx, 0, 255)));
          i += 2;
        } else if (mode == 2 && i + 4 < tokens.size()) {
          auto subVal = [&](size_t k) {
            const std::vector<int> s = parseSubParams(tokens[k]);
            return (s.empty() || s[0] < 0) ? 0 : std::clamp(s[0], 0, 255);
          };
          target = TerminalColor::trueColor(static_cast<uint8_t>(subVal(i + 2)),
                                            static_cast<uint8_t>(subVal(i + 3)),
                                            static_cast<uint8_t>(subVal(i + 4)));
          i += 4;
        }
      }
    }
  }
}

} // namespace terminal_detail
} // namespace primec::ui
