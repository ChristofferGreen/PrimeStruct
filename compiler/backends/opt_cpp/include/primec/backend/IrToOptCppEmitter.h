#pragma once

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

#include <string>
#include <string_view>

namespace primec {

// Emits structured C++ for an IR module, used by the `cpp`, `exe`, `optcpp`, and
// `optexe` emit kinds (and their `-ir` aliases; docs/architecture/OptimizingBackendsPlan.md,
// section 9). The module is converted to typed SSA (ssa/SsaModule.h) and every SSA function becomes
// ordinary C++:
//   * each SSA value is a C++ expression that is inlined into its single use, or a
//     variable (v0, v1, ...) when it is used more than once or across blocks;
//   * each block parameter is a variable assigned on the edges that reach the block;
//   * each local is a variable (l0, l1, ...) or a slot of the frame;
//   * each basic block is a label and jumps are `goto`;
//   * calls are C++ calls over the callee's parameters.
// The host C++ compiler performs register allocation and instruction selection. Arithmetic follows the
// shared pure-opcode semantics (IrPureSemantics.h), so results match the VM bit for bit.
//
// Opcodes this emitter does not support yet fail with a diagnostic naming the
// opcode and function; there is no per-function fallback to another emitter.
class IrToOptCppEmitter {
public:
  bool emitSource(const IrModule &module, std::string &out, std::string &error) const;
  bool emitSsaSource(const SsaModule &module, std::string &out, std::string &error) const;
};

// The header includes (`#include <cstddef>` and one `#include "header"` per distinct header) and the `static_assert`s
// that check the C layout of the module's `layout(c)` structs (IrModule::foreignStructChecks) against those headers.
// Both are empty without checks. The includes go before the generated program, the asserts after it.
std::string optCppForeignStructHeaders(const IrModule &module);
std::string optCppForeignStructAsserts(const IrModule &module);

// The `#include` lines every generated program starts with; the precompiled header of the host compile
// (primec/backend/CppPrecompiledHeader.h) is built from exactly this text.
std::string_view optCppRuntimeHeaders();

} // namespace primec
