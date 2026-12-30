#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "pipeline/IrLowererLowerStatementsCallsStage.h"
#include "structs/IrLowererCLayoutStruct.h"

#include "primec/ir/IrOperandTable.h"
#include "primec/semantics/FunctionAddressDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "primec/semantics/ShaderDefinitions.h"
#include "calls/IrLowererCallHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererLocalDebugNames.h"
#include "effects/IrLowererLowerEffects.h"
#include "pipeline/IrLowererLowerStatementsCallsStep.h"
#include "pipeline/IrLowererLowerStatementsEntryExecutionStep.h"
#include "pipeline/IrLowererLowerStatementsEntryStatementStep.h"
#include "pipeline/IrLowererLowerStatementsFunctionTableStep.h"
#include "statements/IrLowererComputeLowerContext.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"

#include <algorithm>

namespace primec::ir_lowerer {

namespace {

// One definition whose top-level statements get lowered directly into a
// target IrFunction (as opposed to being inlined at each call site). Today
// this is always exactly the program's entry definition - the loop below
// has a single iteration and is byte-identical to a direct call. This
// exists so a future pass that decides which additional definitions need a
// real, non-inlined IrFunction (TODO-4747 Phase 1) can populate more
// entries here, reusing the same already-built emitStatement/emitExpr
// closures (they capture their target state by reference, see the driver
// refactor's Step 4a inventory in docs/roadmap/todo.md) instead of restructuring
// this loop. Phase 1 will still need to solve two things this refactor
// deliberately leaves open: giving each additional body its own IrFunction
// target (currently only the entry has one, allocated further down this
// pipeline in runLowerStatementsFunctionTableStep), and rebuilding the
// count-access classifiers (isArrayCountCall/isStringCountCall/
// isVectorCapacityCall) per body, since those close over hasEntryArgs/
// entryArgsName by value at construction time, not by reference.
struct CallableBodyToLower {
  HirDefinitionPtr def = nullptr;
  bool returnsVoid = false;
  bool hasResultInfo = false;
  const ResultReturnInfo *resultInfo = nullptr;
  IrFunction *targetFunction = nullptr;
};

IrValueType irValueTypeFromValueKind(LocalInfo::ValueKind kind) {
  switch (kind) {
  case LocalInfo::ValueKind::Int32:
    return IrValueType::I32;
  case LocalInfo::ValueKind::Int64:
    return IrValueType::I64;
  case LocalInfo::ValueKind::UInt64:
    return IrValueType::U64;
  case LocalInfo::ValueKind::UInt8:
    return IrValueType::U8;
  case LocalInfo::ValueKind::Float32:
    return IrValueType::F32;
  case LocalInfo::ValueKind::Float64:
    return IrValueType::F64;
  case LocalInfo::ValueKind::Bool:
    return IrValueType::Bool;
  case LocalInfo::ValueKind::String:
  case LocalInfo::ValueKind::Unknown:
    return IrValueType::Void;
  }
  return IrValueType::Void;
}

IrValueType irValueTypeFromParameterLocal(const LocalInfo &info) {
  if (info.isFileHandle || info.isFileError || info.isResult || info.isTaskHandle ||
      info.isArgsPack || info.isSoaVector) {
    return IrValueType::I64;
  }
  switch (info.kind) {
  case LocalInfo::Kind::Pointer:
  case LocalInfo::Kind::Reference:
  case LocalInfo::Kind::Array:
  case LocalInfo::Kind::Vector:
  case LocalInfo::Kind::Buffer:
    return IrValueType::Ptr;
  case LocalInfo::Kind::Value:
    if (!info.structTypeName.empty()) {
      return IrValueType::Ptr;
    }
    return irValueTypeFromValueKind(info.valueKind);
  }
  return IrValueType::Void;
}

IrValueType irValueTypeFromLocalSlot(const LocalInfo &info) {
  if (info.isFileHandle || info.isFileError || info.isResult || info.isTaskHandle ||
      info.isArgsPack || info.isSoaVector) {
    return IrValueType::I64;
  }
  switch (info.kind) {
  case LocalInfo::Kind::Pointer:
  case LocalInfo::Kind::Reference:
    return IrValueType::Ptr;
  case LocalInfo::Kind::Array:
  case LocalInfo::Kind::Vector:
  case LocalInfo::Kind::Buffer:
    return IrValueType::Void;
  case LocalInfo::Kind::Value:
    if (!info.structTypeName.empty()) {
      if (info.cLayout != nullptr || info.usesBuiltinCollectionLayout) {
        return IrValueType::Ptr;
      }
      return IrValueType::Void;
    }
    return irValueTypeFromValueKind(info.valueKind);
  }
  return IrValueType::Void;
}

IrValueType inferReturnTypeFromInstructions(const IrFunction &function) {
  IrValueType result = IrValueType::Void;
  bool sawValue = false;
  for (const IrInstruction &instruction : function.instructions) {
    IrValueType type = IrValueType::Void;
    switch (instruction.op) {
    case IrOpcode::ReturnI32:
      type = IrValueType::I32;
      break;
    case IrOpcode::ReturnI64:
      type = IrValueType::I64;
      break;
    case IrOpcode::ReturnF32:
      type = IrValueType::F32;
      break;
    case IrOpcode::ReturnF64:
      type = IrValueType::F64;
      break;
    default:
      continue;
    }
    if (sawValue && result != type && (type == IrValueType::I32 || type == IrValueType::I64) &&
        (result == IrValueType::I32 || result == IrValueType::I64)) {
      result = IrValueType::I64;
      continue;
    }
    if (!sawValue) {
      result = type;
      sawValue = true;
    }
  }
  return result;
}

void populateLocalTypes(IrFunction &function, const LocalMap &locals) {
  size_t maxSlot = 0;
  for (const auto &[name, info] : locals) {
    (void)name;
    if (info.index >= 0) {
      maxSlot = std::max(maxSlot, static_cast<size_t>(info.index) + 1);
    }
  }
  if (maxSlot == 0) {
    function.localTypes.clear();
    return;
  }
  function.localTypes.assign(maxSlot, IrValueType::Void);
  for (const auto &[name, info] : locals) {
    (void)name;
    if (info.index < 0) {
      continue;
    }
    const IrValueType type = irValueTypeFromLocalSlot(info);
    if (type == IrValueType::Void) {
      continue;
    }
    IrValueType &slot = function.localTypes[static_cast<size_t>(info.index)];
    if (slot == IrValueType::Void) {
      slot = type;
    } else if (slot != type) {
      slot = IrValueType::I64;
    }
  }
}

void finalizeTypedFunctionMetadata(IrFunction &function,
                                   const LocalMap &locals,
                                   const std::vector<IrValueType> &parameterTypes) {
  function.parameterTypes = parameterTypes;
  if (function.parameterTypes.size() < function.parameterCount) {
    function.parameterTypes.resize(function.parameterCount, IrValueType::I64);
  }
  for (IrValueType &type : function.parameterTypes) {
    if (type == IrValueType::Void) {
      type = IrValueType::I64;
    }
  }
  function.returnType = inferReturnTypeFromInstructions(function);
  populateLocalTypes(function, locals);
  function.hasTypedSignature = true;
}

std::string
resolveShaderStructPath(const std::string &typeName,
                        const std::string &namespacePrefix,
                        const std::unordered_map<std::string, HirDefinitionPtr> &defMap) {
  if (typeName.empty()) {
    return {};
  }
  if (typeName.front() == '/') {
    return defMap.count(typeName) > 0 ? typeName : std::string{};
  }
  std::string prefix = namespacePrefix;
  while (true) {
    const std::string candidate = prefix.empty() ? ("/" + typeName) : (prefix + "/" + typeName);
    if (defMap.count(candidate) > 0) {
      return candidate;
    }
    if (prefix.empty()) {
      break;
    }
    const std::size_t slash = prefix.find_last_of('/');
    prefix = (slash == std::string::npos || slash == 0) ? std::string{} : prefix.substr(0, slash);
  }
  const std::string stdGfxCandidate = "/std/gfx/" + typeName;
  if (defMap.count(stdGfxCandidate) > 0) {
    return stdGfxCandidate;
  }
  return {};
}

uint32_t countFlatScalarStructFields(const HirDefinitionPtr defPtr) {
  if (!defPtr) {
    return 0;
  }
  uint32_t count = 0;
  for (const auto &stmt : defPtr->statements) {
    if (!stmt.isBinding) {
      continue;
    }
    bool isInstance = true;
    for (const auto &t : stmt.transforms()) {
      if (t.name == "static" || t.name == "ctor_only") {
        isInstance = false;
        break;
      }
    }
    if (isInstance) {
      ++count;
    }
  }
  return count;
}

std::string paramTypeNameOf(const HirExprView &param) {
  for (const auto &t : param.transforms()) {
    if (!t.name.empty() && t.name != "public" && t.name != "private" && t.name != "mut" &&
        t.name != "copy" && t.name != "align" && t.name != "packed") {
      return t.name;
    }
  }
  return {};
}

void populateShaderInfo(const HirDefinitionView &def,
                        const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                        IrShaderInfo &out) {
  ShaderStageKind stage = ShaderStageKind::None;
  for (const auto &t : def.transforms) {
    if (t.name == "shader" && t.arguments.size() == 1) {
      if (t.arguments.front() == "vertex") {
        stage = ShaderStageKind::Vertex;
      } else if (t.arguments.front() == "fragment") {
        stage = ShaderStageKind::Fragment;
      }
      break;
    }
  }
  if (stage == ShaderStageKind::None) {
    return;
  }
  out.stage = stage == ShaderStageKind::Vertex ? IrShaderStage::Vertex : IrShaderStage::Fragment;
  std::string retTypeName;
  for (const auto &t : def.transforms) {
    if (t.name == "return" && t.templateArgs.size() == 1) {
      retTypeName = t.templateArgs.front();
      break;
    }
  }
  const std::string retPath = resolveShaderStructPath(retTypeName, def.namespacePrefix, defMap);
  auto lookupDef = [&](const std::string &path) -> HirDefinitionPtr {
    auto it = defMap.find(path);
    return it != defMap.end() ? it->second : HirDefinitionPtr{};
  };
  if (stage == ShaderStageKind::Vertex && def.parameters.size() >= 2) {
    out.vertexStructPath = resolveShaderStructPath(
        paramTypeNameOf(HirExprView(def.parameters[0])), def.namespacePrefix, defMap);
    out.uniformStructPath = resolveShaderStructPath(
        paramTypeNameOf(HirExprView(def.parameters[1])), def.namespacePrefix, defMap);
    out.varyingStructPath = retPath;
    out.vertexBytes = countFlatScalarStructFields(lookupDef(out.vertexStructPath)) * 4u;
    out.uniformBytes = countFlatScalarStructFields(lookupDef(out.uniformStructPath)) * 4u;
    out.varyingFloats = countFlatScalarStructFields(lookupDef(out.varyingStructPath));
  } else if (stage == ShaderStageKind::Fragment && def.parameters.size() >= 2) {
    out.varyingStructPath = resolveShaderStructPath(
        paramTypeNameOf(HirExprView(def.parameters[0])), def.namespacePrefix, defMap);
    out.uniformStructPath = resolveShaderStructPath(
        paramTypeNameOf(HirExprView(def.parameters[1])), def.namespacePrefix, defMap);
    out.outputStructPath = retPath;
    out.hasTextureArg = def.parameters.size() == 3;
    out.uniformBytes = countFlatScalarStructFields(lookupDef(out.uniformStructPath)) * 4u;
    out.varyingFloats = countFlatScalarStructFields(lookupDef(out.varyingStructPath));
  }
}

} // namespace

bool runLowerStatementsCallsStage(const LowerStatementsCallsStageInput &input,
                                  std::string &errorOut) {
  if (input.program == nullptr || input.entryDef == nullptr || input.defaultEffects == nullptr ||
      input.entryDefaultEffects == nullptr || input.defMap == nullptr ||
      input.structNames == nullptr || input.onErrorByDef == nullptr ||
      input.stringTable == nullptr || input.instructionSourceRangesByFunction == nullptr ||
      input.functionSyntaxProvenanceByName == nullptr || input.currentOnError == nullptr ||
      input.currentReturnResult == nullptr || input.sawReturn == nullptr ||
      input.nextLocal == nullptr || input.onErrorTempCounter == nullptr ||
      input.entryResultInfo == nullptr || input.function == nullptr || input.locals == nullptr ||
      input.outModule == nullptr) {
    errorOut = "native backend missing statements-calls stage input";
    return false;
  }
  if (!input.inferExprKind || !input.emitExpr || !input.emitStatement || !input.allocTempLocal ||
      !input.appendInstructionSourceRange || !input.pushFileScope ||
      !input.emitCurrentFileScopeCleanup || !input.popFileScope || !input.resolveExprPath ||
      !input.resolveMethodCallDefinition || !input.resolveDefinitionCall || !input.getReturnInfo ||
      !input.emitInlineDefinitionCall || !input.isTailCallCandidate || !input.isStructDefinition ||
      !input.isArrayCountCall || !input.isStringCountCall || !input.isVectorCapacityCall ||
      !input.buildDefinitionCallContext || !input.resetDefinitionLoweringState) {
    errorOut = "native backend missing statements-calls stage dependency";
    return false;
  }

  std::unordered_map<std::string, uint32_t> outlinedDestroyIds;
  ComputeLowerContext computeCtx;
  ScopedComputeLowerContext computeScope(&computeCtx);
  std::vector<std::string> outlinedDestroyOrder;
  std::unordered_map<std::string, uint32_t> outlinedCopyIds;
  std::vector<std::string> outlinedCopyOrder;
  std::string synthesizingDestroyPath;
  std::string synthesizingCopyPath;
  OutlinedLifecycleOutliner lifecycleOutliner;
  const bool enableOutlinedLifecycle =
      input.realCallAddressAbi && !input.refuseRuntimeErrorsInCalls &&
      static_cast<bool>(input.resolveStructSlotLayout);
  if (enableOutlinedLifecycle) {
    lifecycleOutliner.tryEmitDestroyCall =
        [&](int32_t valuePtrLocal,
            const std::string &structPath,
            std::vector<IrInstruction> &instructions) -> bool {
      if (structPath == synthesizingDestroyPath) {
        return false;
      }
      auto [it, inserted] = outlinedDestroyIds.emplace(
          structPath, static_cast<uint32_t>(outlinedDestroyOrder.size()));
      if (inserted) {
        outlinedDestroyOrder.push_back(structPath);
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuePtrLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::CallVoid, (2ull << 32) | static_cast<uint64_t>(it->second));
      return true;
    };
    lifecycleOutliner.tryEmitCopyCall =
        [&](int32_t destPtrLocal,
            int32_t srcPtrLocal,
            const std::string &structPath,
            std::vector<IrInstruction> &instructions) -> bool {
      if (structPath == synthesizingCopyPath) {
        return false;
      }
      auto [it, inserted] =
          outlinedCopyIds.emplace(structPath, static_cast<uint32_t>(outlinedCopyOrder.size()));
      if (inserted) {
        outlinedCopyOrder.push_back(structPath);
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::CallVoid, (3ull << 32) | static_cast<uint64_t>(it->second));
      return true;
    };
  }
  const OutlinedLifecycleScope outlinedLifecycleScope(
      enableOutlinedLifecycle ? &lifecycleOutliner : nullptr);

  const std::vector<CallableBodyToLower> bodiesToLower = {
      {input.entryDef,
       input.returnsVoid,
       input.entryHasResultInfo,
       input.entryResultInfo,
       input.function},
  };

  for (const CallableBodyToLower &body : bodiesToLower) {
    auto emitBodyStatement = [&](const HirExprView &stmt) -> bool {
      return runLowerStatementsEntryStatementStep(
          {
              .function = body.targetFunction,
              .emitStatement =
                  [&](const HirExprView &bodyStmt) {
                    return input.emitStatement(bodyStmt, *input.locals);
                  },
              .appendInstructionSourceRange = input.appendInstructionSourceRange,
          },
          stmt,
          errorOut);
    };

    if (!runLowerStatementsEntryExecutionStep(
            {
                .entryDef = body.def,
                .returnsVoid = body.returnsVoid,
                .sawReturn = input.sawReturn,
                .onErrorByDef = input.onErrorByDef,
                .currentOnError = input.currentOnError,
                .currentReturnResult = input.currentReturnResult,
                .entryHasResultInfo = body.hasResultInfo,
                .entryResultInfo = body.resultInfo,
                .emitEntryStatement = emitBodyStatement,
                .pushFileScope = input.pushFileScope,
                .emitCurrentFileScopeCleanup = input.emitCurrentFileScopeCleanup,
                .popFileScope = input.popFileScope,
                .instructions = &body.targetFunction->instructions,
                .sharedReturnExits = input.sharedReturnExits,
            },
            errorOut)) {
      if (errorOut.empty()) {
        errorOut = "lower statements entry execution failed without diagnostic";
      }
      return false;
    }
    finalizeTypedFunctionMetadata(*body.targetFunction, *input.locals, {});
  }

  if (!runLowerStatementsFunctionTableStep(
          {
              .function = input.function,
              .outFunctions = &input.outModule->functions,
              .entryIndex = &input.outModule->entryIndex,
          },
          errorOut)) {
    if (errorOut.empty()) {
      errorOut = "lower statements function table failed without diagnostic";
    }
    return false;
  }

  // TODO-4747 Phase 1: lower the bodies of definitions statically identified
  // as safe for real (non-inlined) Call/CallVoid emission - see
  // computeRealCallEligibleDefinitionPaths. This must run after the block
  // above: `input.function` (the reused scratch IrFunction) was just moved
  // into `input.outModule->functions` by finalizeEntryFunctionTableAndLower-
  // Callables (via runLowerStatementsFunctionTableStep), leaving it safe to
  // reset and reuse here, and `input.outModule->functions.size()` now gives
  // the base index new functions get appended at.
  const bool hasRealCalls =
      input.realCallEligibleOrder != nullptr && !input.realCallEligibleOrder->empty();
  const bool hasOutlinedLifecycle =
      !outlinedDestroyOrder.empty() || !outlinedCopyOrder.empty();
  if (hasRealCalls || hasOutlinedLifecycle) {
    if (hasRealCalls && input.realCallReservationIndex == nullptr) {
      errorOut =
          "native backend missing statements-calls stage dependency: realCallReservationIndex";
      return false;
    }
    if (input.entryReturnsVoidStorage == nullptr) {
      errorOut =
          "native backend missing statements-calls stage dependency: entryReturnsVoidStorage";
      return false;
    }
    const uint64_t baseFunctionIndex = static_cast<uint64_t>(input.outModule->functions.size());

    // The return-statement lowering machinery reached via input.emitStatement
    // reads *input.entryReturnsVoidStorage by reference rather than a value
    // threaded per body (it was bound once when the entry's own closures
    // were built) - each iteration below must override it to match the body
    // actually being lowered here, and this guard restores the entry's own
    // value once every eligible body has been lowered.
    struct EntryReturnsVoidRestoreGuard {
      bool *storage;
      bool savedValue;
      ~EntryReturnsVoidRestoreGuard() {
        *storage = savedValue;
      }
    } entryReturnsVoidRestoreGuard{input.entryReturnsVoidStorage, *input.entryReturnsVoidStorage};
    if (input.realCallStructReturnStorage == nullptr) {
      errorOut =
          "native backend missing statements-calls stage dependency: realCallStructReturnStorage";
      return false;
    }
    struct StructReturnFlagResetGuard {
      int32_t *storage;
      ~StructReturnFlagResetGuard() {
        *storage = -1;
      }
    } structReturnFlagResetGuard{input.realCallStructReturnStorage};

    // A runtime error in a called function ends the program, not just the function (targets that run `Trap`).
    const RuntimeErrorsTrapScope trapScope(input.runtimeErrorsTrap);
    std::vector<IrFunction> outlinedFunctions;
    std::vector<uint64_t> outlinedDestroyOffsets;
    std::vector<uint64_t> outlinedCopyOffsets;
    size_t orderIndex = 0;
    size_t emittedDestroyCount = 0;
    size_t emittedCopyCount = 0;
    const auto eligibleCount = [&]() -> size_t {
      return input.realCallEligibleOrder != nullptr ? input.realCallEligibleOrder->size() : 0;
    };
    while (orderIndex < eligibleCount() || emittedDestroyCount < outlinedDestroyOrder.size() ||
           emittedCopyCount < outlinedCopyOrder.size()) {
      // Lowering a body can reserve further definitions (its own call sites), which append to the order: walk it by
      // index until no new reservation appears.
      for (; orderIndex < eligibleCount(); ++orderIndex) {
      const std::string path = (*input.realCallEligibleOrder)[orderIndex];
      const auto defIt = input.defMap->find(path);
      if (defIt == input.defMap->end() || defIt->second == nullptr) {
        errorOut = "internal error: missing definition for real-call target " + path;
        return false;
      }
      const HirDefinitionView &def = *defIt->second;

      ReturnInfo returnInfo;
      if (!input.getReturnInfo(path, returnInfo)) {
        errorOut = "internal error: missing return info for real-call target " + path;
        return false;
      }
      *input.entryReturnsVoidStorage = returnInfo.returnsVoid;
      *input.realCallStructReturnStorage = -1;
      // A struct or builtin vector result goes through a block of the caller, whose address is the last parameter.
      const bool returnsStruct =
          input.realCallAddressAbi && input.structNames != nullptr &&
          (!realCallStructReturnPath(def, *input.structNames, *input.defMap, true).empty() ||
           !declaredBuiltinVectorReturnElementText(def).empty() ||
           (input.realCallPackedResultSlots && input.realCallPackedResultSlots(def) > 0));

      input.resetDefinitionLoweringState();
      *input.function = IrFunction{};
      input.locals->clear();
      *input.nextLocal = 0;

      std::string helperParent;
      const bool takesThis = input.structNames != nullptr &&
                             isStructHelperDefinition(def, *input.structNames, helperParent) &&
                             !definitionHasTransform(def, "static");
      const size_t parameterCount = def.parameters.size() + (takesThis ? 1 : 0);
      input.function->name = def.fullPath;
      input.function->parameterCount = static_cast<uint32_t>(parameterCount);
      // Match lowerCallableDefinitionOrchestration's precedence
      // (IrLowererStatementCallHelpers.cpp): prefer the semantic-product's
      // transitively-computed active effects/capabilities when available -
      // resolveEffectMask(def.transforms, ...) only sees this definition's
      // own declared transforms, which can be a narrower mask than what the
      // definition's body actually does (e.g. via effects an inlined callee
      // contributes), a soundness gap for target effect-mask enforcement
      // (see IrValidation.cpp's wasm/browser allowed-mask check).
      if (const auto *callableSummary = findHirCallableSummary(def.fullPath);
          callableSummary != nullptr) {
        input.function->metadata.effectMask = 0;
        for (const auto &effect : callableSummary->activeEffects) {
          uint64_t bit = 0;
          if (!effectBitForName(effect, bit)) {
            errorOut = "unsupported effect in metadata: " + effect;
            return false;
          }
          input.function->metadata.effectMask |= bit;
        }
        input.function->metadata.capabilityMask = 0;
        for (const auto &capability : callableSummary->activeCapabilities) {
          uint64_t bit = 0;
          if (!effectBitForName(capability, bit)) {
            errorOut = "unsupported capability in metadata: " + capability;
            return false;
          }
          input.function->metadata.capabilityMask |= bit;
        }
      } else {
        if (hasHirPublishedFacts()) {
          errorOut = "missing semantic-product callable summary: " + def.fullPath;
          return false;
        }
        const auto activeEffects = resolveActiveEffects(
            def.transforms, false, *input.defaultEffects, *input.entryDefaultEffects);
        if (!resolveEffectMask(def.transforms,
                               false,
                               *input.defaultEffects,
                               *input.entryDefaultEffects,
                               input.function->metadata.effectMask,
                               errorOut)) {
          return false;
        }
        if (!resolveCapabilityMask(def.transforms,
                                   activeEffects,
                                   def.fullPath,
                                   input.function->metadata.capabilityMask,
                                   errorOut)) {
          return false;
        }
      }
      input.function->metadata.schedulingScope = IrSchedulingScope::Default;
      input.function->metadata.instrumentationFlags =
          hasTailExecutionCandidate(
              def.statements, returnInfo.returnsVoid, input.isTailCallCandidate)
              ? InstrumentationTailExecution
              : 0;

      std::vector<IrValueType> loweredParameterTypes;
      if (input.realCallAddressAbi) {
        // The parameters (and the receiver first) are bound as for a callable definition; each arrives as one slot,
        // the value the inlined call binds. A `mut` scalar or struct parameter is the address of the caller's place,
        // as in an inlined call.
        HirBuiltExpr contextCall;
        if (!input.buildDefinitionCallContext(
                def, *input.nextLocal, *input.locals, contextCall, errorOut)) {
          if (errorOut.empty()) {
            errorOut =
                "internal error: could not bind the parameters of real-call target " + def.fullPath;
          }
          return false;
        }
        std::vector<int32_t> parameterLocals;
        if (takesThis) {
          const auto thisIt = input.locals->find("this");
          if (thisIt == input.locals->end()) {
            errorOut = "internal error: real-call target has no receiver: " + def.fullPath;
            return false;
          }
          parameterLocals.push_back(thisIt->second.index);
          loweredParameterTypes.push_back(IrValueType::Ptr);
        }
        for (const HirExprView param : def.parameters) {
          const auto localIt = input.locals->find(param.name());
          if (localIt == input.locals->end()) {
            errorOut =
                "internal error: real-call target has no local for parameter: " + def.fullPath;
            return false;
          }
          LocalInfo &info = localIt->second;
          // A flat layout(c) struct arrives as the machine address of the caller's C-layout copy.
          if (isStructValueKind(info) && input.cLayoutOf) {
            if (auto layout = input.cLayoutOf(info.structTypeName)) {
              info.cLayout = std::move(layout);
            }
          }
          if (info.kind == LocalInfo::Kind::Value && info.structTypeName.empty() &&
              info.valueKind == LocalInfo::ValueKind::String) {
            // The call site passed the string's module-table index: the body reads it as a runtime string.
            info.stringSource = LocalInfo::StringSource::RuntimeIndex;
            info.stringIndex = -1;
          }
          // A `copy` or `move` scalar is the body's own slot (the call site bound a copy and passed its value), not
          // the address of a caller's place; an owned struct still arrives as the address of the call site's copy.
          const bool ownedScalar =
              info.structTypeName.empty() &&
              (parameterHasTransform(param, "copy") || parameterHasTransform(param, "move"));
          // A stdlib collection struct a task owns (`copy mut` or `move mut`) stays a value of the body: its element
          // reads and `count()` take the record the way they take any collection local.
          const bool ownedCollectionStruct =
              !info.structTypeName.empty() &&
              (parameterHasTransform(param, "copy") || parameterHasTransform(param, "move")) &&
              info.structTypeName.rfind(collection_helpers::kCanonicalCollectionsRoot, 0) == 0;
          if (info.kind == LocalInfo::Kind::Value && info.isMutable && !info.isFileHandle &&
              !ownedScalar && !ownedCollectionStruct &&
              (!info.structTypeName.empty() || (!info.isFileError && !info.isResult &&
                                                info.valueKind != LocalInfo::ValueKind::Unknown &&
                                                info.valueKind != LocalInfo::ValueKind::String))) {
            info.kind = LocalInfo::Kind::Reference;
          }
          parameterLocals.push_back(info.index);
          loweredParameterTypes.push_back(irValueTypeFromParameterLocal(info));
        }
        if (returnsStruct) {
          // The address of the caller's result block comes last; a return copies the result there.
          *input.realCallStructReturnStorage = (*input.nextLocal)++;
          parameterLocals.push_back(*input.realCallStructReturnStorage);
          loweredParameterTypes.push_back(IrValueType::Ptr);
        }
        for (size_t i = parameterLocals.size(); i-- > 0;) {
          IrLowererFunctionEmitter(input.function->instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(parameterLocals[i]));
        }
        input.function->parameterCount = static_cast<uint32_t>(parameterLocals.size());
      } else {
        // The scalar ABI: the eligibility scan already verified every parameter is a scalar - re-derive it here and
        // fail loudly on a mismatch instead of silently miscompiling.
        for (const HirExprView param : def.parameters) {
          const std::string typeName = extractParameterTypeNameStatic(param);
          if (typeName.empty() || !isSupportedScalarTypeName(typeName)) {
            errorOut = "internal error: real-call eligibility mismatch on parameter type for " +
                       def.fullPath;
            return false;
          }
        }
        if (takesThis) {
          // The implicit `this` (an address) and the parameters, bound as for a callable definition.
          HirBuiltExpr contextCall;
          if (!input.buildDefinitionCallContext(
                  def, *input.nextLocal, *input.locals, contextCall, errorOut)) {
            if (errorOut.empty()) {
              errorOut = "internal error: could not bind the parameters of real-call target " +
                         def.fullPath;
            }
            return false;
          }
        } else {
          for (const HirExprView param : def.parameters) {
            const std::string typeName = extractParameterTypeNameStatic(param);
            LocalInfo info;
            info.index = (*input.nextLocal)++;
            info.kind = LocalInfo::Kind::Value;
            info.valueKind = valueKindFromTypeName(typeName);
            input.locals->emplace(param.name(), info);
          }
        }
        // Prologue: the caller left its evaluated arguments on the shared operand stack in parameter order - a
        // scalar is one slot and the receiver is its slots. Pop them last pushed first. The receiver is rebuilt in a
        // block of this frame and `this` points at the block.
        uint32_t stackSlots = 0;
        if (takesThis) {
          const auto thisIt = input.locals->find("this");
          if (thisIt != input.locals->end() && thisIt->second.structSlotCount > 0) {
            loweredParameterTypes.insert(loweredParameterTypes.end(),
                                         static_cast<size_t>(thisIt->second.structSlotCount),
                                         IrValueType::I64);
          }
        }
        for (const HirExprView param : def.parameters) {
          const auto localIt = input.locals->find(param.name());
          if (localIt != input.locals->end()) {
            const IrValueType type = irValueTypeFromParameterLocal(localIt->second);
            loweredParameterTypes.push_back(type == IrValueType::Void ? IrValueType::I64 : type);
          }
        }
        for (size_t i = def.parameters.size(); i-- > 0;) {
          const auto localIt = input.locals->find(def.parameters[i].name());
          if (localIt == input.locals->end()) {
            errorOut =
                "internal error: real-call target has no local for parameter: " + def.fullPath;
            return false;
          }
          IrLowererFunctionEmitter(input.function->instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(localIt->second.index));
          stackSlots += 1;
        }
        if (takesThis) {
          const auto thisIt = input.locals->find("this");
          if (thisIt == input.locals->end() || thisIt->second.structSlotCount <= 0) {
            errorOut = "internal error: real-call target has no receiver layout: " + def.fullPath;
            return false;
          }
          const int32_t slotCount = thisIt->second.structSlotCount;
          const int32_t base = *input.nextLocal;
          *input.nextLocal += slotCount;
          for (int32_t slot = slotCount; slot-- > 0;) {
            IrLowererFunctionEmitter(input.function->instructions)
                .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(base + slot));
          }
          IrLowererFunctionEmitter(input.function->instructions)
              .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(base));
          IrLowererFunctionEmitter(input.function->instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(thisIt->second.index));
          stackSlots += static_cast<uint32_t>(slotCount);
        }
        input.function->parameterCount = stackSlots;
      }

      if (input.nameLocals) {
        if (takesThis) {
          if (const auto thisIt = input.locals->find("this"); thisIt != input.locals->end()) {
            recordParameterDebugSlot(*input.function, "this", nullptr, thisIt->second);
          }
        }
        for (const HirExprView param : def.parameters) {
          if (const auto localIt = input.locals->find(param.name());
              localIt != input.locals->end()) {
            recordParameterDebugSlot(
                *input.function, param.name(), HirExprPtr(param), localIt->second);
          }
        }
      }

      if (isImportedDefinition(def)) {
        // A function a library defines: the call sites pass the parameters as for any real call, and the declaration
        // has no body. The link replaces it with the library's code (primec/ir/IrLinker.h).
        IrFunction declaration;
        declaration.name = def.fullPath;
        declaration.metadata = input.function->metadata;
        declaration.parameterCount = input.function->parameterCount;
        declaration.isImport = true;
        declaration.importLibrary = importedLibraryName(def);
        declaration.parameterTypes = std::move(loweredParameterTypes);
        if (declaration.parameterTypes.size() < declaration.parameterCount) {
          declaration.parameterTypes.resize(declaration.parameterCount, IrValueType::I64);
        }
        for (IrValueType &type : declaration.parameterTypes) {
          if (type == IrValueType::Void) {
            type = IrValueType::I64;
          }
        }
        declaration.returnType = IrValueType::I64;
        declaration.hasTypedSignature = true;
        input.outModule->functions.push_back(std::move(declaration));
        continue;
      }
      if (isIndirectCallDefinition(def)) {
        // A call through an address: the call sites pass the parameters as for any real call, and the fixup below
        // turns each into CallIndirect, so the declaration only keeps the parameter count until then. Nothing calls
        // it afterwards and the unreached-function pass drops it.
        IrFunction declaration;
        declaration.name = def.fullPath;
        declaration.metadata = input.function->metadata;
        declaration.parameterCount = input.function->parameterCount;
        declaration.parameterTypes = std::move(loweredParameterTypes);
        if (declaration.parameterTypes.size() < declaration.parameterCount) {
          declaration.parameterTypes.resize(declaration.parameterCount, IrValueType::I64);
        }
        for (IrValueType &type : declaration.parameterTypes) {
          if (type == IrValueType::Void) {
            type = IrValueType::I64;
          }
        }
        declaration.returnType = IrValueType::Void;
        declaration.hasTypedSignature = true;
        input.outModule->functions.push_back(std::move(declaration));
        continue;
      }

      const auto emitContractPredicate = [&](const HirExprView &predicate) {
        return input.emitExpr(predicate, *input.locals);
      };
      // A contract function that a caller cannot inline checks its `require` at entry and its `ensure` at exit.
      // A failed contract ends the program wherever it runs, also in a library, which is lowered for a target that
      // returns a runtime error's code from the callee (a target without `Trap` keeps the callee's return).
      const bool contractsTrap = input.runtimeErrorsTrap || !input.refuseRuntimeErrorsInCalls;
      {
        const RuntimeErrorsTrapScope contractTrapScope(contractsTrap);
        if (!emitRequirementContractChecks(
                def, *input.function, emitContractPredicate, input.internString, errorOut)) {
          return false;
        }
      }
      const size_t bodyStart =
          IrLowererFunctionEmitter(input.function->instructions).currentPosition();

      auto emitBodyStatement = [&](const HirExprView &stmt) -> bool {
        return runLowerStatementsEntryStatementStep(
            {
                .function = input.function,
                .emitStatement =
                    [&](const HirExprView &bodyStmt) {
                      return input.emitStatement(bodyStmt, *input.locals);
                    },
                .appendInstructionSourceRange = input.appendInstructionSourceRange,
            },
            stmt,
            errorOut);
      };

      // The body's own scope (the first one pushed) holds the drop flags of its `copy` and `move` parameters.
      bool bodyScopePushed = false;
      std::string ownedParametersError;
      const ActionFn pushBodyScope = [&]() {
        input.pushFileScope();
        if (!bodyScopePushed && input.realCallAddressAbi && input.registerOwnedParameters &&
            !input.registerOwnedParameters(def, *input.locals, ownedParametersError) &&
            ownedParametersError.empty()) {
          ownedParametersError =
              "internal error: could not own the parameters of real-call target " + def.fullPath;
        }
        bodyScopePushed = true;
      };
      // The body of a function that returns a packed `Result` returns it as an inlined body does: a `return` packs
      // the value or the error code as the callee's result shape says.
      const ResultReturnInfo bodyResultInfo{true, returnInfo.resultHasValue};
      const bool bodyEmitted = runLowerStatementsEntryExecutionStep(
          {
              .entryDef = HirDefinitionPtr(def),
              .returnsVoid = returnInfo.returnsVoid,
              .sawReturn = input.sawReturn,
              .onErrorByDef = input.onErrorByDef,
              .currentOnError = input.currentOnError,
              .currentReturnResult = input.currentReturnResult,
              .entryHasResultInfo = returnInfo.isResult,
              .entryResultInfo = returnInfo.isResult ? &bodyResultInfo : nullptr,
              .emitEntryStatement = emitBodyStatement,
              .pushFileScope = pushBodyScope,
              .emitCurrentFileScopeCleanup = input.emitCurrentFileScopeCleanup,
              .popFileScope = input.popFileScope,
              .instructions = &input.function->instructions,
              .sharedReturnExits = input.sharedReturnExits,
          },
          errorOut);
      if (!ownedParametersError.empty()) {
        errorOut = ownedParametersError;
        return false;
      }
      if (!bodyEmitted) {
        if (errorOut.empty()) {
          errorOut =
              "lower statements entry execution failed without diagnostic for real-call target " +
              path;
        }
        return false;
      }

      {
        const RuntimeErrorsTrapScope contractTrapScope(contractsTrap);
        if (!lowerRealCallEnsureContracts(def,
                                          *input.locals,
                                          bodyStart,
                                          (*input.nextLocal)++,
                                          returnInfo.kind,
                                          *input.function,
                                          emitContractPredicate,
                                          input.internString,
                                          errorOut)) {
          return false;
        }
      }

      if (RuntimeErrorsTrapScope::takeFaultThatDoesNotEndProgram() &&
          input.refuseRuntimeErrorsInCalls) {
        errorOut = "a runtime error inside the called function " + path +
                   " cannot end the program on this target (it has no trap); keep the call inline "
                   "or use the vm, "
                   "native, C++ or wasm backend";
        return false;
      }

      finalizeTypedFunctionMetadata(*input.function, *input.locals, loweredParameterTypes);
      populateShaderInfo(def, *input.defMap, input.function->shaderInfo);
      input.outModule->functions.push_back(std::move(*input.function));
      }

      const auto findDestroyHelper = [&](const std::string &path) {
        return findStackDestroyHelper(*input.defMap, path);
      };
      const auto findCopyHelper = [&](const std::string &path) -> HirDefinitionPtr {
        auto it = input.defMap->find(path + "/Copy");
        return it != input.defMap->end() && it->second != nullptr ? it->second : HirDefinitionPtr{};
      };

      for (; emittedDestroyCount < outlinedDestroyOrder.size(); ++emittedDestroyCount) {
        const std::string structPath = outlinedDestroyOrder[emittedDestroyCount];
        *input.entryReturnsVoidStorage = true;
        *input.realCallStructReturnStorage = -1;
        input.resetDefinitionLoweringState();
        *input.function = IrFunction{};
        input.locals->clear();
        *input.nextLocal = 1;
        input.function->name = "/__ps_destroy" + structPath;
        input.function->parameterCount = 1;
        input.function->metadata.effectMask = EffectHeapAlloc;
        input.function->metadata.capabilityMask = EffectHeapAlloc;
        input.function->metadata.schedulingScope = IrSchedulingScope::Default;
        IrLowererFunctionEmitter(input.function->instructions).emit(IrOpcode::StoreLocal, 0);
        synthesizingDestroyPath = structPath;
        const bool ok = emitStructDestroyHelpersFromPtr(
            0,
            structPath,
            findDestroyHelper,
            input.resolveStructSlotLayout,
            input.allocTempLocal,
            input.function->instructions,
            LocalMap{},
            input.emitInlineDefinitionCall,
            errorOut);
        synthesizingDestroyPath.clear();
        if (!ok) {
          return false;
        }
        IrLowererFunctionEmitter(input.function->instructions).emit(IrOpcode::ReturnVoid, 0);
        finalizeTypedFunctionMetadata(
            *input.function, *input.locals, std::vector<IrValueType>{IrValueType::Ptr});
        outlinedDestroyOffsets.push_back(static_cast<uint64_t>(outlinedFunctions.size()));
        outlinedFunctions.push_back(std::move(*input.function));
      }

      for (; emittedCopyCount < outlinedCopyOrder.size(); ++emittedCopyCount) {
        const std::string structPath = outlinedCopyOrder[emittedCopyCount];
        *input.entryReturnsVoidStorage = true;
        *input.realCallStructReturnStorage = -1;
        input.resetDefinitionLoweringState();
        *input.function = IrFunction{};
        input.locals->clear();
        *input.nextLocal = 2;
        input.function->name = "/__ps_copy" + structPath;
        input.function->parameterCount = 2;
        input.function->metadata.effectMask = EffectHeapAlloc;
        input.function->metadata.capabilityMask = EffectHeapAlloc;
        input.function->metadata.schedulingScope = IrSchedulingScope::Default;
        IrLowererFunctionEmitter(input.function->instructions).emit(IrOpcode::StoreLocal, 1);
        IrLowererFunctionEmitter(input.function->instructions).emit(IrOpcode::StoreLocal, 0);
        synthesizingCopyPath = structPath;
        bool ranHelper = false;
        const bool ok = emitStructCopyHelpersFromPtrs(
            0,
            1,
            structPath,
            findCopyHelper,
            input.resolveStructSlotLayout,
            input.allocTempLocal,
            input.function->instructions,
            LocalMap{},
            input.emitInlineDefinitionCall,
            ranHelper,
            errorOut);
        synthesizingCopyPath.clear();
        if (!ok) {
          return false;
        }
        IrLowererFunctionEmitter(input.function->instructions).emit(IrOpcode::ReturnVoid, 0);
        finalizeTypedFunctionMetadata(
            *input.function,
            *input.locals,
            std::vector<IrValueType>{IrValueType::Ptr, IrValueType::Ptr});
        outlinedCopyOffsets.push_back(static_cast<uint64_t>(outlinedFunctions.size()));
        outlinedFunctions.push_back(std::move(*input.function));
      }
    }

    const uint64_t outlinedBaseIndex = static_cast<uint64_t>(input.outModule->functions.size());
    for (IrFunction &outlinedFn : outlinedFunctions) {
      input.outModule->functions.push_back(std::move(outlinedFn));
    }

    // Fixup pass: rewrite every placeholder Call/CallVoid imm
    // ((1<<32)|reservationIndex, (2<<32)|destroyId, (3<<32)|copyId)
    // to its target's final index in input.outModule->functions.
    for (IrFunction &fn : input.outModule->functions) {
      for (IrInstruction &inst : fn.instructions) {
        if (irOperandClass(inst.op) != IrOperandClass::Function) {
          continue;
        }
        const uint64_t tag = inst.imm >> 32;
        if (tag == 1ull) {
          const uint64_t reservationIndex = inst.imm & 0xFFFFFFFFull;
          inst.imm = baseFunctionIndex + reservationIndex;
          // A call of an indirect call definition is CallIndirect: the address is the first of the parameters, so
          // the callee's own are one fewer.
          if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
              input.realCallEligibleOrder != nullptr &&
              reservationIndex < input.realCallEligibleOrder->size()) {
            const auto protoIt =
                input.defMap->find((*input.realCallEligibleOrder)[reservationIndex]);
            if (protoIt != input.defMap->end() && protoIt->second != nullptr &&
                isIndirectCallDefinition(*protoIt->second)) {
              const uint32_t parameterCount = input.outModule->functions[inst.imm].parameterCount;
              inst.op =
                  inst.op == IrOpcode::Call ? IrOpcode::CallIndirect : IrOpcode::CallIndirectVoid;
              inst.imm = parameterCount > 0 ? parameterCount - 1 : 0;
            }
          }
        } else if (tag == 2ull) {
          const uint64_t destroyId = inst.imm & 0xFFFFFFFFull;
          inst.imm = outlinedBaseIndex + outlinedDestroyOffsets[destroyId];
        } else if (tag == 3ull) {
          const uint64_t copyId = inst.imm & 0xFFFFFFFFull;
          inst.imm = outlinedBaseIndex + outlinedCopyOffsets[copyId];
        }
      }
    }

    // A definition reserved up front (the scalar ABI's eligible set) whose call sites all ended up elsewhere (a
    // folded branch, a builtin path) has a body no Call reaches: drop it, keeping the order of the rest.
    std::vector<IrFunction> &functions = input.outModule->functions;
    const size_t entryIndex = static_cast<size_t>(input.outModule->entryIndex);
    std::vector<bool> reached(functions.size(), false);
    std::vector<size_t> pending = {entryIndex};
    reached[entryIndex] = true;
    if (input.libraryRoots != nullptr) {
      for (const std::string &root : *input.libraryRoots) {
        const auto reservation = input.realCallReservationIndex->find(root);
        if (reservation != input.realCallReservationIndex->end()) {
          const size_t index = static_cast<size_t>(baseFunctionIndex + reservation->second);
          if (index < reached.size() && !reached[index]) {
            reached[index] = true;
            pending.push_back(index);
          }
        }
      }
    }
    while (!pending.empty()) {
      const size_t caller = pending.back();
      pending.pop_back();
      for (const IrInstruction &inst : functions[caller].instructions) {
        if (irOperandClass(inst.op) == IrOperandClass::Function && inst.imm < functions.size() &&
            !reached[static_cast<size_t>(inst.imm)]) {
          reached[static_cast<size_t>(inst.imm)] = true;
          pending.push_back(static_cast<size_t>(inst.imm));
        }
      }
    }
    if (std::find(reached.begin(), reached.end(), false) != reached.end()) {
      std::vector<uint64_t> newIndex(functions.size(), 0);
      std::vector<IrFunction> kept;
      kept.reserve(functions.size());
      for (size_t i = 0; i < functions.size(); ++i) {
        if (reached[i]) {
          newIndex[i] = kept.size();
          kept.push_back(std::move(functions[i]));
        }
      }
      for (IrFunction &fn : kept) {
        for (IrInstruction &inst : fn.instructions) {
          if (irOperandClass(inst.op) == IrOperandClass::Function && inst.imm < newIndex.size()) {
            inst.imm = newIndex[static_cast<size_t>(inst.imm)];
          }
        }
      }
      input.outModule->entryIndex = static_cast<int32_t>(newIndex[entryIndex]);
      functions = std::move(kept);
    }
  }

  // Synthesize GPU helper stubs, standalone `[compute]` kernels, and dispatch wrappers.
  if (computeCtx.usedGpuSync || computeCtx.usedAtomicAddF32 || computeCtx.usedAtomicAddI32 ||
      !computeCtx.kernels.empty()) {
    auto emitAtomicAddStub = [&](const char *name, bool isFloat) -> uint64_t {
      IrFunction fn;
      fn.name = name;
      fn.parameterCount = 3;
      fn.hasTypedSignature = true;
      fn.returnType = IrValueType::Void;
      const IrValueType valType = isFloat ? IrValueType::F32 : IrValueType::I32;
      fn.parameterTypes = {IrValueType::Ptr, IrValueType::I32, valType};
      fn.localTypes = {
          IrValueType::Ptr, IrValueType::I32, valType, IrValueType::I32, IrValueType::Ptr};
      fn.metadata.effectMask = EffectGpuDispatch;
      fn.metadata.capabilityMask = EffectGpuDispatch;
      fn.metadata.schedulingScope = IrSchedulingScope::Default;
      IrLowererFunctionEmitter e(fn.instructions);
      e.emit(IrOpcode::StoreLocal, 2); // delta
      e.emit(IrOpcode::StoreLocal, 1); // index
      e.emit(IrOpcode::StoreLocal, 0); // buf ptr
      e.emit(IrOpcode::LoadLocal, 0);
      e.emit(IrOpcode::LoadIndirect, 0);
      e.emit(IrOpcode::StoreLocal, 3); // count
      e.emit(IrOpcode::LoadLocal, 1);
      e.emit(IrOpcode::PushI32, 0);
      e.emit(IrOpcode::CmpGeI32, 0);
      const size_t skipNeg = fn.instructions.size();
      e.emit(IrOpcode::JumpIfZero, 0);
      e.emit(IrOpcode::LoadLocal, 1);
      e.emit(IrOpcode::LoadLocal, 3);
      e.emit(IrOpcode::CmpLtI32, 0);
      const size_t skipOob = fn.instructions.size();
      e.emit(IrOpcode::JumpIfZero, 0);
      e.emit(IrOpcode::LoadLocal, 0);
      e.emit(IrOpcode::LoadLocal, 1);
      e.emit(IrOpcode::PushI32, 1);
      e.emit(IrOpcode::AddI32, 0);
      e.emit(IrOpcode::PushI32, IrSlotBytesI32);
      e.emit(IrOpcode::MulI32, 0);
      e.emit(IrOpcode::AddI64, 0);
      e.emit(IrOpcode::StoreLocal, 4); // elem addr
      e.emit(IrOpcode::LoadLocal, 4);
      e.emit(IrOpcode::LoadLocal, 4);
      e.emit(IrOpcode::LoadIndirect, 0);
      e.emit(IrOpcode::LoadLocal, 2);
      e.emit(isFloat ? IrOpcode::AddF32 : IrOpcode::AddI32, 0);
      e.emit(IrOpcode::StoreIndirect, 0);
      e.emit(IrOpcode::Pop, 0);
      const size_t endPos = fn.instructions.size();
      fn.instructions[skipNeg].imm = static_cast<uint64_t>(static_cast<int32_t>(endPos));
      fn.instructions[skipOob].imm = static_cast<uint64_t>(static_cast<int32_t>(endPos));
      e.emit(IrOpcode::ReturnVoid, 0);
      const uint64_t idx = static_cast<uint64_t>(input.outModule->functions.size());
      input.outModule->functions.push_back(std::move(fn));
      return idx;
    };

    uint64_t gpuSyncFnIdx = 0;
    if (computeCtx.usedGpuSync) {
      IrFunction fn;
      fn.name = "/__ps_gpu_sync";
      fn.parameterCount = 1;
      fn.hasTypedSignature = true;
      fn.returnType = IrValueType::Void;
      fn.parameterTypes = {IrValueType::Ptr};
      fn.localTypes = {IrValueType::Ptr};
      fn.metadata.effectMask = EffectGpuDispatch;
      fn.metadata.capabilityMask = EffectGpuDispatch;
      fn.metadata.schedulingScope = IrSchedulingScope::Default;
      IrLowererFunctionEmitter e(fn.instructions);
      e.emit(IrOpcode::StoreLocal, 0);
      e.emit(IrOpcode::ReturnVoid, 0);
      gpuSyncFnIdx = static_cast<uint64_t>(input.outModule->functions.size());
      input.outModule->functions.push_back(std::move(fn));
    }

    std::vector<uint64_t> dispatchFnIndices(computeCtx.kernels.size(), 0);
    for (size_t k = 0; k < computeCtx.kernels.size(); ++k) {
      const RegisteredComputeKernel &kernel = computeCtx.kernels[k];
      if (!kernel.def) {
        continue;
      }

      // 1) Standalone compute kernel IrFunction for MSL translation.
      {
        *input.entryReturnsVoidStorage = true;
        *input.realCallStructReturnStorage = -1;
        input.resetDefinitionLoweringState();
        *input.function = IrFunction{};
        input.locals->clear();
        const int32_t paramCount = static_cast<int32_t>(3 + kernel.params.size());
        *input.nextLocal = paramCount;
        input.function->name = kernel.kernelFunctionName;
        input.function->parameterCount = static_cast<uint32_t>(paramCount);
        input.function->metadata.effectMask = EffectGpuDispatch;
        input.function->metadata.capabilityMask = EffectGpuDispatch;
        input.function->metadata.schedulingScope = IrSchedulingScope::Default;
        input.function->computeInfo.isCompute = true;
        input.function->computeInfo.workgroupX = kernel.workgroupX;
        input.function->computeInfo.workgroupY = kernel.workgroupY;
        input.function->computeInfo.workgroupZ = kernel.workgroupZ;
        input.function->computeInfo.params = kernel.params;

        std::vector<IrValueType> loweredParamTypes;
        loweredParamTypes.reserve(static_cast<size_t>(paramCount));
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);

        IrLowererFunctionEmitter e(input.function->instructions);
        for (int32_t p = paramCount - 1; p >= 0; --p) {
          e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(p));
        }

        LocalInfo gidInfo;
        gidInfo.kind = LocalInfo::Kind::Value;
        gidInfo.valueKind = LocalInfo::ValueKind::Int32;
        gidInfo.index = 0;
        input.locals->emplace(kGpuGlobalIdXName, gidInfo);
        gidInfo.index = 1;
        input.locals->emplace(kGpuGlobalIdYName, gidInfo);
        gidInfo.index = 2;
        input.locals->emplace(kGpuGlobalIdZName, gidInfo);

        for (size_t p = 0; p < kernel.params.size(); ++p) {
          const auto &paramDef = kernel.def->parameters[p];
          const auto &pInfo = kernel.params[p];
          LocalInfo info;
          info.index = static_cast<int32_t>(3 + p);
          info.kind = pInfo.kind == IrComputeParamKind::Buffer ? LocalInfo::Kind::Buffer
                                                               : LocalInfo::Kind::Value;
          switch (pInfo.elemType) {
          case IrValueType::F32:
            info.valueKind = LocalInfo::ValueKind::Float32;
            break;
          case IrValueType::Bool:
            info.valueKind = LocalInfo::ValueKind::Bool;
            break;
          default:
            info.valueKind = LocalInfo::ValueKind::Int32;
            break;
          }
          input.locals->emplace(paramDef.name(), info);
          loweredParamTypes.push_back(pInfo.kind == IrComputeParamKind::Buffer ? IrValueType::Ptr
                                                                               : pInfo.elemType);
        }

        {
          ScopedInsideComputeKernel insideScope(true);
          *input.sawReturn = false;
          for (const HirExprView &stmt : kernel.def->statements) {
            if (!input.emitStatement(stmt, *input.locals)) {
              return false;
            }
          }
        }
        e.emit(IrOpcode::ReturnVoid, 0);
        finalizeTypedFunctionMetadata(*input.function, *input.locals, loweredParamTypes);
        input.outModule->functions.push_back(std::move(*input.function));
      }

      // 2) Dispatch wrapper IrFunction (CPU triple-loop fallback + Metal dispatch hook).
      {
        *input.entryReturnsVoidStorage = true;
        *input.realCallStructReturnStorage = -1;
        input.resetDefinitionLoweringState();
        *input.function = IrFunction{};
        input.locals->clear();
        const int32_t paramCount = static_cast<int32_t>(3 + kernel.params.size());
        *input.nextLocal = paramCount;
        input.function->name = kernel.dispatchFunctionName;
        input.function->parameterCount = static_cast<uint32_t>(paramCount);
        input.function->metadata.effectMask = EffectGpuDispatch;
        input.function->metadata.capabilityMask = EffectGpuDispatch;
        input.function->metadata.schedulingScope = IrSchedulingScope::Default;
        input.function->computeDispatchInfo.isDispatchWrapper = true;
        input.function->computeDispatchInfo.kernelFunctionName = kernel.kernelFunctionName;

        std::vector<IrValueType> loweredParamTypes;
        loweredParamTypes.reserve(static_cast<size_t>(paramCount));
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);

        IrLowererFunctionEmitter e(input.function->instructions);
        for (int32_t p = paramCount - 1; p >= 0; --p) {
          e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(p));
        }

        const int32_t gxLocal = 0;
        const int32_t gyLocal = 1;
        const int32_t gzLocal = 2;
        const int32_t xLocal = (*input.nextLocal)++;
        const int32_t yLocal = (*input.nextLocal)++;
        const int32_t zLocal = (*input.nextLocal)++;
        const int32_t gidXLocal = (*input.nextLocal)++;
        const int32_t gidYLocal = (*input.nextLocal)++;
        const int32_t gidZLocal = (*input.nextLocal)++;

        LocalMap dispatchLocals;
        LocalInfo gidInfo;
        gidInfo.kind = LocalInfo::Kind::Value;
        gidInfo.valueKind = LocalInfo::ValueKind::Int32;
        gidInfo.index = gidXLocal;
        dispatchLocals.emplace(kGpuGlobalIdXName, gidInfo);
        gidInfo.index = gidYLocal;
        dispatchLocals.emplace(kGpuGlobalIdYName, gidInfo);
        gidInfo.index = gidZLocal;
        dispatchLocals.emplace(kGpuGlobalIdZName, gidInfo);

        HirBuiltExpr kernelCall;
        kernelCall.setKind(HirExprKind::Call);
        kernelCall.setName(kernel.kernelPath);
        for (size_t p = 0; p < kernel.params.size(); ++p) {
          const auto &paramDef = kernel.def->parameters[p];
          const auto &pInfo = kernel.params[p];
          LocalInfo info;
          info.index = static_cast<int32_t>(3 + p);
          info.kind = pInfo.kind == IrComputeParamKind::Buffer ? LocalInfo::Kind::Buffer
                                                               : LocalInfo::Kind::Value;
          switch (pInfo.elemType) {
          case IrValueType::F32:
            info.valueKind = LocalInfo::ValueKind::Float32;
            break;
          case IrValueType::Bool:
            info.valueKind = LocalInfo::ValueKind::Bool;
            break;
          default:
            info.valueKind = LocalInfo::ValueKind::Int32;
            break;
          }
          dispatchLocals.emplace(paramDef.name(), info);
          loweredParamTypes.push_back(pInfo.kind == IrComputeParamKind::Buffer ? IrValueType::Ptr
                                                                               : pInfo.elemType);
          Expr argExpr;
          argExpr.setKind(Expr::Kind::Name);
          argExpr.setName(paramDef.name());
          kernelCall.mutableArgs().push_back(std::move(argExpr));
          kernelCall.mutableArgNames().push_back(std::nullopt);
        }

        e.emit(IrOpcode::PushI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(zLocal));
        const size_t zCheck = e.currentPosition();
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gzLocal));
        e.emit(IrOpcode::CmpLtI32, 0);
        const size_t zJumpEnd = e.currentPosition();
        e.emit(IrOpcode::JumpIfZero, 0);

        e.emit(IrOpcode::PushI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(yLocal));
        const size_t yCheck = e.currentPosition();
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gyLocal));
        e.emit(IrOpcode::CmpLtI32, 0);
        const size_t yJumpEnd = e.currentPosition();
        e.emit(IrOpcode::JumpIfZero, 0);

        e.emit(IrOpcode::PushI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(xLocal));
        const size_t xCheck = e.currentPosition();
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gxLocal));
        e.emit(IrOpcode::CmpLtI32, 0);
        const size_t xJumpEnd = e.currentPosition();
        e.emit(IrOpcode::JumpIfZero, 0);

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidXLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidYLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidZLocal));

        {
          ScopedInsideComputeKernel insideScope(false);
          ScopedInsideDispatchWrapper dispatchScope(true);
          if (!input.emitInlineDefinitionCall(kernelCall, *kernel.def, dispatchLocals, false)) {
            return false;
          }
        }

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::PushI32, 1);
        e.emit(IrOpcode::AddI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::Jump, static_cast<uint64_t>(xCheck));
        patchJumpTarget(input.function->instructions,
                        xJumpEnd,
                        static_cast<uint64_t>(static_cast<int32_t>(e.currentPosition())));

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::PushI32, 1);
        e.emit(IrOpcode::AddI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::Jump, static_cast<uint64_t>(yCheck));
        patchJumpTarget(input.function->instructions,
                        yJumpEnd,
                        static_cast<uint64_t>(static_cast<int32_t>(e.currentPosition())));

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::PushI32, 1);
        e.emit(IrOpcode::AddI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::Jump, static_cast<uint64_t>(zCheck));
        patchJumpTarget(input.function->instructions,
                        zJumpEnd,
                        static_cast<uint64_t>(static_cast<int32_t>(e.currentPosition())));

        e.emit(IrOpcode::ReturnVoid, 0);
        finalizeTypedFunctionMetadata(*input.function, dispatchLocals, loweredParamTypes);
        dispatchFnIndices[k] = static_cast<uint64_t>(input.outModule->functions.size());
        input.outModule->functions.push_back(std::move(*input.function));
      }
    }

    uint64_t atomicAddF32FnIdx = 0;
    if (computeCtx.usedAtomicAddF32) {
      atomicAddF32FnIdx = emitAtomicAddStub("/__ps_gpu_atomic_add_f32", true);
    }
    uint64_t atomicAddI32FnIdx = 0;
    if (computeCtx.usedAtomicAddI32) {
      atomicAddI32FnIdx = emitAtomicAddStub("/__ps_gpu_atomic_add_i32", false);
    }

    // Patch real-call reservation tags inside newly synthesized compute functions too,
    // since they were lowered after the initial real-call fixup pass.
    // (Note: save original baseFunctionIndex above and avoid double-patching!)
    if (input.realCallEligibleOrder != nullptr && !input.realCallEligibleOrder->empty() &&
        input.realCallReservationIndex != nullptr) {
      for (IrFunction &fn : input.outModule->functions) {
        if (!fn.computeInfo.isCompute && !fn.computeDispatchInfo.isDispatchWrapper) {
          continue;
        }
        for (IrInstruction &inst : fn.instructions) {
          if (irOperandClass(inst.op) != IrOperandClass::Function) {
            continue;
          }
          if ((inst.imm >> 32) == 1ull) {
            const uint64_t reservationIndex = inst.imm & 0xFFFFFFFFull;
            if (reservationIndex < input.realCallEligibleOrder->size()) {
              const std::string &targetName = (*input.realCallEligibleOrder)[reservationIndex];
              for (size_t fi = 0; fi < input.outModule->functions.size(); ++fi) {
                if (input.outModule->functions[fi].name == targetName) {
                  inst.imm = static_cast<uint64_t>(fi);
                  break;
                }
              }
            }
          }
        }
      }
    }

    // Patch all GPU placeholder CallVoid instructions.
    for (IrFunction &fn : input.outModule->functions) {
      for (IrInstruction &inst : fn.instructions) {
        if (irOperandClass(inst.op) != IrOperandClass::Function) {
          continue;
        }
        const uint64_t tag = inst.imm >> 32;
        if (tag == GpuSyncCallTag) {
          inst.imm = gpuSyncFnIdx;
        } else if (tag == GpuAtomicAddF32CallTag) {
          inst.imm = atomicAddF32FnIdx;
        } else if (tag == GpuAtomicAddI32CallTag) {
          inst.imm = atomicAddI32FnIdx;
        } else if (tag == GpuDispatchCallTag) {
          const uint64_t kernelId = inst.imm & 0xFFFFFFFFull;
          if (kernelId < dispatchFnIndices.size()) {
            inst.imm = dispatchFnIndices[static_cast<size_t>(kernelId)];
          }
        }
      }
    }
  }

  const bool sourceMapLowered = runLowerStatementsSourceMapStep(
      {
          .functionSyntaxProvenanceByName = input.functionSyntaxProvenanceByName,
          .instructionSourceRangesByFunction = input.instructionSourceRangesByFunction,
          .stringTable = input.stringTable,
          .outModule = input.outModule,
      },
      errorOut);
  if (!sourceMapLowered && errorOut.empty()) {
    errorOut = "lower statements source map failed without diagnostic";
  }
  return sourceMapLowered;
}

} // namespace primec::ir_lowerer
