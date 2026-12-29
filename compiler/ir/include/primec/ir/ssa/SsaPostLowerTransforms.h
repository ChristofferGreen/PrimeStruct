#pragma once

#include <cstdint>
#include <string>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// How the entry function's return value carries its `Result`.
enum class SsaEntryResultForm : uint8_t {
  // A stdlib sum: the value is the address of tag and payload slots.
  StdlibSum,
  // The builtin value-carrying `Result<T, E>`: the error code in the high 32 bits, zero for ok.
  PackedValue,
  // The builtin status-only `Result<E>`: the error code itself, zero for ok.
  PackedStatus,
};

struct SsaEntryResultShape {
  SsaEntryResultForm form = SsaEntryResultForm::PackedStatus;
  // For a stdlib sum: the variant index of `error` and whether its payload is an integer type.
  uint64_t errorVariantIndex = 0;
  bool errorPayloadIsInteger = false;
  // True when the `ok` payload is an integer type, so `ok` can exit with it.
  bool okPayloadIsInteger = false;
};

// `--emit=lib` lowers a stub entry together with the public functions of the library. Removes the
// entry function from `module`, renumbers the function operands of the rest and sets `entryIndex`
// to -1. Fails when any function still references the entry.
bool removeLibraryEntryStubSsa(SsaModule &module, std::string &error);

// True when any function of `module` has a `FunctionAddress`, `CallIndirect` or
// `CallIndirectVoid` instruction.
bool ssaModuleHasIndirectCalls(const SsaModule &module);

// Rewrites the function address opcodes for a target that does not run them (matching
// `expandIndirectCalls` on PSIR):
//   - `FunctionAddress f` becomes `PushI64 (f + 1)` followed by `Cast -> ptr`.
//   - `CallIndirect p` / `CallIndirectVoid p` becomes an if/else dispatch chain over the functions
//     whose address the module takes and that match the parameter count (and, for `CallIndirect`,
//     return a value). An address that matches none traps with exit code 3.
bool expandIndirectCallsSsa(SsaModule &module, std::string &error);

// An entry that returns a `Result` ends the process with an exit code rather than the value's
// address or packed bits. Rewrites every `i32`/`i64` `Ret` terminator in `entryFunction` into a
// decode CFG that returns `i32`, and updates `entryFunction.returnType` to `SsaType::I32`.
// Does nothing when `entryFunction` has no `i32`/`i64` `Ret` terminators.
void applyEntryResultExitCodeSsa(SsaFunction &entryFunction, const SsaEntryResultShape &shape);

// Same exit-code lowering for targets that accept structured control flow only (Wasm).
// Handles `PackedStatus` and `PackedValue`; leaves `StdlibSum` unchanged.
void applyEntryResultExitCodeStructuredSsa(SsaFunction &entryFunction,
                                           const SsaEntryResultShape &shape);

} // namespace primec
