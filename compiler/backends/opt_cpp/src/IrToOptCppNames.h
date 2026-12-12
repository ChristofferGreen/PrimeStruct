#pragma once

#include <cstdint>
#include <string>

namespace primec::optcpp {

inline std::string functionSymbol(size_t index) {
  return "ps_f" + std::to_string(index);
}

// The function a task's thread enters: it unpacks the task block's arguments into the call.
inline std::string taskEntrySymbol(size_t index) {
  return "ps_t" + std::to_string(index);
}

// The function an indirect call of `parameterCount` parameters enters: it picks the callee from the address.
inline std::string indirectCallSymbol(uint64_t parameterCount) {
  return "ps_call_indirect_" + std::to_string(parameterCount);
}

// `Rt &rt, uint64_t a0, ...` or, without types, `rt, a0, ...`.
inline std::string parameterList(uint32_t count, bool withTypes) {
  std::string out = withTypes ? "Rt &rt" : "rt";
  for (uint32_t i = 0; i < count; ++i) {
    out += withTypes ? ", uint64_t a" : ", a";
    out += std::to_string(i);
  }
  return out;
}

} // namespace primec::optcpp
