#include "primec/ui/TerminalLink.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <vector>

namespace primec::ui {
namespace {

bool isAsciiDigit(char c) {
  return c >= '0' && c <= '9';
}

bool isAsciiAlpha(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool startsWithIgnoreCase(std::string_view text, std::string_view prefix) {
  if (text.size() < prefix.size()) {
    return false;
  }
  for (size_t i = 0; i < prefix.size(); ++i) {
    const unsigned char a = static_cast<unsigned char>(text[i]);
    const unsigned char b = static_cast<unsigned char>(prefix[i]);
    if (std::tolower(a) != std::tolower(b)) {
      return false;
    }
  }
  return true;
}

bool isHardStopByte(char ch) {
  const unsigned char u = static_cast<unsigned char>(ch);
  if (u <= 0x20u || u == 0x7Fu) {
    return true;
  }
  switch (ch) {
  case '<':
  case '>':
  case '"':
  case '\'':
  case '`':
  case '|':
  case ';':
  case ',':
  case '(':
  case ')':
  case '[':
  case ']':
  case '{':
  case '}':
  case '=':
    return true;
  default:
    return false;
  }
}

bool isWrapperOpen(char ch) {
  return ch == '"' || ch == '\'' || ch == '`' || ch == '(' || ch == '[' || ch == '{' || ch == '<';
}

bool isWrapperClose(char ch) {
  return ch == '"' || ch == '\'' || ch == '`' || ch == ')' || ch == ']' || ch == '}' || ch == '>' ||
         ch == ':' || ch == ',' || ch == ';' || ch == '.';
}

bool parsePositiveInt32(std::string_view digits, int32_t &outValue) {
  if (digits.empty()) {
    return false;
  }
  int64_t acc = 0;
  for (char c : digits) {
    if (!isAsciiDigit(c)) {
      return false;
    }
    acc = acc * 10 + (c - '0');
    if (acc > std::numeric_limits<int32_t>::max()) {
      return false;
    }
  }
  if (acc <= 0) {
    return false;
  }
  outValue = static_cast<int32_t>(acc);
  return true;
}

// Matches a leading `(<line>)` or `(<line>,<col>)` in `tail`; returns byte length consumed (0 on mismatch).
size_t matchParenLineCol(std::string_view tail, int32_t &outLine, int32_t &outCol) {
  if (tail.size() < 3 || tail[0] != '(') {
    return 0;
  }
  size_t pos = 1;
  while (pos < tail.size() && isAsciiDigit(tail[pos])) {
    ++pos;
  }
  int32_t line = 0;
  if (pos == 1 || !parsePositiveInt32(tail.substr(1, pos - 1), line)) {
    return 0;
  }
  int32_t col = 0;
  if (pos < tail.size() && tail[pos] == ',') {
    const size_t colStart = pos + 1;
    size_t colEnd = colStart;
    while (colEnd < tail.size() && isAsciiDigit(tail[colEnd])) {
      ++colEnd;
    }
    if (colEnd == colStart || !parsePositiveInt32(tail.substr(colStart, colEnd - colStart), col)) {
      return 0;
    }
    pos = colEnd;
  }
  if (pos >= tail.size() || tail[pos] != ')') {
    return 0;
  }
  outLine = line;
  outCol = col;
  return pos + 1;
}

bool isKnownExtensionlessBasename(std::string_view base) {
  static constexpr std::string_view kKnown[] = {
      "Makefile",     "GNUmakefile", "CMakeLists.txt", "Dockerfile",
      "Jenkinsfile",  "Vagrantfile", "Rakefile",       "Justfile",
      "BUILD",        "WORKSPACE",   "LICENSE",        "README",
      "TODO",         "AGENTS",      "duct",           "pvs",
      "run_unit_tests", "get_deliverable_data",
  };
  for (std::string_view candidate : kKnown) {
    if (base == candidate) {
      return true;
    }
  }
  return false;
}

bool isPlausibleFilePath(std::string_view path) {
  if (path.empty() || path.back() == '/' || path == "." || path == ".." || path == "..." ||
      path == "e.g" || path == "i.e") {
    return false;
  }
  if (path.find(':') != std::string_view::npos) {
    return false;
  }
  bool hasIdentChar = false;
  for (char c : path) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (u <= 0x20u || u == 0x7Fu) {
      return false;
    }
    if (isAsciiAlpha(c) || c == '_' || u >= 0x80u) {
      hasIdentChar = true;
    }
  }
  if (!hasIdentChar) {
    return false;
  }
  const size_t slash = path.rfind('/');
  const std::string_view base = (slash == std::string_view::npos) ? path : path.substr(slash + 1);
  if (base.empty() || base == "." || base == "..") {
    return false;
  }
  if (isKnownExtensionlessBasename(base)) {
    return true;
  }
  if (slash != std::string_view::npos) {
    return true;
  }
  const size_t dot = base.rfind('.');
  return dot != std::string_view::npos && dot + 1 < base.size() && isAsciiAlpha(base[dot + 1]);
}

// Parses optional Python traceback suffix `", line <N>` or `', line <N>` or `, line <N>` immediately after `rawEnd`.
int32_t parsePythonTracebackLine(std::string_view tail) {
  size_t pos = 0;
  if (pos < tail.size() && (tail[pos] == '"' || tail[pos] == '\'')) {
    ++pos;
  }
  static constexpr std::string_view kCommaLine = ", line ";
  if (tail.substr(pos).size() <= kCommaLine.size() ||
      tail.substr(pos, kCommaLine.size()) != kCommaLine) {
    return 0;
  }
  pos += kCommaLine.size();
  const size_t digitStart = pos;
  while (pos < tail.size() && isAsciiDigit(tail[pos])) {
    ++pos;
  }
  int32_t line = 0;
  return parsePositiveInt32(tail.substr(digitStart, pos - digitStart), line) ? line : 0;
}

} // namespace

std::optional<TerminalFileLink> extractTerminalFileLink(std::string_view lineText, int utf8ColumnIndex) {
  if (lineText.empty() || utf8ColumnIndex < 0 || static_cast<size_t>(utf8ColumnIndex) >= lineText.size()) {
    return std::nullopt;
  }
  size_t seed = static_cast<size_t>(utf8ColumnIndex);
  const unsigned char clickedByte = static_cast<unsigned char>(lineText[seed]);
  if (clickedByte <= 0x20u || clickedByte == 0x7Fu) {
    return std::nullopt;
  }

  // If clicked anywhere inside a trailing `(<line>)` or `(<line>,<col>)` immediately following a path token,
  // step left onto the path token before scanning.
  {
    size_t openParen = seed;
    while (openParen > 0 && (isAsciiDigit(lineText[openParen]) || lineText[openParen] == ',' ||
                             lineText[openParen] == ')')) {
      --openParen;
    }
    if (lineText[openParen] == '(' && openParen > 0 && !isHardStopByte(lineText[openParen - 1])) {
      int32_t dummyL = 0, dummyC = 0;
      const size_t parenLen = matchParenLineCol(lineText.substr(openParen), dummyL, dummyC);
      if (parenLen > 0 && seed < openParen + parenLen) {
        seed = openParen - 1;
      }
    }
  }

  if (isHardStopByte(lineText[seed])) {
    if (isWrapperOpen(lineText[seed]) && seed + 1 < lineText.size() && !isHardStopByte(lineText[seed + 1])) {
      ++seed;
    } else if (isWrapperClose(lineText[seed]) && seed > 0 && !isHardStopByte(lineText[seed - 1])) {
      --seed;
    } else {
      return std::nullopt;
    }
  }

  size_t start = seed;
  while (start > 0 && !isHardStopByte(lineText[start - 1])) {
    --start;
  }
  size_t end = seed + 1;
  while (end < lineText.size() && !isHardStopByte(lineText[end])) {
    ++end;
  }

  // Allow trailing `(<line>)` or `(<line>,<col>)` attached directly to the path.
  int32_t parenLine = 0;
  int32_t parenCol = 0;
  size_t parenConsumed = 0;
  if (end < lineText.size() && lineText[end] == '(') {
    parenConsumed = matchParenLineCol(lineText.substr(end), parenLine, parenCol);
    if (parenConsumed > 0) {
      end += parenConsumed;
    }
  }

  // Strip trailing punctuation `.` `,` `;` `:` (only when no `(<line>)` suffix was consumed at the very end).
  if (parenConsumed == 0) {
    while (end > start) {
      const char back = lineText[end - 1];
      if (back == '.' || back == ',' || back == ';' || back == ':') {
        --end;
      } else {
        break;
      }
    }
  }
  if (end <= start) {
    return std::nullopt;
  }

  std::string_view token = lineText.substr(start, end - start);

  // Strip `file://` prefix (and Reject `http://`, `https://`, or any other URI scheme).
  if (startsWithIgnoreCase(token, "file://localhost/")) {
    token.remove_prefix(std::string_view("file://localhost").size());
  } else if (startsWithIgnoreCase(token, "file://")) {
    token.remove_prefix(std::string_view("file://").size());
  } else if (token.find("://") != std::string_view::npos || startsWithIgnoreCase(token, "mailto:")) {
    return std::nullopt;
  }

  int32_t line = 0;
  int32_t col = 0;
  std::string_view pathPart = token;

  if (parenConsumed > 0) {
    pathPart = token.substr(0, token.size() - parenConsumed);
    line = parenLine;
    col = parenCol;
  } else if (const size_t hashL = token.rfind("#L"); hashL != std::string_view::npos && hashL > 0) {
    const std::string_view frag = token.substr(hashL + 2);
    size_t p = 0;
    while (p < frag.size() && isAsciiDigit(frag[p])) {
      ++p;
    }
    int32_t parsedLine = 0;
    if (p > 0 && parsePositiveInt32(frag.substr(0, p), parsedLine)) {
      bool validRest = (p == frag.size());
      int32_t parsedCol = 0;
      if (!validRest && (frag[p] == '-' || frag[p] == 'C' || frag[p] == 'c')) {
        const char sep = frag[p++];
        if (sep == '-' && p < frag.size() && (frag[p] == 'L' || frag[p] == 'l')) {
          ++p;
        }
        const size_t secondStart = p;
        while (p < frag.size() && isAsciiDigit(frag[p])) {
          ++p;
        }
        int32_t secondVal = 0;
        if (p > secondStart && p == frag.size() &&
            parsePositiveInt32(frag.substr(secondStart, p - secondStart), secondVal)) {
          validRest = true;
          if (sep == 'C' || sep == 'c') {
            parsedCol = secondVal;
          }
        }
      }
      if (validRest) {
        pathPart = token.substr(0, hashL);
        line = parsedLine;
        col = parsedCol;
      }
    }
  } else {
    // Check `<path>:<line>:<col>` (optionally `:<line>:<col>-<endCol>`) or `<path>:<line>`.
    const size_t lastColon = token.rfind(':');
    if (lastColon != std::string_view::npos && lastColon > 0) {
      std::string_view tail1 = token.substr(lastColon + 1);
      if (const size_t dash = tail1.find('-'); dash != std::string_view::npos && dash > 0) {
        int32_t endRange = 0;
        if (parsePositiveInt32(tail1.substr(dash + 1), endRange)) {
          tail1 = tail1.substr(0, dash);
        }
      }
      int32_t num1 = 0;
      if (parsePositiveInt32(tail1, num1)) {
        const std::string_view head1 = token.substr(0, lastColon);
        const size_t prevColon = head1.rfind(':');
        int32_t num0 = 0;
        if (prevColon != std::string_view::npos && prevColon > 0 &&
            parsePositiveInt32(head1.substr(prevColon + 1), num0)) {
          pathPart = head1.substr(0, prevColon);
          line = num0;
          col = num1;
        } else {
          pathPart = head1;
          line = num1;
          col = 0;
        }
      }
    }
  }

  // Strip trailing `.` `,` `;` `:` from `pathPart` if any remained before a suffix.
  while (!pathPart.empty() &&
         (pathPart.back() == '.' || pathPart.back() == ',' || pathPart.back() == ';' || pathPart.back() == ':')) {
    pathPart.remove_suffix(1);
  }

  // Strip `a/` or `b/` git diff prefix when followed by a plausible path.
  if (pathPart.size() > 2 && (pathPart[0] == 'a' || pathPart[0] == 'b') && pathPart[1] == '/' &&
      pathPart[2] != '/' && isPlausibleFilePath(pathPart.substr(2))) {
    pathPart.remove_prefix(2);
  }

  if (!isPlausibleFilePath(pathPart)) {
    return std::nullopt;
  }

  if (line == 0) {
    line = parsePythonTracebackLine(lineText.substr(end));
  }

  TerminalFileLink link;
  link.path = std::string(pathPart);
  link.line = line;
  link.col = (line > 0) ? col : 0;
  link.startCol = static_cast<int>(start);
  link.endCol = static_cast<int>(end);
  return link;
}

std::optional<TerminalFileLink> extractTerminalFileLink(const TerminalLine &cells, int cellCol) {
  if (cells.empty() || cellCol < 0 || static_cast<size_t>(cellCol) >= cells.size()) {
    return std::nullopt;
  }
  int targetCol = cellCol;
  if (cells[static_cast<size_t>(targetCol)].width == 0 && targetCol > 0) {
    --targetCol;
  }

  std::string utf8Line;
  utf8Line.reserve(cells.size());
  std::vector<int> cellByteStart(cells.size() + 1, 0);
  std::vector<int> byteToCell;
  byteToCell.reserve(cells.size() + 16);

  for (size_t i = 0; i < cells.size(); ++i) {
    cellByteStart[i] = static_cast<int>(utf8Line.size());
    const TerminalCell &cell = cells[i];
    if (cell.width == 0) {
      continue;
    }
    const char32_t cp = (cell.codepoint == 0) ? U' ' : cell.codepoint;
    const size_t before = utf8Line.size();
    appendCodepointUtf8(cp, utf8Line);
    for (size_t b = before; b < utf8Line.size(); ++b) {
      byteToCell.push_back(static_cast<int>(i));
    }
  }
  cellByteStart[cells.size()] = static_cast<int>(utf8Line.size());

  const int targetByte = cellByteStart[static_cast<size_t>(targetCol)];
  if (targetByte < 0 || static_cast<size_t>(targetByte) >= utf8Line.size()) {
    return std::nullopt;
  }
  auto parsed = extractTerminalFileLink(std::string_view(utf8Line), targetByte);
  if (!parsed.has_value() || parsed->startCol < 0 || parsed->endCol <= parsed->startCol ||
      static_cast<size_t>(parsed->endCol - 1) >= byteToCell.size()) {
    return std::nullopt;
  }

  const int startCell = byteToCell[static_cast<size_t>(parsed->startCol)];
  const int lastCell = byteToCell[static_cast<size_t>(parsed->endCol - 1)];
  const int lastWidth = std::max<int>(1, cells[static_cast<size_t>(lastCell)].width);
  parsed->startCol = startCell;
  parsed->endCol = std::min<int>(static_cast<int>(cells.size()), lastCell + lastWidth);
  return parsed;
}

std::string formatTerminalFileLinkPayload(const TerminalFileLink &link) {
  std::string out = link.path;
  out.push_back('\x1F');
  out += std::to_string(std::max<int32_t>(0, link.line));
  out.push_back('\x1F');
  out += std::to_string(link.line > 0 ? std::max<int32_t>(0, link.col) : 0);
  return out;
}

} // namespace primec::ui
