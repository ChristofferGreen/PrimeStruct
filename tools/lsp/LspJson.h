#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace primec::lsp {

struct JsonValue {
  using Array = std::vector<JsonValue>;
  using Object = std::map<std::string, JsonValue>;
  using Storage = std::variant<std::nullptr_t, bool, int64_t, double, std::string, Array, Object>;

  Storage value = nullptr;

  JsonValue() = default;
  JsonValue(std::nullptr_t) : value(nullptr) {
  }
  JsonValue(bool b) : value(b) {
  }
  JsonValue(int i) : value(static_cast<int64_t>(i)) {
  }
  JsonValue(int64_t i) : value(i) {
  }
  JsonValue(double d) : value(d) {
  }
  JsonValue(const char *s) : value(std::string(s)) {
  }
  JsonValue(std::string s) : value(std::move(s)) {
  }
  JsonValue(Array a) : value(std::move(a)) {
  }
  JsonValue(Object o) : value(std::move(o)) {
  }

  bool isNull() const {
    return std::holds_alternative<std::nullptr_t>(value);
  }
  bool isBool() const {
    return std::holds_alternative<bool>(value);
  }
  bool isInt() const {
    return std::holds_alternative<int64_t>(value);
  }
  bool isDouble() const {
    return std::holds_alternative<double>(value);
  }
  bool isNumber() const {
    return isInt() || isDouble();
  }
  bool isString() const {
    return std::holds_alternative<std::string>(value);
  }
  bool isArray() const {
    return std::holds_alternative<Array>(value);
  }
  bool isObject() const {
    return std::holds_alternative<Object>(value);
  }

  bool asBool(bool fallback = false) const {
    return isBool() ? std::get<bool>(value) : fallback;
  }
  int64_t asInt(int64_t fallback = 0) const {
    if (isInt()) {
      return std::get<int64_t>(value);
    }
    if (isDouble()) {
      return static_cast<int64_t>(std::get<double>(value));
    }
    return fallback;
  }
  const std::string &asString() const;
  const Array &asArray() const;
  const Object &asObject() const;

  const JsonValue *find(const std::string &key) const;
  std::string stringOr(const std::string &key, const std::string &fallback = {}) const;
  int64_t intOr(const std::string &key, int64_t fallback = 0) const;

  static JsonValue object() {
    return JsonValue(Object{});
  }
  static JsonValue array() {
    return JsonValue(Array{});
  }
};

std::string jsonEscape(std::string_view input);
std::string serializeJson(const JsonValue &value);
bool parseJson(std::string_view input, JsonValue &out, std::string &error);

} // namespace primec::lsp
