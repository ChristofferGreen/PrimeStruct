#include "primec/ui/LspClient.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace primec::ui {

namespace {

constexpr size_t kMaxJsonDepth = 128;

int hexValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return 10 + (c - 'a');
  }
  if (c >= 'A' && c <= 'F') {
    return 10 + (c - 'A');
  }
  return -1;
}

bool isUnreservedUriByte(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         c == '-' || c == '.' || c == '_' || c == '~' || c == '/';
}

void appendUtf8(std::string &out, uint32_t cp) {
  if (cp <= 0x7Fu) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FFu) {
    out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp <= 0xFFFFu) {
    out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp <= 0x10FFFFu) {
    out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  }
}

class JsonParser {
public:
  explicit JsonParser(std::string_view input) : input_(input) {}

  bool parse(LspJson &out, std::string *error) {
    skipWs();
    if (!parseValue(out, 0, error)) {
      return false;
    }
    skipWs();
    if (pos_ != input_.size()) {
      setError(error, "trailing characters after JSON value");
      return false;
    }
    return true;
  }

private:
  void setError(std::string *error, const char *msg) {
    if (error != nullptr) {
      *error = msg;
    }
  }

  void skipWs() {
    while (pos_ < input_.size()) {
      const char c = input_[pos_];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        ++pos_;
      } else {
        break;
      }
    }
  }

  bool consumeLiteral(std::string_view lit) {
    if (input_.substr(pos_, lit.size()) == lit) {
      pos_ += lit.size();
      return true;
    }
    return false;
  }

  bool parseHex4(uint32_t &out) {
    if (pos_ + 4 > input_.size()) {
      return false;
    }
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
      const int h = hexValue(input_[pos_ + static_cast<size_t>(i)]);
      if (h < 0) {
        return false;
      }
      v = (v << 4) | static_cast<uint32_t>(h);
    }
    pos_ += 4;
    out = v;
    return true;
  }

  bool parseString(std::string &out, std::string *error) {
    if (pos_ >= input_.size() || input_[pos_] != '"') {
      setError(error, "expected string");
      return false;
    }
    ++pos_;
    out.clear();
    while (pos_ < input_.size()) {
      const char c = input_[pos_++];
      if (c == '"') {
        return true;
      }
      if (c != '\\') {
        out.push_back(c);
        continue;
      }
      if (pos_ >= input_.size()) {
        setError(error, "unterminated escape sequence");
        return false;
      }
      const char esc = input_[pos_++];
      switch (esc) {
      case '"':
        out.push_back('"');
        break;
      case '\\':
        out.push_back('\\');
        break;
      case '/':
        out.push_back('/');
        break;
      case 'b':
        out.push_back('\b');
        break;
      case 'f':
        out.push_back('\f');
        break;
      case 'n':
        out.push_back('\n');
        break;
      case 'r':
        out.push_back('\r');
        break;
      case 't':
        out.push_back('\t');
        break;
      case 'u': {
        uint32_t cp = 0;
        if (!parseHex4(cp)) {
          setError(error, "invalid unicode escape");
          return false;
        }
        if (cp >= 0xD800u && cp <= 0xDBFFu) {
          if (pos_ + 2 <= input_.size() && input_[pos_] == '\\' && input_[pos_ + 1] == 'u') {
            pos_ += 2;
            uint32_t low = 0;
            if (!parseHex4(low) || low < 0xDC00u || low > 0xDFFFu) {
              setError(error, "invalid UTF-16 surrogate pair");
              return false;
            }
            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
          } else {
            setError(error, "unpaired high surrogate");
            return false;
          }
        }
        appendUtf8(out, cp);
        break;
      }
      default:
        setError(error, "unknown escape character");
        return false;
      }
    }
    setError(error, "unterminated string");
    return false;
  }

  bool parseNumber(double &out, std::string *error) {
    const size_t start = pos_;
    if (pos_ < input_.size() && input_[pos_] == '-') {
      ++pos_;
    }
    if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
      setError(error, "invalid number");
      return false;
    }
    if (input_[pos_] == '0') {
      ++pos_;
    } else {
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    if (pos_ < input_.size() && input_[pos_] == '.') {
      ++pos_;
      if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        setError(error, "invalid fractional number");
        return false;
      }
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
      ++pos_;
      if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
        ++pos_;
      }
      if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        setError(error, "invalid exponent");
        return false;
      }
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    const std::string token(input_.substr(start, pos_ - start));
    char *endPtr = nullptr;
    out = std::strtod(token.c_str(), &endPtr);
    if (endPtr == token.c_str() || !std::isfinite(out)) {
      setError(error, "number out of range");
      return false;
    }
    return true;
  }

  bool parseValue(LspJson &out, size_t depth, std::string *error) {
    if (depth > kMaxJsonDepth) {
      setError(error, "JSON nesting too deep");
      return false;
    }
    skipWs();
    if (pos_ >= input_.size()) {
      setError(error, "unexpected end of JSON");
      return false;
    }
    const char c = input_[pos_];
    if (c == 'n') {
      if (!consumeLiteral("null")) {
        setError(error, "invalid literal");
        return false;
      }
      out = LspJson{};
      return true;
    }
    if (c == 't') {
      if (!consumeLiteral("true")) {
        setError(error, "invalid literal");
        return false;
      }
      out.kind = LspJson::Kind::Bool;
      out.boolValue = true;
      return true;
    }
    if (c == 'f') {
      if (!consumeLiteral("false")) {
        setError(error, "invalid literal");
        return false;
      }
      out.kind = LspJson::Kind::Bool;
      out.boolValue = false;
      return true;
    }
    if (c == '"') {
      out.kind = LspJson::Kind::String;
      return parseString(out.stringValue, error);
    }
    if (c == '[') {
      out.kind = LspJson::Kind::Array;
      ++pos_;
      skipWs();
      if (pos_ < input_.size() && input_[pos_] == ']') {
        ++pos_;
        return true;
      }
      while (pos_ < input_.size()) {
        LspJson elem;
        if (!parseValue(elem, depth + 1, error)) {
          return false;
        }
        out.arrayValue.push_back(std::move(elem));
        skipWs();
        if (pos_ >= input_.size()) {
          break;
        }
        if (input_[pos_] == ',') {
          ++pos_;
          continue;
        }
        if (input_[pos_] == ']') {
          ++pos_;
          return true;
        }
        setError(error, "expected ',' or ']' in array");
        return false;
      }
      setError(error, "unterminated array");
      return false;
    }
    if (c == '{') {
      out.kind = LspJson::Kind::Object;
      ++pos_;
      skipWs();
      if (pos_ < input_.size() && input_[pos_] == '}') {
        ++pos_;
        return true;
      }
      while (pos_ < input_.size()) {
        skipWs();
        std::string key;
        if (!parseString(key, error)) {
          return false;
        }
        skipWs();
        if (pos_ >= input_.size() || input_[pos_] != ':') {
          setError(error, "expected ':' in object");
          return false;
        }
        ++pos_;
        LspJson val;
        if (!parseValue(val, depth + 1, error)) {
          return false;
        }
        out.objectValue[std::move(key)] = std::move(val);
        skipWs();
        if (pos_ >= input_.size()) {
          break;
        }
        if (input_[pos_] == ',') {
          ++pos_;
          continue;
        }
        if (input_[pos_] == '}') {
          ++pos_;
          return true;
        }
        setError(error, "expected ',' or '}' in object");
        return false;
      }
      setError(error, "unterminated object");
      return false;
    }
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
      out.kind = LspJson::Kind::Number;
      return parseNumber(out.numberValue, error);
    }
    setError(error, "unexpected character in JSON");
    return false;
  }

  std::string_view input_;
  size_t pos_ = 0;
};

int32_t mapUtf16ToByteCol(const std::string &path,
                          int32_t line1Based,
                          int32_t utf16Col0Based,
                          const LspLineLookup &lineLookup) {
  if (utf16Col0Based <= 0) {
    return 1;
  }
  if (lineLookup) {
    std::string lineText;
    if (lineLookup(path, line1Based, lineText)) {
      return lspUtf16ColToUtf8Byte(lineText, utf16Col0Based);
    }
  }
  return utf16Col0Based + 1;
}

bool parseLocationObject(const LspJson &obj,
                         const LspLineLookup &lineLookup,
                         LspLocation &out) {
  if (!obj.isObject()) {
    return false;
  }
  const LspJson *uriVal = obj.find("uri");
  const LspJson *rangeVal = obj.find("range");
  if (uriVal == nullptr) {
    uriVal = obj.find("targetUri");
    rangeVal = obj.find("targetSelectionRange");
    if (rangeVal == nullptr) {
      rangeVal = obj.find("targetRange");
    }
  }
  if (uriVal == nullptr || !uriVal->isString() || rangeVal == nullptr || !rangeVal->isObject()) {
    return false;
  }
  const LspJson *startVal = rangeVal->find("start");
  if (startVal == nullptr || !startVal->isObject()) {
    return false;
  }
  const LspJson *lineVal = startVal->find("line");
  const LspJson *charVal = startVal->find("character");
  if (lineVal == nullptr || !lineVal->isNumber()) {
    return false;
  }
  out.path = lspUriToPath(uriVal->asString());
  out.line = std::max<int32_t>(1, static_cast<int32_t>(lineVal->asInt(0)) + 1);
  const int32_t utf16Col = charVal != nullptr ? static_cast<int32_t>(charVal->asInt(0)) : 0;
  out.column = mapUtf16ToByteCol(out.path, out.line, utf16Col, lineLookup);
  return !out.path.empty();
}

void appendMarkedString(std::string &out, const LspJson &val) {
  std::string piece;
  if (val.isString()) {
    piece = val.asString();
  } else if (val.isObject()) {
    if (const LspJson *v = val.find("value"); v != nullptr && v->isString()) {
      piece = v->asString();
    }
  }
  if (piece.empty()) {
    return;
  }
  if (!out.empty()) {
    out += "\n";
  }
  out += piece;
}

bool parseContentLength(std::string_view headers, size_t &outLength) {
  size_t pos = 0;
  while (pos < headers.size()) {
    size_t lineEnd = headers.find("\r\n", pos);
    const std::string_view line =
        lineEnd == std::string_view::npos ? headers.substr(pos) : headers.substr(pos, lineEnd - pos);
    pos = lineEnd == std::string_view::npos ? headers.size() : lineEnd + 2;
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos) {
      continue;
    }
    std::string key(line.substr(0, colon));
    for (char &ch : key) {
      ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    if (key != "content-length") {
      continue;
    }
    std::string_view val = line.substr(colon + 1);
    while (!val.empty() && (val.front() == ' ' || val.front() == '\t')) {
      val.remove_prefix(1);
    }
    while (!val.empty() && (val.back() == ' ' || val.back() == '\t')) {
      val.remove_suffix(1);
    }
    if (val.empty()) {
      return false;
    }
    size_t len = 0;
    for (char ch : val) {
      if (ch < '0' || ch > '9') {
        return false;
      }
      len = len * 10u + static_cast<size_t>(ch - '0');
      if (len > (64u << 20)) {
        return false;
      }
    }
    outLength = len;
    return true;
  }
  return false;
}

} // namespace

std::string sanitizeLspField(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (char ch : text) {
    if (ch == '\r') {
      continue;
    }
    if (ch == '\n' || ch == '\t' || ch == '\x1F') {
      out.push_back(' ');
    } else {
      out.push_back(ch);
    }
  }
  while (!out.empty() && out.back() == ' ') {
    out.pop_back();
  }
  return out;
}

std::string formatDiagnosticsUs(const std::vector<LspDiagnostic> &diagnostics) {
  std::string out;
  for (size_t i = 0; i < diagnostics.size(); ++i) {
    const LspDiagnostic &d = diagnostics[i];
    if (i > 0) {
      out.push_back('\x1F');
    }
    out += std::to_string(d.line) + "\t" + std::to_string(d.startCol) + "\t" +
           std::to_string(d.endCol) + "\t" + std::to_string(d.severity) + "\t" +
           sanitizeLspField(d.message);
  }
  return out;
}

std::vector<LspDiagnostic> parseDiagnosticsUs(const char *diagnosticsUs) {
  std::vector<LspDiagnostic> result;
  if (diagnosticsUs == nullptr || *diagnosticsUs == '\0') {
    return result;
  }
  const std::string_view input(diagnosticsUs);
  size_t from = 0;
  while (from <= input.size()) {
    const size_t sep = input.find('\x1F', from);
    const std::string_view row =
        sep == std::string_view::npos ? input.substr(from) : input.substr(from, sep - from);
    if (!row.empty()) {
      std::vector<std::string_view> fields;
      size_t fStart = 0;
      for (int i = 0; i < 4; ++i) {
        const size_t tab = row.find('\t', fStart);
        if (tab == std::string_view::npos) {
          break;
        }
        fields.push_back(row.substr(fStart, tab - fStart));
        fStart = tab + 1;
      }
      if (fields.size() == 4) {
        LspDiagnostic d;
        d.line = std::max<int32_t>(1, std::atoi(std::string(fields[0]).c_str()));
        d.startCol = std::max<int32_t>(1, std::atoi(std::string(fields[1]).c_str()));
        d.endCol = std::max<int32_t>(1, std::atoi(std::string(fields[2]).c_str()));
        d.severity = std::atoi(std::string(fields[3]).c_str());
        if (d.severity < 1 || d.severity > 3) {
          d.severity = 3;
        }
        d.message = std::string(row.substr(fStart));
        result.push_back(std::move(d));
      }
    }
    if (sep == std::string_view::npos) {
      break;
    }
    from = sep + 1;
  }
  return result;
}

std::string formatDiagnosticsEventPayload(const std::string &filePath,
                                          const std::vector<LspDiagnostic> &diagnostics) {
  std::string out = sanitizeLspField(filePath);
  if (!diagnostics.empty()) {
    out.push_back('\x1F');
    out += formatDiagnosticsUs(diagnostics);
  }
  return out;
}

std::string formatLocationsEventPayload(const std::vector<LspLocation> &locations) {
  std::string out;
  for (size_t i = 0; i < locations.size(); ++i) {
    if (i > 0) {
      out.push_back('\x1F');
    }
    out += sanitizeLspField(locations[i].path) + "\t" + std::to_string(locations[i].line) + "\t" +
           std::to_string(locations[i].column);
  }
  return out;
}

std::string lspNormalizePath(const std::string &path) {
  if (path.empty()) {
    return {};
  }
  std::error_code ec;
  const std::filesystem::path p(path);
  const std::filesystem::path abs = p.is_absolute() ? p : std::filesystem::absolute(p, ec);
  if (ec) {
    return path;
  }
  return abs.lexically_normal().string();
}

std::string lspPathToUri(const std::string &path) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  const std::string norm = lspNormalizePath(path);
  if (norm.empty()) {
    return {};
  }
  std::string uri = "file://";
  if (norm.front() != '/') {
    uri.push_back('/');
  }
  for (unsigned char c : norm) {
    if (isUnreservedUriByte(c)) {
      uri.push_back(static_cast<char>(c));
    } else {
      uri.push_back('%');
      uri.push_back(kHex[c >> 4]);
      uri.push_back(kHex[c & 0x0Fu]);
    }
  }
  return uri;
}

std::string lspUriToPath(const std::string &uri) {
  constexpr std::string_view kScheme = "file://";
  std::string_view rest = uri;
  if (rest.substr(0, kScheme.size()) == kScheme) {
    rest.remove_prefix(kScheme.size());
    if (rest.substr(0, 9) == "localhost") {
      rest.remove_prefix(9);
    }
  }
  std::string out;
  out.reserve(rest.size());
  for (size_t i = 0; i < rest.size(); ++i) {
    if (rest[i] == '%' && i + 2 < rest.size()) {
      const int hi = hexValue(rest[i + 1]);
      const int lo = hexValue(rest[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    out.push_back(rest[i]);
  }
  return out;
}

std::string lspJsonEscape(std::string_view text) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(text.size() + 2);
  out.push_back('"');
  for (unsigned char c : text) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\b':
      out += "\\b";
      break;
    case '\f':
      out += "\\f";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (c < 0x20u) {
        out += "\\u00";
        out.push_back(kHex[c >> 4]);
        out.push_back(kHex[c & 0x0Fu]);
      } else {
        out.push_back(static_cast<char>(c));
      }
      break;
    }
  }
  out.push_back('"');
  return out;
}

std::string lspFrameMessage(std::string_view jsonBody) {
  std::string out = "Content-Length: " + std::to_string(jsonBody.size()) + "\r\n\r\n";
  out.append(jsonBody);
  return out;
}

int32_t lspUtf8ByteColToUtf16(std::string_view lineText, int32_t byteCol1Based) {
  if (byteCol1Based <= 1) {
    return 0;
  }
  const size_t target = std::min(static_cast<size_t>(byteCol1Based - 1), lineText.size());
  size_t i = 0;
  int32_t utf16 = 0;
  while (i < target) {
    const unsigned char c = static_cast<unsigned char>(lineText[i]);
    const size_t len = c < 0x80u ? 1 : c < 0xE0u ? 2 : c < 0xF0u ? 3 : 4;
    if (i + len > target) {
      break;
    }
    utf16 += len == 4 ? 2 : 1;
    i += len;
  }
  return utf16;
}

int32_t lspUtf16ColToUtf8Byte(std::string_view lineText, int32_t utf16Col0Based) {
  if (utf16Col0Based <= 0) {
    return 1;
  }
  size_t i = 0;
  int32_t utf16 = 0;
  while (i < lineText.size() && utf16 < utf16Col0Based) {
    const unsigned char c = static_cast<unsigned char>(lineText[i]);
    const size_t len = c < 0x80u ? 1 : c < 0xE0u ? 2 : c < 0xF0u ? 3 : 4;
    const int32_t units = len == 4 ? 2 : 1;
    if (utf16 + units > utf16Col0Based) {
      break;
    }
    utf16 += units;
    i += len;
    if (i > lineText.size()) {
      i = lineText.size();
      break;
    }
  }
  return static_cast<int32_t>(i) + 1;
}

bool parseLspJson(std::string_view input, LspJson &out, std::string *error) {
  JsonParser parser(input);
  return parser.parse(out, error);
}

std::vector<LspDiagnostic> parseLspPublishDiagnostics(const LspJson &params,
                                                      std::string &outPath,
                                                      const LspLineLookup &lineLookup) {
  std::vector<LspDiagnostic> out;
  outPath.clear();
  if (!params.isObject()) {
    return out;
  }
  const LspJson *uriVal = params.find("uri");
  if (uriVal == nullptr || !uriVal->isString()) {
    return out;
  }
  outPath = lspUriToPath(uriVal->asString());
  const LspJson *diagsVal = params.find("diagnostics");
  if (diagsVal == nullptr || !diagsVal->isArray()) {
    return out;
  }
  for (const LspJson &item : diagsVal->arrayValue) {
    if (!item.isObject()) {
      continue;
    }
    const LspJson *range = item.find("range");
    const LspJson *msg = item.find("message");
    if (range == nullptr || !range->isObject()) {
      continue;
    }
    const LspJson *start = range->find("start");
    const LspJson *end = range->find("end");
    if (start == nullptr || !start->isObject()) {
      continue;
    }
    const LspJson *sLine = start->find("line");
    const LspJson *sChar = start->find("character");
    const LspJson *eLine = end != nullptr ? end->find("line") : nullptr;
    const LspJson *eChar = end != nullptr ? end->find("character") : nullptr;
    LspDiagnostic d;
    const int32_t startLine0 = sLine != nullptr ? static_cast<int32_t>(sLine->asInt(0)) : 0;
    const int32_t startChar0 = sChar != nullptr ? static_cast<int32_t>(sChar->asInt(0)) : 0;
    d.line = std::max<int32_t>(1, startLine0 + 1);
    d.startCol = mapUtf16ToByteCol(outPath, d.line, startChar0, lineLookup);
    if (eLine != nullptr && static_cast<int32_t>(eLine->asInt(startLine0)) == startLine0 &&
        eChar != nullptr) {
      d.endCol = mapUtf16ToByteCol(outPath, d.line, static_cast<int32_t>(eChar->asInt(startChar0)), lineLookup);
    } else {
      d.endCol = d.startCol;
    }
    int32_t sev = 3;
    if (const LspJson *sevVal = item.find("severity"); sevVal != nullptr && sevVal->isNumber()) {
      const int32_t raw = static_cast<int32_t>(sevVal->asInt(3));
      sev = (raw == 1) ? 1 : (raw == 2) ? 2 : 3;
    }
    d.severity = sev;
    d.message = (msg != nullptr && msg->isString()) ? sanitizeLspField(msg->asString()) : "";
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<LspLocation> parseLspDefinitionResult(const LspJson &result,
                                                  const LspLineLookup &lineLookup) {
  std::vector<LspLocation> out;
  if (result.isNull()) {
    return out;
  }
  if (result.isObject()) {
    LspLocation loc;
    if (parseLocationObject(result, lineLookup, loc)) {
      out.push_back(std::move(loc));
    }
    return out;
  }
  if (result.isArray()) {
    for (const LspJson &entry : result.arrayValue) {
      LspLocation loc;
      if (parseLocationObject(entry, lineLookup, loc)) {
        out.push_back(std::move(loc));
      }
    }
  }
  return out;
}

std::string parseLspHoverResult(const LspJson &result) {
  if (!result.isObject()) {
    return {};
  }
  const LspJson *contents = result.find("contents");
  if (contents == nullptr || contents->isNull()) {
    return {};
  }
  std::string out;
  if (contents->isString() || contents->isObject()) {
    appendMarkedString(out, *contents);
  } else if (contents->isArray()) {
    for (const LspJson &entry : contents->arrayValue) {
      appendMarkedString(out, entry);
    }
  }
  return out;
}

void LspMessageFramer::feed(std::string_view chunk) {
  buffer_.append(chunk);
}

bool LspMessageFramer::popMessage(std::string &outJsonBody) {
  for (;;) {
    const size_t headerEnd = buffer_.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
      return false;
    }
    size_t contentLen = 0;
    if (!parseContentLength(std::string_view(buffer_.data(), headerEnd), contentLen)) {
      buffer_.erase(0, headerEnd + 4);
      continue;
    }
    const size_t totalNeeded = headerEnd + 4 + contentLen;
    if (buffer_.size() < totalNeeded) {
      return false;
    }
    outJsonBody = buffer_.substr(headerEnd + 4, contentLen);
    buffer_.erase(0, totalNeeded);
    return true;
  }
}

} // namespace primec::ui
