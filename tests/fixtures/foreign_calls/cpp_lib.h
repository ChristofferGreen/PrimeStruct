// A small C++20 library for the abi="cpp" tests: a class with RAII, const and mutating methods, overloads, a
// template, std::string_view, std::span and std::optional parameters and results, and methods that throw.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace cpplib {

inline int liveCounters = 0;
inline int liveCount() noexcept { return liveCounters; }

class Counter {
public:
  explicit Counter(int start) : value_(start) { ++liveCounters; }
  Counter(const Counter &) = delete;
  Counter(Counter &&other) noexcept : name_(std::move(other.name_)), value_(other.value_) {
    other.value_ = 0;
    ++liveCounters;
  }
  ~Counter() { --liveCounters; }
  int value() const noexcept { return value_; }
  void add(int amount) { value_ += amount; }
  void add(int amount, int times) { value_ += amount * times; }
  std::size_t countByte(std::string_view text, char byte) const;
  int sumSpan(std::span<const unsigned char> values) const;
  int checkedDivide(int divisor) const {
    if (divisor == 0) {
      throw std::runtime_error("division by zero");
    }
    return value_ / divisor;
  }

  std::optional<int> quotientOrNone(std::optional<int> divisor) const {
    if (!divisor || *divisor == 0) {
      return std::nullopt;
    }
    return value_ / *divisor;
  }
  float total(std::span<const float> values) const {
    float sum = 0;
    for (float v : values) {
      sum += v;
    }
    return sum;
  }
  void scale(std::span<int> values) const {
    for (int &v : values) {
      v *= value_;
    }
  }
  std::string_view label() const noexcept {
    return "counter";
  }
  // Views of memory the object owns: they stay valid until it is destroyed.
  std::string_view name() const noexcept { return name_; }
  std::string_view blank() const noexcept { return {}; }
  std::span<const unsigned char> nameBytes() const noexcept {
    return std::span<const unsigned char>(reinterpret_cast<const unsigned char *>(name_.data()), name_.size());
  }
  std::string_view checkedLabel(int length) const {
    if (length < 0) {
      throw std::runtime_error("negative length");
    }
    return std::string_view("counter").substr(0, static_cast<std::size_t>(length));
  }

private:
  std::string name_ = "counter-name";
  int value_;
};

class Tally {
public:
  explicit Tally(int count) : count_(count) {
    ++liveTallies;
  }
  Tally(const Tally &other) : count_(other.count_) {
    ++liveTallies;
  }
  ~Tally() {
    --liveTallies;
  }
  int count() const noexcept {
    return count_;
  }
  void bump() {
    ++count_;
  }

  static inline int liveTallies = 0;
  static int live() noexcept {
    return liveTallies;
  }

private:
  int count_;
};

inline int clampTo(int value, int low, int high) {
  return value < low ? low : (value > high ? high : value);
}

inline std::size_t Counter::countByte(std::string_view text, char byte) const {
  std::size_t count = 0;
  for (char c : text) {
    count += c == byte ? 1 : 0;
  }
  return count;
}

inline int Counter::sumSpan(std::span<const unsigned char> values) const {
  int sum = 0;
  for (unsigned char v : values) {
    sum += v;
  }
  return sum;
}

template <typename T> T twice(T value) { return value + value; }

inline std::size_t countByte(std::string_view text, char byte) {
  std::size_t count = 0;
  for (char c : text) {
    count += c == byte ? 1 : 0;
  }
  return count;
}

inline int sumSpan(std::span<const unsigned char> values) {
  int sum = 0;
  for (unsigned char v : values) {
    sum += v;
  }
  return sum;
}

} // namespace cpplib
