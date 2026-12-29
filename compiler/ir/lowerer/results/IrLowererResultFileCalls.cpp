#include "core/IrLowererFunctionEmitter.h"
#include "results/IrLowererResultFileCalls.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <vector>

#include "calls/IrLowererCallHelpers.h"
#include "calls/IrLowererFileWriteHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

EmitInstructionFn instructionEmitter(const ResultFileCallServices &s) {
  return [&s](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(op, imm);
  };
}

ExprLocalsPredicateFn expressionEmitter(const ResultFileCallServices &s) {
  return [&s](const HirExprView &valueExpr, const LocalMap &valueLocals) {
    return s.emitExpr(valueExpr, valueLocals);
  };
}

Int32ProviderFn tempAllocator(const ResultFileCallServices &s) {
  return [&s]() { return s.allocTempLocal(); };
}

ResolveCallDefinitionFn definitionResolver(const ResultFileCallServices &s) {
  return [&s](const HirExprView &valueExpr) { return s.resolveDefinitionCall(valueExpr); };
}

std::function<bool(const std::string &, StructSlotLayoutInfo &)>
layoutResolver(const ResultFileCallServices &s) {
  return [&s](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
    return s.queries.resolveStructSlotLayout(structPath, layoutOut);
  };
}

// A rule has handled the call when it emitted it or failed; every other outcome lets the next rule look at it.
RuleResult ruleResult(bool emitted, bool failed) {
  if (emitted) {
    return true;
  }
  if (failed) {
    return false;
  }
  return std::nullopt;
}

RuleResult
tryResultOk(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto result = tryEmitResultOkCall(
      expr,
      localsIn,
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.queries.inferExprKind(valueExpr, valueLocals);
      },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.queries.inferStructExprPath(valueExpr, valueLocals);
      },
      definitionResolver(s),
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return isFileHandleExpr(valueExpr, valueLocals);
      },
      expressionEmitter(s),
      tempAllocator(s),
      layoutResolver(s),
      instructionEmitter(s),
      s.error);
  return ruleResult(result == ResultOkMethodCallEmitResult::Emitted,
                    result == ResultOkMethodCallEmitResult::Error);
}

RuleResult
tryResultError(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto result = tryEmitResultErrorCall(expr,
                                             localsIn,
                                             s.setupStage.defMap,
                                             s.resolveResultExprInfo,
                                             definitionResolver(s),
                                             expressionEmitter(s),
                                             tempAllocator(s),
                                             instructionEmitter(s),
                                             s.error);
  return ruleResult(result == ResultErrorMethodCallEmitResult::Emitted,
                    result == ResultErrorMethodCallEmitResult::Error);
}

RuleResult
tryResultWhy(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto result = tryEmitResultWhyDispatchCall(
      expr,
      localsIn,
      s.setupStage.defMap,
      s.setupStage.onErrorTempCounter,
      s.resolveResultExprInfo,
      definitionResolver(s),
      expressionEmitter(s),
      tempAllocator(s),
      instructionEmitter(s),
      [&](const std::string &value) { return s.internString(value); },
      [&](const std::string &typeName, const std::string &nsPrefix, std::string &structPathOut) {
        return s.queries.resolveStructTypeName(typeName, nsPrefix, structPathOut);
      },
      [&](const std::string &definitionPath, ReturnInfo &returnInfoOut) {
        return s.getReturnInfo && s.getReturnInfo(definitionPath, returnInfoOut);
      },
      [&](const HirExprView &bindingExpr) { return s.bindingKind(bindingExpr); },
      layoutResolver(s),
      [&](const std::string &typeName) { return s.queries.valueKindFromTypeName(typeName); },
      [&](const HirExprView &callExpr,
          const HirDefinitionView &callee,
          const LocalMap &callLocals) {
        return s.emitInlineDefinitionCall(callExpr, callee, callLocals, true);
      },
      s.emitFileErrorWhy,
      &s.setupStage.function.instructions,
      s.error);
  return ruleResult(result == ResultWhyDispatchEmitResult::Emitted,
                    result == ResultWhyDispatchEmitResult::Error);
}

RuleResult tryFileErrorWhy(const ResultFileCallServices &s,
                           const HirExprView &expr,
                           const LocalMap &localsIn) {
  std::function<void(int32_t)> emitFileErrorWhyThunk;
  if (s.emitFileErrorWhy) {
    emitFileErrorWhyThunk = [&](int32_t errorLocal) { (void)s.emitFileErrorWhy(errorLocal); };
  }
  const auto result = tryEmitFileErrorWhyCall(expr,
                                              localsIn,
                                              expressionEmitter(s),
                                              tempAllocator(s),
                                              instructionEmitter(s),
                                              emitFileErrorWhyThunk,
                                              s.error);
  return ruleResult(result == FileErrorWhyCallEmitResult::Emitted,
                    result == FileErrorWhyCallEmitResult::Error);
}

// The slots of the `data` and `fieldLength` fields of the stdlib string view a file path is opened from.
bool resolveStringViewSlots(const ResultFileCallServices &s,
                            int32_t &dataSlotOut,
                            int32_t &lengthSlotOut) {
  StructSlotLayoutInfo viewLayout;
  if (!s.queries.resolveStructSlotLayout("/std/text/view/StringView", viewLayout)) {
    return false;
  }
  for (const StructSlotFieldInfo &field : viewLayout.fields) {
    if (field.name == "data") {
      dataSlotOut = field.slotOffset;
    } else if (field.name == "fieldLength") {
      lengthSlotOut = field.slotOffset;
    }
  }
  return dataSlotOut >= 0 && lengthSlotOut >= 0;
}

// The host import that opens a file from a string view, added to the module on first use.
uint64_t openByViewHostImportIndex(const ResultFileCallServices &s) {
  auto &imports = s.setupStage.outModule->hostImports;
  for (size_t i = 0; i < imports.size(); ++i) {
    if (imports[i].name == FileOpenByViewHostName) {
      return static_cast<uint64_t>(i);
    }
  }
  IrHostImport open;
  open.name = FileOpenByViewHostName;
  open.parameters = {IrHostValueKind::U64, IrHostValueKind::U64, IrHostValueKind::I32};
  open.returnKind = IrHostValueKind::U64;
  imports.push_back(std::move(open));
  return static_cast<uint64_t>(imports.size() - 1);
}

RuleResult tryFileOpenByView(const ResultFileCallServices &s,
                             const HirExprView &expr,
                             const LocalMap &localsIn) {
  const auto result = tryEmitFileOpenByViewCall(
      expr,
      localsIn,
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.queries.inferStructExprPath(valueExpr, valueLocals);
      },
      [&](int32_t &dataSlotOut, int32_t &lengthSlotOut) {
        return resolveStringViewSlots(s, dataSlotOut, lengthSlotOut);
      },
      expressionEmitter(s),
      tempAllocator(s),
      [&]() { return openByViewHostImportIndex(s); },
      instructionEmitter(s),
      s.error);
  return ruleResult(result == FileConstructorCallEmitResult::Emitted,
                    result == FileConstructorCallEmitResult::Error);
}

RuleResult tryFileConstructor(const ResultFileCallServices &s,
                              const HirExprView &expr,
                              const LocalMap &localsIn) {
  const auto result = tryEmitFileConstructorCall(
      expr,
      localsIn,
      [&](const HirExprView &valueExpr,
          const LocalMap &localMap,
          int32_t &stringIndexOut,
          size_t &lengthOut) {
        return s.resolveStringTableTarget(valueExpr, localMap, stringIndexOut, lengthOut);
      },
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.queries.inferExprKind(valueExpr, localMap);
      },
      expressionEmitter(s),
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.isEntryArgsName(valueExpr, localMap);
      },
      instructionEmitter(s),
      s.error);
  return ruleResult(result == FileConstructorCallEmitResult::Emitted,
                    result == FileConstructorCallEmitResult::Error);
}

// Whether `callExpr` resolves to the `write`, `write_line` or `close` method of a `File` (not a call inside the
// method itself, where `self` is a local).
bool isFileHandleMethodCall(const ResultFileCallServices &s,
                            const HirExprView &callExpr,
                            const LocalMap &localMap) {
  if (!callExpr.args().empty() && callExpr.args().front().kind() == HirExprKind::Name &&
      callExpr.args().front().name() == "self" && localMap.find("self") != localMap.end()) {
    return false;
  }
  HirDefinitionPtr callee = s.resolveMethodCallDefinition(callExpr, localMap);
  if (callee == nullptr) {
    return false;
  }
  return callee->fullPath.rfind("/File/write", 0) == 0 ||
         callee->fullPath.rfind("/File/write_line", 0) == 0 ||
         callee->fullPath.rfind("/File/close", 0) == 0;
}

RuleResult tryFileHandleMethod(const ResultFileCallServices &s,
                               const HirExprView &expr,
                               const LocalMap &localsIn) {
  auto &instructions = s.setupStage.function.instructions;
  const auto result = tryEmitFileHandleMethodCall(
      expr,
      localsIn,
      [&](const HirExprView &callExpr, const LocalMap &localMap) {
        return isFileHandleMethodCall(s, callExpr, localMap);
      },
      [&](const HirExprView &valueExpr,
          const LocalMap &localMap,
          int32_t &stringIndexOut,
          size_t &lengthOut) {
        return s.resolveStringTableTarget(valueExpr, localMap, stringIndexOut, lengthOut);
      },
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.queries.inferExprKind(valueExpr, localMap);
      },
      expressionEmitter(s),
      tempAllocator(s),
      instructionEmitter(s),
      [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
      [&](size_t instructionIndex, int32_t imm) {
        patchJumpTarget(instructions, instructionIndex, static_cast<uint64_t>(imm));
      },
      s.error);
  return ruleResult(result == FileHandleMethodCallEmitResult::Emitted,
                    result == FileHandleMethodCallEmitResult::Error);
}

// A gpu builtin (`global_id` and the like) reads the local that holds its value.
RuleResult
tryGpuBuiltin(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  std::string gpuBuiltin;
  if (!getBuiltinGpuName(expr, gpuBuiltin)) {
    return std::nullopt;
  }
  return emitGpuBuiltinLoad(
      gpuBuiltin,
      [&](const char *localName) -> std::optional<int32_t> {
        auto it = localsIn.find(localName);
        if (it == localsIn.end()) {
          return std::nullopt;
        }
        return it->second.index;
      },
      instructionEmitter(s),
      s.error);
}

RuleResult tryUploadReadback(const ResultFileCallServices &s,
                             const HirExprView &expr,
                             const LocalMap &localsIn) {
  const auto result = runLowerExprEmitUploadReadbackPassthroughStep(expr,
                                                                    localsIn,
                                                                    s.emitUploadPassthroughCall,
                                                                    s.emitReadbackPassthroughCall,
                                                                    expressionEmitter(s),
                                                                    s.error);
  if (result == UnaryPassthroughCallResult::NotMatched) {
    return std::nullopt;
  }
  return result == UnaryPassthroughCallResult::Emitted;
}

RuleResult tryBufferBuiltin(const ResultFileCallServices &s,
                            const HirExprView &expr,
                            const LocalMap &localsIn) {
  const auto result = tryEmitBufferBuiltinDispatchWithLocals(
      expr,
      localsIn,
      [&](const std::string &typeName) { return s.queries.valueKindFromTypeName(typeName); },
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.queries.inferExprKind(valueExpr, localMap);
      },
      [&](int32_t localCount) {
        const int32_t baseLocal = s.setupStage.nextLocal;
        s.setupStage.nextLocal += localCount;
        return baseLocal;
      },
      tempAllocator(s),
      expressionEmitter(s),
      instructionEmitter(s),
      s.error);
  if (result == BufferBuiltinDispatchResult::NotHandled) {
    return std::nullopt;
  }
  return result == BufferBuiltinDispatchResult::Emitted;
}

using Rule = RuleResult (*)(const ResultFileCallServices &, const HirExprView &, const LocalMap &);

constexpr Rule Rules[] = {tryResultOk,
                          tryResultError,
                          tryResultWhy,
                          tryFileErrorWhy,
                          tryFileOpenByView,
                          tryFileConstructor,
                          tryFileHandleMethod,
                          tryGpuBuiltin,
                          tryUploadReadback,
                          tryBufferBuiltin};

} // namespace

std::optional<bool> tryEmitResultFileCall(const ResultFileCallServices &services,
                                          const HirExprView &expr,
                                          const LocalMap &localsIn) {
  for (const Rule rule : Rules) {
    if (const RuleResult result = rule(services, expr, localsIn); result.has_value()) {
      return result;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
