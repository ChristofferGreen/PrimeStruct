#include "core/IrLowererFunctionEmitter.h"
#include "flow/IrLowererScopeCleanup.h"

#include <string>
#include <vector>

#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

// Destroys each element of a builtin vector record (count in slot 1, data pointer in slot 3) and frees its data
// buffer.
bool emitBuiltinVectorDropEntry(const LowerSetupStageState::DropEntry &entry,
                                const ScopeCleanupServices &services) {
  std::string &error = services.error;
  IrFunction &function = services.setupStage.function;
  const auto &defMap = services.setupStage.defMap;
  const auto &resolveStructSlotLayout = services.resolveStructSlotLayout;
  const auto &allocTempLocal = services.allocTempLocal;
  const auto &emitInlineDefinitionCall = services.emitInlineDefinitionCall;
  auto &instructions = function.instructions;
  const int32_t dataLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(entry.ptrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 3 * IrSlotBytes);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dataLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI64, 0);
  const size_t skipEmptyJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  const size_t toEndJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  patchJumpToHere(instructions, skipEmptyJump);
  if (!entry.structPath.empty()) {
    const int32_t countLocal = allocTempLocal();
    const int32_t indexLocal = allocTempLocal();
    const int32_t elementPtrLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(entry.ptrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
    const size_t loopStart = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpLtI32, 0);
    const size_t loopExitJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32,
              static_cast<uint64_t>(entry.builtinVectorElementSlots * IrSlotBytesI32));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(elementPtrLocal));
    if (!ir_lowerer::emitStructDestroyHelpersFromPtr(
            elementPtrLocal,
            entry.structPath,
            [&](const std::string &path) {
              return ir_lowerer::findStackDestroyHelper(defMap, path);
            },
            [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
              return resolveStructSlotLayout(path, layoutOut);
            },
            [&]() { return allocTempLocal(); },
            function.instructions,
            LocalMap{},
            emitInlineDefinitionCall,
            error)) {
      return false;
    }
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1);
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI32, 0);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::Jump, static_cast<uint64_t>(loopStart));
    patchJumpToHere(function, loopExitJump);
  }
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal));
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::HeapFree, 0);
  patchJumpToHere(function, toEndJump);
  return true;
}

// Destroys an owning struct local whose drop flag is still set, then clears the flag, so a cleanup that runs again
// on another exit path is a no-op.
bool emitDropEntryCleanup(const LowerSetupStageState::DropEntry &entry,
                          const ScopeCleanupServices &services) {
  std::string &error = services.error;
  IrFunction &function = services.setupStage.function;
  LowerSetupStageState &setupStage = services.setupStage;
  const auto &defMap = services.setupStage.defMap;
  SumHelpersContext &sumHelpers = services.sumHelpers;
  const auto &resolveStructSlotLayout = services.resolveStructSlotLayout;
  const auto &allocTempLocal = services.allocTempLocal;
  const auto &emitInlineDefinitionCall = services.emitInlineDefinitionCall;
  if (entry.ownedArrayBuffer && !entry.ownedArrayElementPath.empty()) {
    // An array local whose elements need destroy code: the flag says whether it owns them and its buffer.
    StructSlotLayoutInfo elementLayout;
    if (!resolveStructSlotLayout(entry.ownedArrayElementPath, elementLayout)) {
      return false;
    }
    const LocalMap noLocals;
    const ir_lowerer::OwnedArrayElementHelpers helpers =
        setupStage.ownedArrayElementHelpers(entry.ownedArrayElementPath, noLocals);
    const bool emitted = ir_lowerer::emitOwnedArrayLocalRelease(
        function.instructions,
        [&]() { return allocTempLocal(); },
        entry.ptrLocal,
        entry.flagLocal,
        elementLayout.totalSlots,
        &helpers);
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(entry.flagLocal));
    return emitted;
  }
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(entry.flagLocal));
  const size_t skipJump = IrLowererFunctionEmitter(function.instructions).currentPosition();
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(entry.flagLocal));
  if (entry.sumDef != nullptr) {
    const bool emitted =
        sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(*entry.sumDef, entry.ptrLocal, LocalMap{});
    patchJumpToHere(function, skipJump);
    return emitted;
  }
  if (entry.ownedArrayBuffer) {
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(entry.ptrLocal));
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::HeapFree, 0);
    patchJumpToHere(function, skipJump);
    return true;
  }
  if (entry.builtinVectorElementSlots > 0) {
    const bool emitted = emitBuiltinVectorDropEntry(entry, services);
    patchJumpToHere(function, skipJump);
    return emitted;
  }
  const bool emitted = ir_lowerer::emitStructDestroyHelpersFromPtr(
      entry.ptrLocal,
      entry.structPath,
      [&](const std::string &path) { return ir_lowerer::findStackDestroyHelper(defMap, path); },
      [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
        return resolveStructSlotLayout(path, layoutOut);
      },
      [&]() { return allocTempLocal(); },
      function.instructions,
      LocalMap{},
      emitInlineDefinitionCall,
      error);
  patchJumpToHere(function, skipJump);
  return emitted;
}

// Runs the cleanup of one scope, last declaration first: a plain entry is a local to release, a negative entry
// names a drop entry.
void emitScopeCleanup(const std::vector<int32_t> &scopeRef, const ScopeCleanupServices &services) {
  IrFunction &function = services.setupStage.function;
  LowerSetupStageState &setupStage = services.setupStage;
  // A copy: a destroy helper's inline call pushes scopes of its own, which can reallocate the
  // stack `scopeRef` lives in.
  const std::vector<int32_t> scope = scopeRef;
  for (auto it = scope.rbegin(); it != scope.rend(); ++it) {
    if (*it >= 0) {
      ir_lowerer::emitFileScopeCleanup(function.instructions, std::vector<int32_t>{*it});
    } else {
      const LowerSetupStageState::DropEntry entry =
          setupStage.dropEntries[static_cast<size_t>(-*it - 1)];
      (void)emitDropEntryCleanup(entry, services);
    }
  }
}

// Runs the cleanup of every open scope, innermost first.
void emitAllScopesCleanup(const ScopeCleanupServices &services) {
  const auto &fileScopeStack = services.setupStage.fileScopeStack;
  for (size_t depth = fileScopeStack.size(); depth > 0; --depth) {
    const std::vector<int32_t> scope = fileScopeStack[depth - 1];
    emitScopeCleanup(scope, services);
  }
}

} // namespace primec::ir_lowerer
