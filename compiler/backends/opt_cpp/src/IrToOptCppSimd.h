#pragma once

#include "primec/ir/IrSimd.h"
#include "primec/ir/ssa/SsaModule.h"

#include <string>
#include <vector>

namespace primec::optcpp {

inline bool isOptCppSimdType(SsaType type) {
  return type == SsaType::F32x4 || type == SsaType::I32x4 || type == SsaType::I16x8 ||
         type == SsaType::U8x16;
}

// True if any instruction or value in `module` uses SIMD types/opcodes.
bool moduleUsesSimd(const SsaModule &module);

// Returns true if no function in `module` has a SIMD entry parameter or SIMD return type.
bool validateOptCppSimdAbi(const SsaModule &module, std::string &error);

// Compact self-contained C++ runtime helpers for 128-bit SIMD, matching IrSimdSemantics.h and
// VmHeapHelpers.cpp bit-for-bit. Emitted ONLY when moduleUsesSimd(module) is true.
const char *optCppSimdRuntimePreamble();

// Emits the C++ expression (or statement, when `isEffect` is true) for a single SIMD instruction.
bool emitOptCppSimdOp(const SsaInstruction &instruction,
                      const std::vector<std::string> &args,
                      std::string &expression,
                      bool &isEffect,
                      bool &readsMemory,
                      bool &mayFault,
                      std::string &error);

} // namespace primec::optcpp
