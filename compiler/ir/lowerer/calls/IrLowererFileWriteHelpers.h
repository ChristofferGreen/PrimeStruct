#pragma once

#include <cstddef>
#include "core/IrLowererHirExprView.h"
#include <cstdint>
#include <functional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using ResolveStringTableTargetForWriteFn =
    std::function<bool(const HirExprView &, int32_t &, size_t &)>;
using InferExprKindForWriteFn = std::function<LocalInfo::ValueKind(const HirExprView &)>;
using PatchInstructionImmForWriteFn = std::function<void(size_t, int32_t)>;
using EmitFileWriteStepFn = std::function<bool(const HirExprView &, int32_t)>;
using ResolveStringTableTargetWithLocalsForWriteFn =
    std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>;
using InferExprKindWithLocalsForWriteFn =
    ExprLocalsValueKindFn;

enum class FileHandleMethodCallEmitResult {
  NotMatched,
  Emitted,
  Error,
};
enum class FileConstructorCallEmitResult {
  NotMatched,
  Emitted,
  Error,
};

bool resolveFileOpenModeOpcode(const std::string &mode, IrOpcode &opcodeOut);
bool resolveDynamicFileOpenModeOpcode(const std::string &mode, IrOpcode &opcodeOut);
bool emitFileOpenCall(const std::string &mode,
                      int32_t stringIndex,
                      const EmitInstructionFn &emitInstruction,
                      std::string &error);
FileConstructorCallEmitResult tryEmitFileConstructorCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ResolveStringTableTargetWithLocalsForWriteFn &resolveStringTableTarget,
    const InferExprKindWithLocalsForWriteFn &inferExprKind,
    const ExprLocalsPredicateFn &emitExpr,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const EmitInstructionFn &emitInstruction,
    std::string &error);
FileConstructorCallEmitResult tryEmitFileConstructorCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ResolveStringTableTargetWithLocalsForWriteFn &resolveStringTableTarget,
    const EmitInstructionFn &emitInstruction,
    std::string &error);
// The host function that opens a file by a byte-range path (`__pstext_file_open(path, pathCount, mode)`).
inline constexpr const char *FileOpenByViewHostName = "std/file/__pstext_file_open";
// `File<Mode>(view)` with a `StringView` path: the view's bytes and count and the mode (0 Read, 1 Write, 2 Append) go
// to the host function `fileOpenHostImport` names, which leaves the packed handle the `FileOpen*` instructions leave.
// `viewFieldSlots` gives the slots of the view's `data` and `fieldLength` fields.
FileConstructorCallEmitResult tryEmitFileOpenByViewCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    const std::function<bool(int32_t &, int32_t &)> &viewFieldSlots,
    const ExprLocalsPredicateFn &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<uint64_t()> &fileOpenHostImport,
    const EmitInstructionFn &emitInstruction,
    std::string &error);
bool resolveFileWriteValueOpcode(LocalInfo::ValueKind kind, IrOpcode &opcodeOut);
bool emitFileWriteStep(const HirExprView &arg,
                       int32_t handleIndex,
                       int32_t errorLocal,
                       const ResolveStringTableTargetForWriteFn &resolveStringTableTarget,
                       const InferExprKindForWriteFn &inferExprKind,
                       const ExprPredicateFn &emitExpr,
                       const EmitInstructionFn &emitInstruction,
                       std::string &error);
bool emitFileWriteCall(const HirExprView &expr,
                       int32_t handleIndex,
                       const EmitFileWriteStepFn &emitWriteStep,
                       const Int32ProviderFn &allocTempLocal,
                       const EmitInstructionFn &emitInstruction,
                       const SizeProviderFn &getInstructionCount,
                       const PatchInstructionImmForWriteFn &patchInstructionImm);
bool emitFileWriteByteCall(const HirExprView &expr,
                           int32_t handleIndex,
                           const ExprPredicateFn &emitExpr,
                           const EmitInstructionFn &emitInstruction,
                           std::string &error);
bool emitFileReadByteCall(const HirExprView &expr,
                          const LocalMap &localsIn,
                          int32_t handleIndex,
                          const Int32ProviderFn &allocTempLocal,
                          const EmitInstructionFn &emitInstruction,
                          const SizeProviderFn &getInstructionCount,
                          const PatchInstructionImmForWriteFn &patchInstructionImm,
                          std::string &error);
bool emitFileReadByteCall(const HirExprView &expr,
                          const LocalMap &localsIn,
                          int32_t handleIndex,
                          const EmitInstructionFn &emitInstruction,
                          std::string &error);
bool emitFileWriteBytesCall(const HirExprView &expr,
                            int32_t handleIndex,
                            const ExprPredicateFn &emitExpr,
                            const Int32ProviderFn &allocTempLocal,
                            const EmitInstructionFn &emitInstruction,
                            const SizeProviderFn &getInstructionCount,
                            const PatchInstructionImmForWriteFn &patchInstructionImm,
                            std::string &error);
bool emitFileWriteBytesLoop(const HirExprView &bytesExpr,
                            int32_t handleIndex,
                            const ExprPredicateFn &emitExpr,
                            const Int32ProviderFn &allocTempLocal,
                            const EmitInstructionFn &emitInstruction,
                            const SizeProviderFn &getInstructionCount,
                            const PatchInstructionImmForWriteFn &patchInstructionImm);
FileHandleMethodCallEmitResult tryEmitFileHandleMethodCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &shouldBypassBuiltin,
    const ResolveStringTableTargetWithLocalsForWriteFn &resolveStringTableTarget,
    const InferExprKindWithLocalsForWriteFn &inferExprKind,
    const ExprLocalsPredicateFn &emitExpr,
    const Int32ProviderFn &allocTempLocal,
    const EmitInstructionFn &emitInstruction,
    const SizeProviderFn &getInstructionCount,
    const PatchInstructionImmForWriteFn &patchInstructionImm,
    std::string &error);
void emitFileFlushCall(int32_t handleIndex, const EmitInstructionFn &emitInstruction);
void emitFileCloseCall(int32_t handleIndex,
                       const Int32ProviderFn &allocTempLocal,
                       const EmitInstructionFn &emitInstruction);

} // namespace primec::ir_lowerer
