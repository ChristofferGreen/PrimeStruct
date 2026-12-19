#include "PropertyValue.h"

#include <algorithm>
#include <limits>

namespace primec::property {

namespace {

// The value of the range closest to 0.
int64_t simplestNumber(const PropertyType &type) {
  return std::clamp<int64_t>(0, type.minimum, type.maximum);
}

int64_t clampToRange(const PropertyType &type, int64_t value) {
  return std::clamp<int64_t>(value, type.minimum, type.maximum);
}

int64_t drawNumber(const PropertyType &type, Generator &generator) {
  const int64_t low = type.minimum;
  const int64_t high = type.maximum;
  const uint64_t roll = generator.next() % 100;
  if (roll < 40) {
    const int64_t edges[] = {0, 1, -1, 2, low, high, low + 1, high - 1};
    return clampToRange(type, edges[generator.next() % (sizeof(edges) / sizeof(edges[0]))]);
  }
  if (roll < 85) {
    return clampToRange(type, generator.between(-16, 16));
  }
  return generator.between(low, high);
}

// Appends `candidate` unless it is `value` or already listed.
void addNumber(std::vector<int64_t> &out, int64_t value, int64_t candidate) {
  if (candidate != value && std::find(out.begin(), out.end(), candidate) == out.end()) {
    out.push_back(candidate);
  }
}

std::vector<int64_t> numberCandidates(const PropertyType &type, int64_t value) {
  std::vector<int64_t> out;
  const int64_t target = simplestNumber(type);
  addNumber(out, value, target);
  if (value != target) {
    // Halve the distance to the target, then step by one.
    const __int128 distance = static_cast<__int128>(value) - target;
    addNumber(out, value, static_cast<int64_t>(target + distance / 2));
    addNumber(out, value, value > target ? value - 1 : value + 1);
  }
  return out;
}

Value defaultElement(const PropertyType &type);

void fillDefault(const PropertyType &type, Value &value) {
  switch (type.kind) {
  case TypeKind::Integer:
    value.number = simplestNumber(type);
    break;
  case TypeKind::Bool:
  case TypeKind::Enum:
    value.number = 0;
    break;
  case TypeKind::Struct:
    for (const auto &field : type.fields) {
      value.parts.push_back(defaultElement(*field.second));
    }
    break;
  case TypeKind::Vector:
  case TypeKind::Array:
    value.number = 0;
    for (int i = 0; i < type.maxLength; ++i) {
      value.parts.push_back(defaultElement(*type.element));
    }
    break;
  }
}

Value defaultElement(const PropertyType &type) {
  Value value;
  fillDefault(type, value);
  return value;
}

} // namespace

size_t slotCount(const PropertyType &type) {
  switch (type.kind) {
  case TypeKind::Integer:
  case TypeKind::Bool:
  case TypeKind::Enum:
    return 1;
  case TypeKind::Struct: {
    size_t total = 0;
    for (const auto &field : type.fields) {
      total += slotCount(*field.second);
    }
    return total;
  }
  case TypeKind::Vector:
  case TypeKind::Array:
    return 1 + static_cast<size_t>(type.maxLength) * slotCount(*type.element);
  }
  return 0;
}

void collectSlots(const PropertyType &type, const Value &value, std::vector<int64_t> &out) {
  switch (type.kind) {
  case TypeKind::Integer:
  case TypeKind::Bool:
  case TypeKind::Enum:
    out.push_back(value.number);
    return;
  case TypeKind::Struct:
    for (size_t i = 0; i < type.fields.size(); ++i) {
      collectSlots(*type.fields[i].second, value.parts[i], out);
    }
    return;
  case TypeKind::Vector:
  case TypeKind::Array:
    out.push_back(value.number);
    for (const Value &part : value.parts) {
      collectSlots(*type.element, part, out);
    }
    return;
  }
}

std::string renderValue(const PropertyType &type, const Value &value) {
  switch (type.kind) {
  case TypeKind::Integer:
    return std::to_string(value.number);
  case TypeKind::Bool:
    return value.number != 0 ? "true" : "false";
  case TypeKind::Enum: {
    const size_t index = static_cast<size_t>(value.number);
    const std::string entry =
        index < type.entries.size() ? type.entries[index] : std::to_string(value.number);
    return type.spelling + "." + entry;
  }
  case TypeKind::Struct: {
    std::string text = type.spelling + "{";
    for (size_t i = 0; i < type.fields.size(); ++i) {
      if (i != 0) {
        text += ", ";
      }
      text += type.fields[i].first + ": " + renderValue(*type.fields[i].second, value.parts[i]);
    }
    return text + "}";
  }
  case TypeKind::Vector:
  case TypeKind::Array: {
    std::string text = "[";
    for (int64_t i = 0; i < value.number; ++i) {
      if (i != 0) {
        text += ", ";
      }
      text += renderValue(*type.element, value.parts[static_cast<size_t>(i)]);
    }
    return text + "]";
  }
  }
  return {};
}

uint64_t Generator::next() {
  state_ += 0x9E3779B97F4A7C15ull;
  uint64_t z = state_;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

int64_t Generator::between(int64_t low, int64_t high) {
  if (high <= low) {
    return low;
  }
  const unsigned __int128 span =
      static_cast<unsigned __int128>(static_cast<__int128>(high) - low) + 1;
  return static_cast<int64_t>(static_cast<__int128>(low) + static_cast<__int128>(next() % span));
}

Value defaultValue(const PropertyType &type) {
  return defaultElement(type);
}

Value generateValue(const PropertyType &type, Generator &generator) {
  Value value;
  switch (type.kind) {
  case TypeKind::Integer:
    value.number = drawNumber(type, generator);
    break;
  case TypeKind::Bool:
    value.number = static_cast<int64_t>(generator.next() % 2);
    break;
  case TypeKind::Enum:
    value.number =
        static_cast<int64_t>(generator.next() % std::max<size_t>(type.entries.size(), 1));
    break;
  case TypeKind::Struct:
    for (const auto &field : type.fields) {
      value.parts.push_back(generateValue(*field.second, generator));
    }
    break;
  case TypeKind::Vector:
  case TypeKind::Array: {
    // Empty and single-element sequences are likelier than the long ones.
    const uint64_t roll = generator.next() % 100;
    value.number = roll < 15 ? 0 : roll < 35 ? 1 : generator.between(0, type.maxLength);
    value.number = std::min<int64_t>(value.number, type.maxLength);
    for (int i = 0; i < type.maxLength; ++i) {
      value.parts.push_back(generateValue(*type.element, generator));
    }
    break;
  }
  }
  return value;
}

std::vector<Value> shrinkCandidates(const PropertyType &type, const Value &value) {
  std::vector<Value> out;
  switch (type.kind) {
  case TypeKind::Integer:
    for (const int64_t candidate : numberCandidates(type, value.number)) {
      Value next = value;
      next.number = candidate;
      out.push_back(std::move(next));
    }
    break;
  case TypeKind::Bool:
    if (value.number != 0) {
      Value next = value;
      next.number = 0;
      out.push_back(std::move(next));
    }
    break;
  case TypeKind::Enum:
    if (value.number > 0) {
      Value first = value;
      first.number = 0;
      out.push_back(std::move(first));
      if (value.number > 1) {
        Value previous = value;
        previous.number = value.number - 1;
        out.push_back(std::move(previous));
      }
    }
    break;
  case TypeKind::Struct:
    for (size_t i = 0; i < type.fields.size(); ++i) {
      for (Value &part : shrinkCandidates(*type.fields[i].second, value.parts[i])) {
        Value next = value;
        next.parts[i] = std::move(part);
        out.push_back(std::move(next));
      }
    }
    break;
  case TypeKind::Vector:
  case TypeKind::Array: {
    // Shorter first: empty, half, one less, then each single element removed, then smaller elements.
    std::vector<int64_t> lengths;
    addNumber(lengths, value.number, 0);
    addNumber(lengths, value.number, value.number / 2);
    addNumber(lengths, value.number, value.number - 1);
    for (const int64_t length : lengths) {
      if (length < 0) {
        continue;
      }
      Value next = value;
      next.number = length;
      out.push_back(std::move(next));
    }
    for (int64_t drop = 0; drop < value.number && value.number > 1; ++drop) {
      Value next = value;
      next.parts.erase(next.parts.begin() + drop);
      next.parts.push_back(defaultElement(*type.element));
      next.number = value.number - 1;
      out.push_back(std::move(next));
    }
    for (int64_t i = 0; i < value.number; ++i) {
      for (Value &part : shrinkCandidates(*type.element, value.parts[static_cast<size_t>(i)])) {
        Value next = value;
        next.parts[static_cast<size_t>(i)] = std::move(part);
        out.push_back(std::move(next));
      }
    }
    break;
  }
  }
  return out;
}

uint64_t trialSeed(uint64_t seed, const std::string &path, uint64_t trial) {
  uint64_t hash = 14695981039346656037ull ^ seed;
  for (const char ch : path) {
    hash ^= static_cast<unsigned char>(ch);
    hash *= 1099511628211ull;
  }
  hash ^= trial * 0x9E3779B97F4A7C15ull;
  Generator mixer(hash);
  return mixer.next();
}

} // namespace primec::property
