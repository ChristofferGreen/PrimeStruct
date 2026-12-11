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
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(entry.ptrLocal)});
  instructions.push_back({IrOpcode::PushI64, 3 * IrSlotBytes});
  instructions.push_back({IrOpcode::AddI64, 0});
  instructions.push_back({IrOpcode::LoadIndirect, 0});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(dataLocal)});
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal)});
  instructions.push_back({IrOpcode::PushI64, 0});
  instructions.push_back({IrOpcode::CmpEqI64, 0});
  const size_t skipEmptyJump = instructions.size();
  instructions.push_back({IrOpcode::JumpIfZero, 0});
  const size_t toEndJump = instructions.size();
  instructions.push_back({IrOpcode::Jump, 0});
  instructions[skipEmptyJump].imm = static_cast<uint64_t>(instructions.size());
  if (!entry.structPath.empty()) {
    const int32_t countLocal = allocTempLocal();
    const int32_t indexLocal = allocTempLocal();
    const int32_t elementPtrLocal = allocTempLocal();
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(entry.ptrLocal)});
    instructions.push_back({IrOpcode::PushI64, IrSlotBytes});
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::LoadIndirect, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back({IrOpcode::PushI32, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal)});
    const size_t loopStart = instructions.size();
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal)});
    instructions.push_back({IrOpcode::CmpLtI32, 0});
    const size_t loopExitJump = instructions.size();
    instructions.push_back({IrOpcode::JumpIfZero, 0});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal)});
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal)});
    instructions.push_back(
        {IrOpcode::PushI32,
         static_cast<uint64_t>(entry.builtinVectorElementSlots * IrSlotBytesI32)});
    instructions.push_back({IrOpcode::MulI32, 0});
    instructions.push_back({IrOpcode::AddI64, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(elementPtrLocal)});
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
    function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal)});
    function.instructions.push_back({IrOpcode::PushI32, 1});
    function.instructions.push_back({IrOpcode::AddI32, 0});
    function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal)});
    function.instructions.push_back({IrOpcode::Jump, static_cast<uint64_t>(loopStart)});
    function.instructions[loopExitJump].imm = static_cast<uint64_t>(function.instructions.size());
  }
  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal)});
  function.instructions.push_back({IrOpcode::HeapFree, 0});
  function.instructions[toEndJump].imm = static_cast<uint64_t>(function.instructions.size());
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
    function.instructions.push_back({IrOpcode::PushI32, 0});
    function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(entry.flagLocal)});
    return emitted;
  }
  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(entry.flagLocal)});
  const size_t skipJump = function.instructions.size();
  function.instructions.push_back({IrOpcode::JumpIfZero, 0});
  function.instructions.push_back({IrOpcode::PushI32, 0});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(entry.flagLocal)});
  if (entry.sumDef != nullptr) {
    const bool emitted =
        sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(*entry.sumDef, entry.ptrLocal, LocalMap{});
    function.instructions[skipJump].imm = static_cast<uint64_t>(function.instructions.size());
    return emitted;
  }
  if (entry.ownedArrayBuffer) {
    function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(entry.ptrLocal)});
    function.instructions.push_back({IrOpcode::HeapFree, 0});
    function.instructions[skipJump].imm = static_cast<uint64_t>(function.instructions.size());
    return true;
  }
  if (entry.builtinVectorElementSlots > 0) {
    const bool emitted = emitBuiltinVectorDropEntry(entry, services);
    function.instructions[skipJump].imm = static_cast<uint64_t>(function.instructions.size());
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
  function.instructions[skipJump].imm = static_cast<uint64_t>(function.instructions.size());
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
