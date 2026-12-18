// A small C++20 library for the bindgen C++ tests: a class with RAII, const and mutating methods, overloads, a
// template, std::string_view and std::span parameters, and a method that throws.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>

namespace cpplib {

inline int liveCounters = 0;
inline int liveCount() noexcept {
  return liveCounters;
}

class Counter {
public:
  explicit Counter(int start) : value_(start) {
    ++liveCounters;
  }
  Counter(const Counter &) = delete;
  ~Counter() {
    --liveCounters;
  }
  int value() const noexcept {
    return value_;
  }
  void add(int amount) {
    value_ += amount;
  }
  void add(int amount, int times) {
    value_ += amount * times;
  }
  std::size_t countByte(std::string_view text, char byte) const;
  int sumSpan(std::span<const unsigned char> values) const;
  int checkedDivide(int divisor) const {
    if (divisor == 0) {
      throw std::runtime_error("division by zero");
    }
    return value_ / divisor;
  }

private:
  int value_;
};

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

template <typename T> T twice(T value) {
  return value + value;
}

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
