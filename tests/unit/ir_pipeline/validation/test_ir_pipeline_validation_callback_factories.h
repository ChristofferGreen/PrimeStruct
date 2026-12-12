#pragma once

// Shared callback sets for the ir_lowerer helper validation tests (TODO-5388).
// Each factory returns the "do nothing" configuration that many tests repeated
// inline; a test that needs a different callback overrides just that field.
#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

#include <algorithm>
#include <memory>

// Diagnostic-text expectation that prints the full text when it fails, so a
// mismatch shows what was reported instead of "false == true".
#define CHECK_ERROR_CONTAINS(errorText, expected) \
  do {                                            \
    const std::string &checkedErrorText = (errorText); \
    INFO("diagnostic: " << checkedErrorText);     \
    CHECK(checkedErrorText.find(expected) != std::string::npos); \
  } while (false)

namespace primec::validation_test_support {

// Call-base inference setup input whose struct-path, field-slot and
// uninitialized-storage callbacks all report "nothing found" (the storage
// callback succeeds with resolved == false).
inline primec::ir_lowerer::LowerInferenceExprKindCallBaseSetupInput defaultCallBaseSetupInput() {
  return {
      .inferStructExprPath = [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return std::string(); },
      .resolveStructFieldSlot =
          [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
      .resolveUninitializedStorage =
          [](const primec::Expr &,
             const primec::ir_lowerer::LocalMap &,
             primec::ir_lowerer::UninitializedStorageAccessInfo &,
             bool &resolved) {
            resolved = false;
            return true;
          },
  };
}

// The HIR of a hand-built `defMap`: one function per definition, its return type read from `getReturnInfo`. A lowering
// reads the return kind of a call from the HIR in scope, so a test that builds definitions by hand keeps a scope of this
// kind alive while it asks the inference. The scope is the thread's scope until the object is destroyed.
class DefMapHirScope {
public:
  DefMapHirScope(const std::unordered_map<std::string, const primec::Definition *> &defMap,
                 const primec::ir_lowerer::GetReturnInfoForPathFn &getReturnInfo) {
    std::vector<std::string> paths;
    for (const auto &entry : defMap) {
      paths.push_back(entry.first);
    }
    std::sort(paths.begin(), paths.end());
    for (const std::string &path : paths) {
      primec::ir_lowerer::ReturnInfo info;
      primec::HirFunction function;
      function.id = static_cast<primec::DefId>(module_.defTable.size() + 1);
      function.fullPathId = module_.symbols.intern(path);
      if (getReturnInfo && getReturnInfo(path, info)) {
        function.returnTypeId = module_.types.internFromText(typeText(info), module_.symbols);
      }
      module_.defTable.push_back(
          {primec::HirDefKind::Function, static_cast<uint32_t>(module_.functions.size())});
      module_.defByPath[function.fullPathId] = function.id;
      module_.functions.push_back(std::move(function));
    }
    scope_ = std::make_unique<primec::ir_lowerer::HirLoweringScope>(&module_);
  }

private:
  static std::string typeText(const primec::ir_lowerer::ReturnInfo &info) {
    using Kind = primec::ir_lowerer::LocalInfo::ValueKind;
    if (info.returnsVoid) {
      return "void";
    }
    std::string name = "i32";
    switch (info.kind) {
    case Kind::Int64:
      name = "i64";
      break;
    case Kind::UInt64:
      name = "u64";
      break;
    case Kind::UInt8:
      name = "u8";
      break;
    case Kind::Bool:
      name = "bool";
      break;
    case Kind::Float32:
      name = "f32";
      break;
    case Kind::Float64:
      name = "f64";
      break;
    case Kind::String:
      name = "string";
      break;
    default:
      break;
    }
    return info.returnsArray ? "array<" + name + ">" : name;
  }

  primec::HirModule module_;
  std::unique_ptr<primec::ir_lowerer::HirLoweringScope> scope_;
};

// Call-return setup input over `defMap`: resolves paths to the expression name
// and reports no array or string count calls.
inline primec::ir_lowerer::LowerInferenceExprKindCallReturnSetupInput defaultCallReturnSetupInput(
    const std::unordered_map<std::string, const primec::Definition *> &defMap) {
  return {
      .defMap = &defMap,
      .resolveExprPath = [](const primec::Expr &expr) { return expr.name(); },
      .isArrayCountCall = [](const primec::Expr &,
                             const primec::ir_lowerer::LocalMap &) { return false; },
      .isStringCountCall = [](const primec::Expr &,
                              const primec::ir_lowerer::LocalMap &) { return false; },
  };
}

// Return-info setup input with inert callbacks; `bindingValueKind` is the value
// kind every binding reports.
inline primec::ir_lowerer::LowerInferenceReturnInfoSetupInput defaultReturnInfoSetupInput(
    primec::ir_lowerer::LocalInfo::ValueKind bindingValueKind) {
  return {
      .resolveStructTypeName = [](const std::string &, const std::string &, std::string &) { return false; },
      .resolveStructArrayInfoFromPath =
          [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
      .isBindingMutable = [](const primec::Expr &) { return false; },
      .bindingKind = [](const primec::Expr &) { return primec::ir_lowerer::LocalInfo::Kind::Value; },
      .hasExplicitBindingTypeTransform = [](const primec::Expr &) { return true; },
      .bindingValueKind =
          [bindingValueKind](const primec::Expr &, primec::ir_lowerer::LocalInfo::Kind) { return bindingValueKind; },
      .inferExprKind =
          [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
      .isFileErrorBinding = [](const primec::Expr &) { return false; },
      .setReferenceArrayInfo = [](const primec::Expr &, primec::ir_lowerer::LocalInfo &) {},
      .applyStructArrayInfo = [](const primec::Expr &, primec::ir_lowerer::LocalInfo &) {},
      .applyStructValueInfo = [](const primec::Expr &, primec::ir_lowerer::LocalInfo &) {},
      .inferStructExprPath = [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return std::string{}; },
      .isStringBinding = [](const primec::Expr &) { return false; },
      .inferArrayElementKind =
          [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
      .lowerMatchToIf = [](const primec::Expr &, primec::Expr &, std::string &) { return true; },
  };
}

// Dispatch setup input that resolves expression paths to "/<name>" and reports
// inference errors through `error`.
inline primec::ir_lowerer::LowerInferenceExprKindDispatchSetupInput defaultDispatchSetupInput(
    const std::unordered_map<std::string, const primec::Definition *> &defMap, std::string &error) {
  return {
      .defMap = &defMap,
      .resolveExprPath = [](const primec::Expr &expr) { return "/" + expr.name(); },
      .error = &error,
  };
}

// Appends a plain void callable summary for `path` (no effects, no Result
// type). A non-empty `handlerPath` turns on the on_error fields with the given
// error type and bound argument count.
inline void addVoidCallableSummary(primec::SemanticProgram &semanticProgram,
                                   const std::string &path,
                                   uint64_t semanticNodeId,
                                   const std::string &handlerPath = "",
                                   const std::string &onErrorType = "",
                                   size_t onErrorBoundArgCount = 0) {
  semanticProgram.callableSummaries.push_back(primec::SemanticProgramCallableSummary{
      .isExecution = false,
      .returnKind = "void",
      .isCompute = false,
      .isUnsafe = false,
      .activeEffects = {},
      .activeCapabilities = {},
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .hasOnError = !handlerPath.empty(),
      .onErrorHandlerPath = handlerPath,
      .onErrorErrorType = onErrorType,
      .onErrorBoundArgCount = onErrorBoundArgCount,
      .semanticNodeId = semanticNodeId,
      .provenanceHandle = 0,
      .fullPathId = primec::semanticProgramInternCallTargetString(semanticProgram, path),
  });
}

// emitConversionsAndCallsOperatorExpr with the inert tail callbacks most cases
// share: compare-to-zero succeeds, temp locals come from `nextLocal`, the
// out-of-bounds/non-finite emitters do nothing, and every lookup (string table,
// type name, math constant, struct path/type/slot/field/copy) finds nothing.
inline bool emitConversionsOperatorExprWithInertTail(
    const primec::Expr &expr,
    const primec::ir_lowerer::LocalMap &locals,
    int32_t &nextLocal,
    const primec::ir_lowerer::ExprLocalsPredicateFn &emitExpr,
    const primec::ir_lowerer::InferConversionsAndCallsExprKindWithLocalsFn &inferExprKind,
    std::vector<primec::IrInstruction> &instructions,
    bool &handled,
    std::string &error) {
  return primec::ir_lowerer::emitConversionsAndCallsOperatorExpr(
      expr,
      locals,
      nextLocal,
      emitExpr,
      inferExprKind,
      [](primec::ir_lowerer::LocalInfo::ValueKind, bool) { return true; },
      [&]() { return nextLocal++; },
      []() {},
      []() {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &, int32_t &, size_t &) { return false; },
      [](const std::string &) { return primec::ir_lowerer::LocalInfo::ValueKind::Unknown; },
      [](const std::string &, std::string &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return std::string(); },
      [](const std::string &, const std::string &, std::string &) { return false; },
      [](const std::string &, int32_t &) { return false; },
      [](const std::string &, const std::string &, int32_t &, int32_t &, std::string &) { return false; },
      [](int32_t, int32_t, int32_t) { return false; },
      instructions,
      handled,
      error);
}

// inferCallParameterLocalInfo over an empty local map with the usual inert
// callbacks (bindings are immutable value kinds from their transforms, nothing is
// a struct or string); only `applyStructValueInfo` varies per case.
inline bool inferCallParameterLocalInfoWithStructHook(
    const primec::Expr &param,
    const std::function<void(const primec::Expr &, primec::ir_lowerer::LocalInfo &)> &applyStructValueInfo,
    primec::ir_lowerer::LocalInfo &info,
    std::string &error) {
  return primec::ir_lowerer::inferCallParameterLocalInfo(
      param,
      {},
      [](const primec::Expr &) { return false; },
      [](const primec::Expr &) { return true; },
      [](const primec::Expr &expr) { return primec::ir_lowerer::bindingKindFromTransforms(expr); },
      [](const primec::Expr &expr, primec::ir_lowerer::LocalInfo::Kind kind) {
        return primec::ir_lowerer::bindingValueKindFromTransforms(expr, kind);
      },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &) { return false; },
      [](const primec::Expr &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::Expr &, primec::ir_lowerer::LocalInfo &) {},
      applyStructValueInfo,
      [](const primec::Expr &) { return false; },
      info,
      error);
}

// emitInlineDefinitionCallParameters with the callbacks the inline-parameter cases share: nothing is a string binding, string
// values/struct layouts resolve, expressions emit successfully unless
// `emitExpr` says otherwise, temp locals are 0 and instructions are collected.
inline bool emitInlineParamsInertKind(
    primec::ir_lowerer::LocalInfo::ValueKind exprKind,
    const std::vector<primec::Expr> &callParams,
    const std::vector<const primec::Expr *> &orderedArgs,
    const std::vector<const primec::Expr *> &packedArgs,
    size_t packedParamIndex,
    const primec::ir_lowerer::LocalMap &callerLocals,
    int32_t &nextLocal,
    primec::ir_lowerer::LocalMap &calleeLocals,
    const primec::ir_lowerer::InferInlineParameterLocalInfoFn &inferCallParameterLocalInfo,
    std::vector<primec::IrInstruction> &instructions,
    std::string &error,
    const primec::ir_lowerer::ExprLocalsPredicateFn &emitExpr =
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return true; }) {
  return primec::ir_lowerer::emitInlineDefinitionCallParameters(
      primec::ir_lowerer::InlineDefinitionCallParameters{
          .callParams = callParams,
          .orderedArgs = orderedArgs,
          .packedArgs = packedArgs,
          .packedParamIndex = packedParamIndex,
          .callerLocals = callerLocals,
          .nextLocal = nextLocal,
          .calleeLocals = calleeLocals,
          .inferCallParameterLocalInfo = inferCallParameterLocalInfo,
          .isStringBinding = [](const primec::Expr &) { return false; },
          .emitStringValueForCall = [](const primec::Expr &,
                                       const primec::ir_lowerer::LocalMap &,
                                       primec::ir_lowerer::LocalInfo::StringSource &,
                                       int32_t &,
                                       bool &) { return true; },
          .inferStructExprPath = [](const primec::Expr &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string(); },
          .inferExprKind = [exprKind](const primec::Expr &,
                                      const primec::ir_lowerer::LocalMap &) { return exprKind; },
          .resolveStructSlotLayout =
              [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return true; },
          .emitExpr = emitExpr,
          .emitStructCopySlots = [](int32_t, int32_t, int32_t) { return true; },
          .allocTempLocal = []() { return 0; },
          .emitInstruction = [&](primec::IrOpcode op,
                                 uint64_t imm) { instructions.push_back({op, imm}); },
          .trackFileHandleLocal = [](int32_t) {},
          .error = error});
}

// Same, with every expression inferring to Unknown.
inline bool emitInlineParamsInert(
    const std::vector<primec::Expr> &callParams,
    const std::vector<const primec::Expr *> &orderedArgs,
    const std::vector<const primec::Expr *> &packedArgs,
    size_t packedParamIndex,
    const primec::ir_lowerer::LocalMap &callerLocals,
    int32_t &nextLocal,
    primec::ir_lowerer::LocalMap &calleeLocals,
    const primec::ir_lowerer::InferInlineParameterLocalInfoFn &inferCallParameterLocalInfo,
    std::vector<primec::IrInstruction> &instructions,
    std::string &error,
    const primec::ir_lowerer::ExprLocalsPredicateFn &emitExpr =
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return true; }) {
  return emitInlineParamsInertKind(primec::ir_lowerer::LocalInfo::ValueKind::Unknown,
                                   callParams,
                                   orderedArgs,
                                   packedArgs,
                                   packedParamIndex,
                                   callerLocals,
                                   nextLocal,
                                   calleeLocals,
                                   inferCallParameterLocalInfo,
                                   instructions,
                                   error,
                                   emitExpr);
}

// resolveMethodCallDefinitionFromExpr with no array-count, vector-capacity or
// entry-args classification, no import aliases and no struct names; the remaining
// arguments are the case's own. One wrapper per library overload, same tails.
using ReceiverKindFn = primec::ir_lowerer::ExprLocalsValueKindFn;
using ReceiverPathFn = primec::ExprStringFn;
using DefMap = std::unordered_map<std::string, const primec::Definition *>;

#define PS_NO_CLASSIFIER_ARGS                                                                              \
  [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },                       \
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },                   \
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; }, {}, {}

inline const primec::Definition *resolveMethodCallNoClassifiers(const primec::Expr &callExpr,
                                                                const primec::ir_lowerer::LocalMap &locals,
                                                                const ReceiverKindFn &inferExprKind,
                                                                const ReceiverPathFn &resolveExprPath,
                                                                const DefMap &defMap,
                                                                std::string &error) {
  return primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      callExpr, locals, PS_NO_CLASSIFIER_ARGS, inferExprKind, resolveExprPath, defMap, error);
}

inline const primec::Definition *resolveMethodCallNoClassifiers(const primec::Expr &callExpr,
                                                                const primec::ir_lowerer::LocalMap &locals,
                                                                const ReceiverKindFn &inferExprKind,
                                                                const ReceiverPathFn &resolveExprPath,
                                                                const primec::SemanticProgram *semanticProgram,
                                                                const DefMap &defMap,
                                                                std::string &error) {
  return primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      callExpr, locals, PS_NO_CLASSIFIER_ARGS, inferExprKind, resolveExprPath, semanticProgram, defMap, error);
}

inline const primec::Definition *resolveMethodCallNoClassifiers(
    const primec::Expr &callExpr,
    const primec::ir_lowerer::LocalMap &locals,
    const ReceiverKindFn &inferExprKind,
    const ReceiverPathFn &resolveExprPath,
    const primec::ir_lowerer::GetReturnInfoForPathFn &getReturnInfo,
    const DefMap &defMap,
    std::string &error) {
  return primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      callExpr, locals, PS_NO_CLASSIFIER_ARGS, inferExprKind, resolveExprPath, getReturnInfo, defMap, error);
}

inline const primec::Definition *resolveMethodCallNoClassifiers(
    const primec::Expr &callExpr,
    const primec::ir_lowerer::LocalMap &locals,
    const ReceiverKindFn &inferExprKind,
    const ReceiverPathFn &resolveExprPath,
    const primec::SemanticProgram *semanticProgram,
    const primec::ir_lowerer::GetReturnInfoForPathFn &getReturnInfo,
    const DefMap &defMap,
    std::string &error) {
  return primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(callExpr,
                                                                 locals,
                                                                 PS_NO_CLASSIFIER_ARGS,
                                                                 inferExprKind,
                                                                 resolveExprPath,
                                                                 semanticProgram,
                                                                 getReturnInfo,
                                                                 defMap,
                                                                 error);
}

#undef PS_NO_CLASSIFIER_ARGS

// Resolvers that find nothing, for result/call resolution setups that only
// exercise local and semantic-fact paths.
inline const primec::Definition *noMethodDefinition(const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
  return nullptr;
}
inline const primec::Definition *noDefinitionCall(const primec::Expr &) { return nullptr; }
inline bool noReturnInfo(const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; }

// A parameter binding named `name` (a plain Name expression flagged as a binding).
inline primec::Expr makeBindingNameExpr(const std::string &name) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Name);
  expr.isBinding = true;
  expr.setName(name);
  return expr;
}

// A spread argument `name...` (a Name expression flagged as spread).
inline primec::Expr makeSpreadNameExpr(const std::string &name) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Name);
  expr.setName(name);
  expr.isSpread = true;
  return expr;
}

} // namespace primec::validation_test_support
