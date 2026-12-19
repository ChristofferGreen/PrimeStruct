#pragma once

// The values of a property test (docs/spec/integration-and-tooling.md, Property tests): the types a parameterized
// `[test]` takes, a deterministic generator for them, and the shrinking of a failing value. A value is a tree whose
// leaves are the `i64` slots the generated entry function reads (PropertyWrapper.h), so the runner changes the inputs
// of a run by patching those slots in the compiled module and compiles the program once per test.

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace primec::property {

enum class TypeKind { Integer, Bool, Enum, Struct, Vector, Array };

// The most elements a generated `vector<T>` has, and the most a generated `array<T>` has (an array has one shape of the
// generated entry function per length, so its bound is smaller).
constexpr int MaxVectorLength = 6;
constexpr int MaxArrayLength = 3;

struct PropertyType {
  TypeKind kind = TypeKind::Integer;
  // The type as the generated entry function spells it (`i32`, `Pair`, `vector<i32>`).
  std::string spelling;
  // Integer: the value range (a `u64` stops at the largest `i64`, since a slot is an `i64`).
  int64_t minimum = 0;
  int64_t maximum = 0;
  // Enum: the entries, in declaration order.
  std::vector<std::string> entries;
  // Struct: the fields, in declaration order.
  std::vector<std::pair<std::string, std::shared_ptr<PropertyType>>> fields;
  // Vector and array: the element type and the longest length.
  std::shared_ptr<PropertyType> element;
  int maxLength = 0;
};

struct Value {
  // An integer, a bool (0 or 1), an enum entry index, or the length of a sequence.
  int64_t number = 0;
  // The fields of a struct, or the elements of a sequence (`maxLength` of them; those past the length do not count).
  std::vector<Value> parts;
};

// The number of `i64` slots a value of `type` has.
size_t slotCount(const PropertyType &type);

// Appends the slots of `value`, in the order the generated entry function numbers them.
void collectSlots(const PropertyType &type, const Value &value, std::vector<int64_t> &out);

// `3`, `true`, `Role.practice`, `Pair{left: 1, right: false}` or `[1, 2, 3]`.
std::string renderValue(const PropertyType &type, const Value &value);

// A deterministic generator (splitmix64): the same seed gives the same draws on every machine.
class Generator {
public:
  explicit Generator(uint64_t seed) : state_(seed) {
  }
  uint64_t next();
  // A value in [low, high].
  int64_t between(int64_t low, int64_t high);

private:
  uint64_t state_;
};

// The default value: every number 0 (clamped into the integer range), every sequence empty.
Value defaultValue(const PropertyType &type);

// Draws a value. Integers are biased to the edges of their range (0, 1, -1, the minimum and maximum and their
// neighbours) and to small magnitudes, and sequences to short lengths (empty and single-element ones among them).
Value generateValue(const PropertyType &type, Generator &generator);

// The simpler values to try in place of `value`, simplest first: closer to the default, shorter, with a smaller
// element. Every candidate is in range and differs from `value`.
std::vector<Value> shrinkCandidates(const PropertyType &type, const Value &value);

// The seed of trial `trial` of the test `path`: a hash of all three, so each test and trial draws on its own.
uint64_t trialSeed(uint64_t seed, const std::string &path, uint64_t trial);

} // namespace primec::property
