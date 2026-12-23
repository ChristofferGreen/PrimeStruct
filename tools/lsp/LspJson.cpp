#include "LspJson.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace primec::lsp {
namespace {

const std::string &emptyString() {
  static const std::string value;
  return value;
}

const JsonValue::Array &emptyArray() {
  static const JsonValue::Array value;
  return value;
}

const JsonValue::Object &emptyObject() {
  static const JsonValue::Object value;
  return value;
}

void appendUtf8(std::string &out, uint32_t cp) {
  if (cp <= 0x7F) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0x10FFFF) {
    out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

class JsonParser {
public:
  explicit JsonParser(std::string_view input) : input_(input) {
  }

  bool parse(JsonValue &out, std::string &error) {
    skipWhitespace();
    if (!parseValue(out, error)) {
      return false;
    }
    skipWhitespace();
    if (pos_ != input_.size()) {
      error = "unexpected trailing content at offset " + std::to_string(pos_);
      return false;
    }
    return true;
  }

private:
  void skipWhitespace() {
    while (pos_ < input_.size()) {
      const char ch = input_[pos_];
      if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
        ++pos_;
      } else {
        break;
      }
    }
  }

  bool consumeLiteral(std::string_view literal) {
    if (input_.substr(pos_, literal.size()) == literal) {
      pos_ += literal.size();
      return true;
    }
    return false;
  }

  bool parseHex4(uint32_t &out, std::string &error) {
    if (pos_ + 4 > input_.size()) {
      error = "incomplete unicode escape at offset " + std::to_string(pos_);
      return false;
    }
    uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      const char ch = input_[pos_ + static_cast<size_t>(i)];
      value <<= 4;
      if (ch >= '0' && ch <= '9') {
        value |= static_cast<uint32_t>(ch - '0');
      } else if (ch >= 'a' && ch <= 'f') {
        value |= static_cast<uint32_t>(10 + (ch - 'a'));
      } else if (ch >= 'A' && ch <= 'F') {
        value |= static_cast<uint32_t>(10 + (ch - 'A'));
      } else {
        error = "invalid hex digit in unicode escape at offset " + std::to_string(pos_);
        return false;
      }
    }
    pos_ += 4;
    out = value;
    return true;
  }

  bool parseString(std::string &out, std::string &error) {
    if (pos_ >= input_.size() || input_[pos_] != '"') {
      error = "expected '\"' at offset " + std::to_string(pos_);
      return false;
    }
    ++pos_;
    out.clear();
    while (pos_ < input_.size()) {
      const char ch = input_[pos_++];
      if (ch == '"') {
        return true;
      }
      if (static_cast<unsigned char>(ch) < 0x20) {
        error = "unescaped control character in string at offset " + std::to_string(pos_ - 1);
        return false;
      }
      if (ch != '\\') {
        out.push_back(ch);
        continue;
      }
      if (pos_ >= input_.size()) {
        error = "unterminated escape sequence";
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
        if (!parseHex4(cp, error)) {
          return false;
        }
        if (cp >= 0xD800 && cp <= 0xDBFF) {
          if (pos_ + 2 > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1] != 'u') {
            error = "missing low surrogate after high surrogate";
            return false;
          }
          pos_ += 2;
          uint32_t low = 0;
          if (!parseHex4(low, error)) {
            return false;
          }
          if (low < 0xDC00 || low > 0xDFFF) {
            error = "invalid low surrogate code unit";
            return false;
          }
          cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
        }
        appendUtf8(out, cp);
        break;
      }
      default:
        error = "invalid escape sequence at offset " + std::to_string(pos_ - 1);
        return false;
      }
    }
    error = "unterminated string literal";
    return false;
  }

  bool parseNumber(JsonValue &out, std::string &error) {
    const size_t start = pos_;
    if (pos_ < input_.size() && input_[pos_] == '-') {
      ++pos_;
    }
    if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
      error = "invalid number at offset " + std::to_string(start);
      return false;
    }
    if (input_[pos_] == '0') {
      ++pos_;
    } else {
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    bool isFloat = false;
    if (pos_ < input_.size() && input_[pos_] == '.') {
      isFloat = true;
      ++pos_;
      if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        error = "invalid fractional number at offset " + std::to_string(start);
        return false;
      }
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
      isFloat = true;
      ++pos_;
      if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
        ++pos_;
      }
      if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        error = "invalid exponent in number at offset " + std::to_string(start);
        return false;
      }
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    const std::string_view token = input_.substr(start, pos_ - start);
    if (!isFloat) {
      int64_t integer = 0;
      const auto res = std::from_chars(token.data(), token.data() + token.size(), integer);
      if (res.ec == std::errc{}) {
        out = JsonValue(integer);
        return true;
      }
    }
    std::string copy(token);
    char *end = nullptr;
    const double number = std::strtod(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || !std::isfinite(number)) {
      error = "number out of range at offset " + std::to_string(start);
      return false;
    }
    out = JsonValue(number);
    return true;
  }

  bool parseArray(JsonValue &out, std::string &error) {
    ++pos_; // skip '['
    JsonValue::Array arr;
    skipWhitespace();
    if (pos_ < input_.size() && input_[pos_] == ']') {
      ++pos_;
      out = JsonValue(std::move(arr));
      return true;
    }
    while (pos_ < input_.size()) {
      skipWhitespace();
      JsonValue item;
      if (!parseValue(item, error)) {
        return false;
      }
      arr.push_back(std::move(item));
      skipWhitespace();
      if (pos_ >= input_.size()) {
        break;
      }
      if (input_[pos_] == ']') {
        ++pos_;
        out = JsonValue(std::move(arr));
        return true;
      }
      if (input_[pos_] != ',') {
        error = "expected ',' or ']' in array at offset " + std::to_string(pos_);
        return false;
      }
      ++pos_;
    }
    error = "unterminated array";
    return false;
  }

  bool parseObject(JsonValue &out, std::string &error) {
    ++pos_; // skip '{'
    JsonValue::Object obj;
    skipWhitespace();
    if (pos_ < input_.size() && input_[pos_] == '}') {
      ++pos_;
      out = JsonValue(std::move(obj));
      return true;
    }
    while (pos_ < input_.size()) {
      skipWhitespace();
      std::string key;
      if (!parseString(key, error)) {
        return false;
      }
      skipWhitespace();
      if (pos_ >= input_.size() || input_[pos_] != ':') {
        error = "expected ':' after object key at offset " + std::to_string(pos_);
        return false;
      }
      ++pos_;
      skipWhitespace();
      JsonValue val;
      if (!parseValue(val, error)) {
        return false;
      }
      obj[std::move(key)] = std::move(val);
      skipWhitespace();
      if (pos_ >= input_.size()) {
        break;
      }
      if (input_[pos_] == '}') {
        ++pos_;
        out = JsonValue(std::move(obj));
        return true;
      }
      if (input_[pos_] != ',') {
        error = "expected ',' or '}' in object at offset " + std::to_string(pos_);
        return false;
      }
      ++pos_;
    }
    error = "unterminated object";
    return false;
  }

  bool parseValue(JsonValue &out, std::string &error) {
    if (pos_ >= input_.size()) {
      error = "unexpected end of JSON input";
      return false;
    }
    if (depth_ >= 128) {
      error = "JSON nesting depth exceeded";
      return false;
    }
    const char ch = input_[pos_];
    if (ch == '{') {
      ++depth_;
      const bool ok = parseObject(out, error);
      --depth_;
      return ok;
    }
    if (ch == '[') {
      ++depth_;
      const bool ok = parseArray(out, error);
      --depth_;
      return ok;
    }
    if (ch == '"') {
      std::string str;
      if (!parseString(str, error)) {
        return false;
      }
      out = JsonValue(std::move(str));
      return true;
    }
    if (ch == 't' && consumeLiteral("true")) {
      out = JsonValue(true);
      return true;
    }
    if (ch == 'f' && consumeLiteral("false")) {
      out = JsonValue(false);
      return true;
    }
    if (ch == 'n' && consumeLiteral("null")) {
      out = JsonValue(nullptr);
      return true;
    }
    if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch))) {
      return parseNumber(out, error);
    }
    error = "unexpected token at offset " + std::to_string(pos_);
    return false;
  }

  std::string_view input_;
  size_t pos_ = 0;
  int depth_ = 0;
};

void writeJson(const JsonValue &value, std::string &out) {
  if (value.isNull()) {
    out += "null";
  } else if (value.isBool()) {
    out += value.asBool() ? "true" : "false";
  } else if (value.isInt()) {
    out += std::to_string(std::get<int64_t>(value.value));
  } else if (value.isDouble()) {
    std::ostringstream oss;
    oss << std::get<double>(value.value);
    out += oss.str();
  } else if (value.isString()) {
    out.push_back('"');
    out += jsonEscape(value.asString());
    out.push_back('"');
  } else if (value.isArray()) {
    out.push_back('[');
    const auto &arr = value.asArray();
    for (size_t i = 0; i < arr.size(); ++i) {
      if (i > 0) {
        out.push_back(',');
      }
      writeJson(arr[i], out);
    }
    out.push_back(']');
  } else if (value.isObject()) {
    out.push_back('{');
    const auto &obj = value.asObject();
    bool first = true;
    for (const auto &[k, v] : obj) {
      if (!first) {
        out.push_back(',');
      }
      first = false;
      out.push_back('"');
      out += jsonEscape(k);
      out += "\":";
      writeJson(v, out);
    }
    out.push_back('}');
  }
}

} // namespace

const std::string &JsonValue::asString() const {
  return isString() ? std::get<std::string>(value) : emptyString();
}

const JsonValue::Array &JsonValue::asArray() const {
  return isArray() ? std::get<Array>(value) : emptyArray();
}

const JsonValue::Object &JsonValue::asObject() const {
  return isObject() ? std::get<Object>(value) : emptyObject();
}

const JsonValue *JsonValue::find(const std::string &key) const {
  if (!isObject()) {
    return nullptr;
  }
  const auto &obj = std::get<Object>(value);
  const auto it = obj.find(key);
  return it == obj.end() ? nullptr : &it->second;
}

std::string JsonValue::stringOr(const std::string &key, const std::string &fallback) const {
  const JsonValue *v = find(key);
  return (v != nullptr && v->isString()) ? v->asString() : fallback;
}

int64_t JsonValue::intOr(const std::string &key, int64_t fallback) const {
  const JsonValue *v = find(key);
  return (v != nullptr && v->isNumber()) ? v->asInt(fallback) : fallback;
}

std::string jsonEscape(std::string_view input) {
  std::string out;
  out.reserve(input.size() + 8);
  for (unsigned char ch : input) {
    switch (ch) {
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
      if (ch < 0x20) {
        static constexpr char kHex[] = "0123456789abcdef";
        out += "\\u00";
        out.push_back(kHex[(ch >> 4) & 0x0F]);
        out.push_back(kHex[ch & 0x0F]);
      } else {
        out.push_back(static_cast<char>(ch));
      }
      break;
    }
  }
  return out;
}

std::string serializeJson(const JsonValue &value) {
  std::string out;
  writeJson(value, out);
  return out;
}

bool parseJson(std::string_view input, JsonValue &out, std::string &error) {
  JsonParser parser(input);
  return parser.parse(out, error);
}

} // namespace primec::lsp
