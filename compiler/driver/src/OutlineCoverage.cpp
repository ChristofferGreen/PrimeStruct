#include "primec/pipeline/OutlineCoverage.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

namespace primec {
namespace {

// The part of JSON the coverage document uses: strings, numbers, arrays and objects (null and booleans are kept as `Other`).
struct Json {
  enum class Kind { Other, Number, String, Array, Object };
  Kind kind = Kind::Other;
  uint64_t number = 0;
  std::string text;
  std::vector<Json> items;
  std::vector<std::pair<std::string, Json>> members;

  const Json *find(const std::string &key) const {
    for (const auto &member : members) {
      if (member.first == key) {
        return &member.second;
      }
    }
    return nullptr;
  }
};

class JsonReader {
public:
  explicit JsonReader(const std::string &text) : text_(text) {
  }

  bool parse(Json &out, std::string &error) {
    if (!value(out, 0)) {
      error = error_ + " at offset " + std::to_string(pos_);
      return false;
    }
    skipSpace();
    if (pos_ != text_.size()) {
      error = "unexpected text after the JSON value at offset " + std::to_string(pos_);
      return false;
    }
    return true;
  }

private:
  const std::string &text_;
  size_t pos_ = 0;
  std::string error_;

  bool fail(const std::string &message) {
    error_ = message;
    return false;
  }

  void skipSpace() {
    while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_])) != 0) {
      ++pos_;
    }
  }

  bool literal(const std::string &word) {
    if (text_.compare(pos_, word.size(), word) != 0) {
      return fail("unexpected character");
    }
    pos_ += word.size();
    return true;
  }

  // The string that starts at the quote at `pos_`.
  bool string(std::string &out) {
    ++pos_;
    while (pos_ < text_.size() && text_[pos_] != '"') {
      char c = text_[pos_++];
      if (c == '\\') {
        if (pos_ >= text_.size()) {
          break;
        }
        c = text_[pos_++];
        if (c == 'n') {
          c = '\n';
        } else if (c == 't') {
          c = '\t';
        } else if (c == 'r') {
          c = '\r';
        } else if (c == 'u') {
          if (pos_ + 4 > text_.size()) {
            return fail("bad escape");
          }
          // The compiler escapes only control characters this way.
          c = static_cast<char>(std::strtoul(text_.substr(pos_, 4).c_str(), nullptr, 16) & 0x7f);
          pos_ += 4;
        }
      }
      out += c;
    }
    if (pos_ >= text_.size()) {
      return fail("unterminated string");
    }
    ++pos_;
    return true;
  }

  // The members of the object or the items of the array that starts at `pos_`.
  bool container(Json &out, int depth) {
    const bool object = text_[pos_] == '{';
    const char close = object ? '}' : ']';
    out.kind = object ? Json::Kind::Object : Json::Kind::Array;
    ++pos_;
    skipSpace();
    if (pos_ < text_.size() && text_[pos_] == close) {
      ++pos_;
      return true;
    }
    while (true) {
      std::string key;
      if (object) {
        skipSpace();
        if (pos_ >= text_.size() || text_[pos_] != '"' || !string(key)) {
          return fail("expected a key");
        }
        skipSpace();
        if (pos_ >= text_.size() || text_[pos_] != ':') {
          return fail("expected ':'");
        }
        ++pos_;
      }
      Json member;
      if (!value(member, depth + 1)) {
        return false;
      }
      if (object) {
        out.members.emplace_back(std::move(key), std::move(member));
      } else {
        out.items.push_back(std::move(member));
      }
      skipSpace();
      if (pos_ < text_.size() && text_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (pos_ < text_.size() && text_[pos_] == close) {
        ++pos_;
        return true;
      }
      return fail("expected ',' or the end of the value");
    }
  }

  bool value(Json &out, int depth) {
    if (depth > 32) {
      return fail("too deeply nested");
    }
    skipSpace();
    if (pos_ >= text_.size()) {
      return fail("unexpected end");
    }
    const char c = text_[pos_];
    if (c == '"') {
      out.kind = Json::Kind::String;
      return string(out.text);
    }
    if (c == '{' || c == '[') {
      return container(out, depth);
    }
    if (c == 'n' || c == 't' || c == 'f') {
      return literal(c == 'n' ? "null" : (c == 't' ? "true" : "false"));
    }
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c)) != 0) {
      const size_t begin = pos_;
      while (pos_ < text_.size() &&
             (std::isdigit(static_cast<unsigned char>(text_[pos_])) != 0 || text_[pos_] == '-' ||
              text_[pos_] == '.' || text_[pos_] == 'e' || text_[pos_] == 'E' ||
              text_[pos_] == '+')) {
        ++pos_;
      }
      out.kind = Json::Kind::Number;
      out.number =
          c == '-' ? 0 : std::strtoull(text_.substr(begin, pos_ - begin).c_str(), nullptr, 10);
      return true;
    }
    return fail("unexpected character");
  }
};

std::optional<uint64_t> numberField(const Json &object, const std::string &key) {
  const Json *field = object.find(key);
  if (field == nullptr || field->kind != Json::Kind::Number) {
    return std::nullopt;
  }
  return field->number;
}

} // namespace

bool readOutlineCoverage(const std::string &json, OutlineCoverage &out, std::string &error) {
  out.definitions.clear();
  Json document;
  if (!JsonReader(json).parse(document, error)) {
    error = "the coverage is not JSON: " + error;
    return false;
  }
  if (document.kind != Json::Kind::Object || numberField(document, "coverageVersion") != 1) {
    error = "the coverage is not a coverageVersion 1 document";
    return false;
  }
  const Json *definitions = document.find("definitions");
  if (definitions == nullptr || definitions->kind != Json::Kind::Array) {
    error = "the coverage has no definitions";
    return false;
  }
  for (const Json &each : definitions->items) {
    const Json *path = each.find("path");
    if (path == nullptr || path->kind != Json::Kind::String) {
      error = "a definition of the coverage has no path";
      return false;
    }
    OutlineCoverageEntry entry;
    entry.reached = numberField(each, "reached").value_or(0);
    entry.total = numberField(each, "total");
    if (const Json *tests = each.find("tests");
        tests != nullptr && tests->kind == Json::Kind::Array) {
      for (const Json &test : tests->items) {
        if (test.kind == Json::Kind::String) {
          entry.tests.push_back(test.text);
        }
      }
    }
    std::sort(entry.tests.begin(), entry.tests.end());
    out.definitions[path->text] = std::move(entry);
  }
  return true;
}

bool loadOutlineCoverage(const std::string &path, OutlineCoverage &out, std::string &error) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    error = "cannot read the coverage file " + path;
    return false;
  }
  std::ostringstream text;
  text << file.rdbuf();
  return readOutlineCoverage(text.str(), out, error);
}

void addOutlineCoverage(OutlineCoverageEntry &into, const OutlineCoverageEntry &more) {
  into.reached += more.reached;
  if (more.total.has_value()) {
    into.total = into.total.value_or(0) + *more.total;
  }
  into.tests.insert(into.tests.end(), more.tests.begin(), more.tests.end());
  std::sort(into.tests.begin(), into.tests.end());
  into.tests.erase(std::unique(into.tests.begin(), into.tests.end()), into.tests.end());
}

} // namespace primec
