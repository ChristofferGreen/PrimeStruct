#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "results/IrLowererResultInternal.h"

#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererHirReturnFacts.h"
#include "inference/IrLowererLowerInferenceBaseKindHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "results/IrLowererResultFileLocal.h"

namespace primec::ir_lowerer {
using namespace result_helpers_file_local;

bool resolveResultExprInfo(const HirExprView &expr,
                           const LookupLocalResultInfoFn &lookupLocal,
                           const ResolveCallDefinitionFn &resolveMethodCall,
                           const ResolveCallDefinitionFn &resolveDefinitionCall,
                           const LookupDefinitionResultInfoFn &lookupDefinitionResult,
                           ResultExprInfo &out) {
  out = ResultExprInfo{};
  const LookupLocalResultInfoFn noopLookupLocal =
      [](const std::string &) { return LocalResultInfo{}; };
  const ResolveCallDefinitionFn noopResolveCall = [](const HirExprView &) -> HirDefinitionPtr {
    return nullptr;
  };
  const LookupDefinitionResultInfoFn noopLookupDefinitionResult =
      [](const std::string &, ResultExprInfo &) { return false; };
  const LookupLocalResultInfoFn &lookupLocalFn =
      lookupLocal ? lookupLocal : noopLookupLocal;
  const ResolveCallDefinitionFn &resolveMethodCallFn =
      resolveMethodCall ? resolveMethodCall : noopResolveCall;
  const ResolveCallDefinitionFn &resolveDefinitionCallFn =
      resolveDefinitionCall ? resolveDefinitionCall : noopResolveCall;
  const LookupDefinitionResultInfoFn &lookupDefinitionResultFn =
      lookupDefinitionResult ? lookupDefinitionResult : noopLookupDefinitionResult;
  auto applyDeclaredResultFromDefinition = [&](const HirDefinitionView &definition) {
    for (const auto &transform : definition.transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      const std::string declaredType = trimTemplateTypeText(transform.templateArgs.front());
      bool hasValue = false;
      LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
      std::string errorType;
      if (!parseResultTypeName(declaredType, hasValue, valueKind, errorType)) {
        continue;
      }
      out.isResult = true;
      out.hasValue = hasValue;
      out.valueKind = valueKind;
      out.errorType = errorType;
      if (!hasValue || valueKind != LocalInfo::ValueKind::Unknown) {
        return true;
      }

      std::string base;
      std::string argText;
      std::vector<std::string> resultArgs;
      if (!splitTemplateTypeName(declaredType, base, argText) ||
          !splitTemplateArgs(argText, resultArgs) || resultArgs.size() != 2) {
        return true;
      }

      out.valueCollectionKind = LocalInfo::Kind::Value;
      out.valueMapKeyKind = LocalInfo::ValueKind::Unknown;
      const std::string valueTypeText = trimTemplateTypeText(resultArgs.front());
      if (!resolveSupportedResultCollectionType(
              valueTypeText, out.valueCollectionKind, out.valueKind, &out.valueMapKeyKind)) {
        out.valueStructType = valueTypeText;
      }
      return true;
    }
    return false;
  };
  if (expr.kind() == HirExprKind::Name) {
    const LocalResultInfo local = lookupLocalFn(expr.name());
    if (local.found && local.isResult) {
      out.isResult = true;
      out.hasValue = local.resultHasValue;
      out.valueKind = local.resultValueKind;
      out.valueCollectionKind = local.resultValueCollectionKind;
      out.valueMapKeyKind = local.resultValueMapKeyKind;
      out.valueIsFileHandle = local.resultValueIsFileHandle;
      out.valueStructType = local.resultValueStructType;
      out.errorType = local.resultErrorType;
      return true;
    }
    return false;
  }

  if (expr.kind() != HirExprKind::Call) {
    return false;
  }

  if (!expr.isMethodCall) {
    const std::string directPath = resolveScopedExprPath(expr);
    if (directPath == "File" || directPath == "/std/file/File") {
      out.isResult = true;
      out.hasValue = true;
      out.valueKind = LocalInfo::ValueKind::Int64;
      out.valueIsFileHandle = true;
      out.errorType = "FileError";
      return true;
    }
  }

  if (!expr.args().empty()) {
    if (expr.args().front().kind() == HirExprKind::Name) {
      if (expr.args().front().name() == "Result" && expr.name() == "ok") {
        out.isResult = true;
        out.hasValue = (expr.args().size() > 1);
        if (out.hasValue && expr.args().size() == 2) {
          HirDefinitionPtr valueDef =
              resolveDefinitionCall ? resolveDefinitionCall(expr.args()[1]) : nullptr;
          if (valueDef != nullptr && isStructDefinition(*valueDef)) {
            out.valueStructType = valueDef->fullPath;
          }
        }
        return true;
      }
    }
  }

  if (expr.isMethodCall && !expr.args().empty()) {
    if (expr.args().front().kind() == HirExprKind::Name) {
      const LocalResultInfo local = lookupLocalFn(expr.args().front().name());
      if (local.found && local.isFileHandle) {
        if (expr.name() == "write" || expr.name() == "write_line" || expr.name() == "write_byte" ||
            expr.name() == "read_byte" || expr.name() == "write_bytes" || expr.name() == "flush" ||
            expr.name() == "close") {
          out.isResult = true;
          out.hasValue = false;
          out.errorType = "FileError";
          return true;
        }
      }
    }
    HirDefinitionPtr callee = resolveMethodCallFn(expr);
    if (callee) {
      ResultExprInfo calleeInfo;
      if (lookupDefinitionResultFn(callee->fullPath, calleeInfo) && calleeInfo.isResult) {
        out = std::move(calleeInfo);
        return true;
      }
      if (applyDeclaredResultFromDefinition(*callee)) {
        return true;
      }
    }
    return false;
  }

  HirDefinitionPtr callee = resolveDefinitionCallFn(expr);
  if (!callee) {
    return false;
  }

  ResultExprInfo calleeInfo;
  if (lookupDefinitionResultFn(callee->fullPath, calleeInfo) && calleeInfo.isResult) {
    out = std::move(calleeInfo);
    return true;
  }
  return applyDeclaredResultFromDefinition(*callee);
}

bool resolveResultExprInfoFromLocals(const HirExprView &expr,
                                     const LocalMap &localsIn,
                                     const ResolveMethodCallWithLocalsFn &resolveMethodCall,
                                     const ResolveCallDefinitionFn &resolveDefinitionCall,
                                     const LookupReturnInfoFn &lookupReturnInfo,
                                     const ExprLocalsValueKindFn &inferExprKind,
                                     ResultExprInfo &out,
                                     std::string *errorOut) {
  out = ResultExprInfo{};
  const ResolveMethodCallWithLocalsFn noopResolveMethodCall =
      [](const HirExprView &, const LocalMap &) -> HirDefinitionPtr { return nullptr; };
  const ResolveCallDefinitionFn noopResolveDefinitionCall =
      [](const HirExprView &) -> HirDefinitionPtr { return nullptr; };
  const LookupReturnInfoFn noopLookupReturnInfo =
      [](const std::string &, ReturnInfo &) { return false; };
  const ExprLocalsValueKindFn noopInferExprKind = [](const HirExprView &, const LocalMap &) {
    return LocalInfo::ValueKind::Unknown;
  };
  const ResolveMethodCallWithLocalsFn &resolveMethodCallFn =
      resolveMethodCall ? resolveMethodCall : noopResolveMethodCall;
  const ResolveCallDefinitionFn &resolveDefinitionCallFn =
      resolveDefinitionCall ? resolveDefinitionCall : noopResolveDefinitionCall;
  const LookupReturnInfoFn &lookupReturnInfoFn =
      lookupReturnInfo ? lookupReturnInfo : noopLookupReturnInfo;
  const ExprLocalsValueKindFn &inferExprKindFn =
      inferExprKind ? inferExprKind : noopInferExprKind;
  // Note: this function previously special-cased a method call (write,
  // write_line, write_byte, read_byte, write_bytes, flush, close) whose
  // receiver was an indexed args-pack file-handle access (`at(values,
  // index)`, or `dereference(at(values, index))` for a borrowed/pointer
  // element), unconditionally reporting Result<Void, FileError> for it -
  // regardless of what resolveMethodCall/resolveDefinitionCall/
  // lookupReturnInfo actually say about that call. That let an
  // unresolvable receiver/method combination (the exact ones this file's
  // "resolve indexed [borrowed] args-pack file handle method results"
  // tests exercise) silently report a Result answer instead of deferring
  // (false) to the caller. Removed; this shape now falls through to the
  // rest of the resolution below like any other call.

  auto lookupLocal = [&](const std::string &name) -> LocalResultInfo {
    LocalResultInfo local;
    auto it = localsIn.find(name);
    if (it == localsIn.end()) {
      return local;
    }
    local.found = true;
    local.isResult = it->second.isResult;
    local.resultHasValue = it->second.resultHasValue;
    local.resultValueKind = it->second.resultValueKind;
    local.resultValueCollectionKind = it->second.resultValueCollectionKind;
    local.resultValueMapKeyKind = it->second.resultValueMapKeyKind;
    local.resultValueIsFileHandle = it->second.resultValueIsFileHandle;
    local.resultValueStructType = it->second.resultValueStructType;
    local.resultErrorType = it->second.resultErrorType;
    local.isFileHandle = it->second.isFileHandle;
    return local;
  };
  auto resolveMethod = [&](const HirExprView &callExpr) -> HirDefinitionPtr {
    return resolveMethodCallFn(callExpr, localsIn);
  };
  auto lookupDefinitionResult = [&](const std::string &path, ResultExprInfo &resultOut) -> bool {
    ReturnInfo info;
    if (!lookupReturnInfoFn(path, info) || !info.isResult) {
      return false;
    }
    resultOut.isResult = true;
    resultOut.hasValue = info.resultHasValue;
    resultOut.valueKind = info.resultValueKind;
    resultOut.valueCollectionKind = info.resultValueCollectionKind;
    resultOut.valueMapKeyKind = info.resultValueMapKeyKind;
    resultOut.valueIsFileHandle = info.resultValueIsFileHandle;
    resultOut.valueStructType = info.resultValueStructType;
    resultOut.errorType = info.resultErrorType;
    return true;
  };
  auto applyLocalResultInfo = [&](const LocalResultInfo &local) {
    if (!local.found || !local.isResult) {
      return false;
    }
    out.isResult = true;
    out.hasValue = local.resultHasValue;
    out.valueKind = local.resultValueKind;
    out.valueCollectionKind = local.resultValueCollectionKind;
    out.valueMapKeyKind = local.resultValueMapKeyKind;
    out.valueIsFileHandle = local.resultValueIsFileHandle;
    out.valueStructType = local.resultValueStructType;
    out.errorType = local.resultErrorType;
    return true;
  };
  auto inferCallKeyValueTargetInfo = [&](const HirExprView &targetExpr,
                                         CollectionPairTypeInfo &targetInfoOut) {
    targetInfoOut = {};
    HirDefinitionPtr callee = resolveDefinitionCallFn(targetExpr);
    if (callee == nullptr) {
      return false;
    }
    std::string collectionName;
    std::vector<std::string> collectionArgs;
    if (!inferDeclaredReturnCollection(*callee, collectionName, collectionArgs) ||
        collectionName != "map" || collectionArgs.size() != 2) {
      return inferForwardedCollectionPairTypeInfo(
          targetExpr, *callee, localsIn, {}, targetInfoOut);
    }
    targetInfoOut.isKeyValueTarget = true;
    targetInfoOut.keyValueKeyKind = valueKindFromTypeName(collectionArgs[0]);
    targetInfoOut.keyValueValueKind = valueKindFromTypeName(collectionArgs[1]);
    return true;
  };
  auto getResultArgsPackAccessName = [&](const HirExprView &candidate, std::string &accessNameOut) {
    if (getBuiltinArrayAccessName(candidate, accessNameOut)) {
      return true;
    }
    if (candidate.kind() != HirExprKind::Call || candidate.args().size() != 2 ||
        candidate.args().front().kind() != HirExprKind::Name ||
        !candidate.namespacePrefix().empty()) {
      return false;
    }
    auto localIt = localsIn.find(candidate.args().front().name());
    if (localIt == localsIn.end() || !localIt->second.isArgsPack || !localIt->second.isResult) {
      return false;
    }
    std::string rawName = candidate.name();
    if (!rawName.empty() && rawName.front() == '/') {
      rawName.erase(rawName.begin());
    }
    if (rawName.find('/') != std::string::npos) {
      return false;
    }
    if (rawName == "at" || rawName == "at_unsafe") {
      accessNameOut = rawName;
      return true;
    }
    return false;
  };
  std::string accessName;
  if (getResultArgsPackAccessName(expr, accessName) && expr.args().size() == 2 &&
      expr.args().front().kind() == HirExprKind::Name) {
    bool hasSemanticQuery = false;
    if (resolveSemanticQueryResultInfoWithPresence(expr, errorOut, out, hasSemanticQuery)) {
      return true;
    }
    if (hasSemanticQuery) {
      return false;
    }
    const LocalResultInfo local = lookupLocal(expr.args().front().name());
    auto localIt = localsIn.find(expr.args().front().name());
    if (local.found && local.isResult && localIt != localsIn.end() && localIt->second.isArgsPack) {
      out.isResult = true;
      out.hasValue = local.resultHasValue;
      out.valueKind = local.resultValueKind;
      out.valueCollectionKind = local.resultValueCollectionKind;
      out.valueMapKeyKind = local.resultValueMapKeyKind;
      out.valueIsFileHandle = local.resultValueIsFileHandle;
      out.valueStructType = local.resultValueStructType;
      out.errorType = local.resultErrorType;
      return true;
    }
  }
  if (isSimpleCallName(expr, "dereference") && expr.args().size() == 1) {
    const HirExprView targetExpr = expr.args().front();
    if (targetExpr.kind() == HirExprKind::Name) {
      bool hasSemanticTargetBinding = false;
      if (resolveSemanticBindingResultInfoWithPresence(
              targetExpr,
              out,
              hasSemanticTargetBinding,
              true)) {
        auto localIt = localsIn.find(targetExpr.name());
        if (localIt != localsIn.end() &&
            (localIt->second.kind == LocalInfo::Kind::Reference ||
             localIt->second.kind == LocalInfo::Kind::Pointer)) {
          return true;
        }
        return false;
      }
      if (hasSemanticTargetBinding) {
        return false;
      }
      auto localIt = localsIn.find(targetExpr.name());
      if (localIt != localsIn.end() &&
          (localIt->second.kind == LocalInfo::Kind::Reference ||
           localIt->second.kind == LocalInfo::Kind::Pointer) &&
          applyLocalResultInfo(lookupLocal(targetExpr.name()))) {
        return true;
      }
    }
    if (targetExpr.kind() == HirExprKind::Call &&
        getResultArgsPackAccessName(targetExpr, accessName) && targetExpr.args().size() == 2 &&
        targetExpr.args().front().kind() == HirExprKind::Name) {
      bool hasSemanticTargetQuery = false;
      if (resolveSemanticQueryResultInfoWithPresence(targetExpr,
                                                     errorOut,
                                                     out,
                                                     hasSemanticTargetQuery,
                                                     true)) {
        return true;
      }
      if (hasSemanticTargetQuery) {
        return false;
      }
      const LocalResultInfo local = lookupLocal(targetExpr.args().front().name());
      auto localIt = localsIn.find(targetExpr.args().front().name());
      if (local.found && local.isResult && localIt != localsIn.end() && localIt->second.isArgsPack &&
          (localIt->second.argsPackElementKind == LocalInfo::Kind::Reference ||
           localIt->second.argsPackElementKind == LocalInfo::Kind::Pointer)) {
        out.isResult = true;
        out.hasValue = local.resultHasValue;
        out.valueKind = local.resultValueKind;
        out.valueCollectionKind = local.resultValueCollectionKind;
        out.valueMapKeyKind = local.resultValueMapKeyKind;
        out.valueIsFileHandle = local.resultValueIsFileHandle;
        out.valueStructType = local.resultValueStructType;
        out.errorType = local.resultErrorType;
        return true;
      }
    }
  }
  if (isIfCall(expr) && expr.args().size() == 3) {
    auto resolveBranchResultInfo = [&](const HirExprView &branchExpr, ResultExprInfo &branchOut) {
      if (isInlineBodyValueEnvelope(branchExpr, resolveDefinitionCallFn)) {
        return resolveBodyResultExprInfo(branchExpr.bodyArguments(),
                                         localsIn,
                                         resolveMethodCallFn,
                                         resolveDefinitionCallFn,
                                         lookupReturnInfoFn,
                                         inferExprKindFn,
                                         branchOut,
                                         errorOut);
      }
      return resolveResultExprInfoFromLocals(
          branchExpr,
          localsIn,
          resolveMethodCallFn,
          resolveDefinitionCallFn,
          lookupReturnInfoFn,
          inferExprKindFn,
          branchOut,
          errorOut);
    };

    ResultExprInfo thenResultInfo;
    ResultExprInfo elseResultInfo;
    if (!resolveBranchResultInfo(expr.args()[1], thenResultInfo) ||
        !resolveBranchResultInfo(expr.args()[2], elseResultInfo)) {
      return false;
    }
    return mergeControlFlowResultInfos(thenResultInfo, elseResultInfo, out);
  }
  if (isInlineBodyBlockEnvelope(expr, resolveDefinitionCallFn)) {
    return resolveBodyResultExprInfo(expr.bodyArguments(),
                                     localsIn,
                                     resolveMethodCallFn,
                                     resolveDefinitionCallFn,
                                     lookupReturnInfoFn,
                                     inferExprKindFn,
                                     out,
                                     errorOut);
  }
  if (expr.kind() == HirExprKind::Call && !expr.args().empty() &&
      expr.args().front().kind() == HirExprKind::Name && expr.args().front().name() == "Result" &&
      expr.name() == "ok") {
    out.isResult = true;
    out.hasValue = (expr.args().size() > 1);
    if (out.hasValue && expr.args().size() == 2) {
      applyDirectResultValueMetadata(expr.args()[1],
                                     localsIn,
                                     resolveDefinitionCallFn,
                                     inferExprKindFn,
                                     out);
    }
    return true;
  }
  if (isResultBuiltinCall(expr, "map", 3)) {
    ResultExprInfo sourceResultInfo;
    if (!resolveResultExprInfoFromLocals(expr.args()[1],
                                         localsIn,
                                         resolveMethodCallFn,
                                         resolveDefinitionCallFn,
                                         lookupReturnInfoFn,
                                         inferExprKindFn,
                                         sourceResultInfo,
                                         errorOut) ||
        !sourceResultInfo.isResult || !sourceResultInfo.hasValue || !expr.args()[2].isLambda ||
        expr.args()[2].args().size() != 1) {
      return false;
    }

    LocalMap lambdaLocals = localsIn;
    LocalInfo paramInfo;
    applyResultValueInfoToLocal(sourceResultInfo, paramInfo);
    lambdaLocals[expr.args()[2].args().front().name()] = paramInfo;

    HirExprPtr mappedValueExpr = nullptr;
    if (!resolveResultLambdaValueExprForMetadata(expr.args()[2],
                                                 lambdaLocals,
                                                 resolveMethodCallFn,
                                                 resolveDefinitionCallFn,
                                                 lookupReturnInfoFn,
                                                 inferExprKindFn,
                                                 mappedValueExpr,
                                                 errorOut)) {
      return false;
    }

    out.isResult = true;
    out.hasValue = true;
    applyDirectResultValueMetadata(
        *mappedValueExpr, lambdaLocals, resolveDefinitionCallFn, inferExprKindFn, out);
    if (needsSemanticQueryResultValueMetadata(expr, out) &&
        !applySemanticQueryFactResultInfo(expr, errorOut, out)) {
      return false;
    }
    out.errorType = sourceResultInfo.errorType;
    return true;
  }
  if (isResultBuiltinCall(expr, "and_then", 3)) {
    ResultExprInfo sourceResultInfo;
    if (!resolveResultExprInfoFromLocals(expr.args()[1],
                                         localsIn,
                                         resolveMethodCallFn,
                                         resolveDefinitionCallFn,
                                         lookupReturnInfoFn,
                                         inferExprKindFn,
                                         sourceResultInfo,
                                         errorOut) ||
        !sourceResultInfo.isResult || !sourceResultInfo.hasValue || !expr.args()[2].isLambda ||
        expr.args()[2].args().size() != 1) {
      return false;
    }

    LocalMap lambdaLocals = localsIn;
    LocalInfo paramInfo;
    applyResultValueInfoToLocal(sourceResultInfo, paramInfo);
    lambdaLocals[expr.args()[2].args().front().name()] = paramInfo;

    HirExprPtr chainedResultExpr = nullptr;
    if (!resolveResultLambdaValueExprForMetadata(expr.args()[2],
                                                 lambdaLocals,
                                                 resolveMethodCallFn,
                                                 resolveDefinitionCallFn,
                                                 lookupReturnInfoFn,
                                                 inferExprKindFn,
                                                 chainedResultExpr,
                                                 errorOut)) {
      return false;
    }

    ResultExprInfo chainedResultInfo;
    if (!resolveResultExprInfoFromLocals(*chainedResultExpr,
                                         lambdaLocals,
                                         resolveMethodCallFn,
                                         resolveDefinitionCallFn,
                                         lookupReturnInfoFn,
                                         inferExprKindFn,
                                         chainedResultInfo,
                                         errorOut) ||
        !chainedResultInfo.isResult) {
      return false;
    }
    if (chainedResultInfo.errorType.empty()) {
      chainedResultInfo.errorType = sourceResultInfo.errorType;
    }
    if (chainedResultInfo.hasValue &&
        needsSemanticQueryResultValueMetadata(expr, chainedResultInfo)) {
      if (!applySemanticQueryFactResultInfo(expr, errorOut, chainedResultInfo)) {
        return false;
      }
      if (chainedResultInfo.errorType.empty()) {
        chainedResultInfo.errorType = sourceResultInfo.errorType;
      }
    }
    out = std::move(chainedResultInfo);
    return true;
  }
  if (isResultBuiltinCall(expr, "map2", 4)) {
    ResultExprInfo leftResultInfo;
    ResultExprInfo rightResultInfo;
    if (!resolveResultExprInfoFromLocals(expr.args()[1],
                                         localsIn,
                                         resolveMethodCallFn,
                                         resolveDefinitionCallFn,
                                         lookupReturnInfoFn,
                                         inferExprKindFn,
                                         leftResultInfo,
                                         errorOut) ||
        !resolveResultExprInfoFromLocals(expr.args()[2],
                                         localsIn,
                                         resolveMethodCallFn,
                                         resolveDefinitionCallFn,
                                         lookupReturnInfoFn,
                                         inferExprKindFn,
                                         rightResultInfo,
                                         errorOut) ||
        !leftResultInfo.isResult || !leftResultInfo.hasValue || !rightResultInfo.isResult ||
        !rightResultInfo.hasValue || !expr.args()[3].isLambda ||
        expr.args()[3].args().size() != 2) {
      return false;
    }

    if (!leftResultInfo.errorType.empty() && !rightResultInfo.errorType.empty() &&
        leftResultInfo.errorType != rightResultInfo.errorType) {
      return false;
    }

    LocalMap lambdaLocals = localsIn;
    LocalInfo leftParamInfo;
    applyResultValueInfoToLocal(leftResultInfo, leftParamInfo);
    lambdaLocals[expr.args()[3].args().front().name()] = leftParamInfo;

    LocalInfo rightParamInfo;
    applyResultValueInfoToLocal(rightResultInfo, rightParamInfo);
    lambdaLocals[expr.args()[3].args()[1].name()] = rightParamInfo;

    HirExprPtr mappedValueExpr = nullptr;
    if (!resolveResultLambdaValueExprForMetadata(expr.args()[3],
                                                 lambdaLocals,
                                                 resolveMethodCallFn,
                                                 resolveDefinitionCallFn,
                                                 lookupReturnInfoFn,
                                                 inferExprKindFn,
                                                 mappedValueExpr,
                                                 errorOut)) {
      return false;
    }

    out.isResult = true;
    out.hasValue = true;
    applyDirectResultValueMetadata(
        *mappedValueExpr, lambdaLocals, resolveDefinitionCallFn, inferExprKindFn, out);
    if (needsSemanticQueryResultValueMetadata(expr, out) &&
        !applySemanticQueryFactResultInfo(expr, errorOut, out)) {
      return false;
    }
    out.errorType = !leftResultInfo.errorType.empty() ? leftResultInfo.errorType : rightResultInfo.errorType;
    return true;
  }
  // A map `tryAt` result carries the map's value kind; a struct value keeps its struct type
  // from the semantic query fact, so consumers agree on how its payload is packed.
  auto preferSemanticTryAtStructValue = [&]() {
    ResultExprInfo semanticInfo;
    if (applySemanticQueryFactResultInfo(expr, nullptr, semanticInfo) && semanticInfo.hasValue &&
        !semanticInfo.valueStructType.empty()) {
      out = semanticInfo;
    }
  };
  if (expr.kind() == HirExprKind::Call && expr.isMethodCall && expr.name() == "tryAt") {
    auto assignTryAtMapResultInfo = [&](LocalInfo::ValueKind valueKind) {
      if (valueKind == LocalInfo::ValueKind::Unknown) {
        return false;
      }
      out.isResult = true;
      out.hasValue = true;
      out.valueKind = valueKind;
      out.errorType = "ContainerError";
      preferSemanticTryAtStructValue();
      return true;
    };
    const auto methodTargetInfo =
        resolveCollectionPairTypeInfo(expr.args().front(), localsIn, inferCallKeyValueTargetInfo);
    if (methodTargetInfo.isKeyValueTarget && assignTryAtMapResultInfo(methodTargetInfo.keyValueValueKind)) {
      return true;
    }
    if (expr.args().front().kind() == HirExprKind::Call) {
      const HirExprView receiverExpr = expr.args().front();
      HirDefinitionPtr receiverDef = receiverExpr.isMethodCall
                                         ? resolveMethod(receiverExpr)
                                         : resolveDefinitionCallFn(receiverExpr);
      if (receiverDef != nullptr) {
        std::string collectionName;
        std::vector<std::string> collectionArgs;
        if (inferDeclaredReturnCollection(*receiverDef, collectionName, collectionArgs) &&
            collectionName == "map" && collectionArgs.size() == 2 &&
            assignTryAtMapResultInfo(valueKindFromTypeName(collectionArgs.back()))) {
          return true;
        }
      }
    }

    LocalInfo::ValueKind builtinTryAtKind = LocalInfo::ValueKind::Unknown;
    if (resolveResultValueKindFromHir(expr, builtinTryAtKind) &&
        assignTryAtMapResultInfo(builtinTryAtKind)) {
      return true;
    }
  }
  if (expr.kind() == HirExprKind::Call && !expr.args().empty() && isMapTryAtCallName(expr)) {
    const auto targetInfo =
        resolveCollectionPairTypeInfo(expr.args().front(), localsIn, inferCallKeyValueTargetInfo);
    if (targetInfo.isKeyValueTarget && targetInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown) {
      out.isResult = true;
      out.hasValue = true;
      out.valueKind = targetInfo.keyValueValueKind;
      out.errorType = "ContainerError";
      preferSemanticTryAtStructValue();
      return true;
    }
  }
  if (expr.kind() == HirExprKind::Call && hasHirPublishedFacts() && hasHirPublishedFacts() &&
      expr.semanticNodeId != 0) {
    const auto *queryFact = findHirQueryFact(expr);
    if (queryFact == nullptr) {
      assignSemanticResultError(
          errorOut, "missing semantic-product query fact: " + describeSemanticResultCall(expr));
      return false;
    }
    if (!queryFact->hasResultType) {
      return false;
    }
    out.isResult = true;
    out.hasValue = queryFact->resultTypeHasValue;
    out.errorType = resolveSemanticQueryResultErrorTypeText(*queryFact);
    if (!out.hasValue) {
      return true;
    }
    if (!applySemanticResultValueTypeText(resolveSemanticQueryResultValueTypeText(*queryFact),
                                          out)) {
      assignSemanticResultError(
          errorOut,
          "incomplete semantic-product query fact: " + describeSemanticResultCall(expr));
      return false;
    }
    return true;
  }
  if (expr.kind() == HirExprKind::Name) {
    bool hasSemanticBinding = false;
    if (resolveSemanticBindingResultInfoWithPresence(expr, out, hasSemanticBinding)) {
      return true;
    }
    if (hasSemanticBinding) {
      return false;
    }
  }
  return resolveResultExprInfo(
      expr, lookupLocal, resolveMethod, resolveDefinitionCallFn, lookupDefinitionResult, out);
}

ResolveResultExprInfoWithLocalsFn makeResolveResultExprInfoFromLocals(
    const ResolveMethodCallWithLocalsFn &resolveMethodCall,
    const ResolveCallDefinitionFn &resolveDefinitionCall,
    const LookupReturnInfoFn &lookupReturnInfo,
    const ExprLocalsValueKindFn &inferExprKind,
    std::string *errorOut) {
  return [resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, errorOut](
             const HirExprView &expr, const LocalMap &localsIn, ResultExprInfo &out) {
    return resolveResultExprInfoFromLocals(
        expr,
        localsIn,
        resolveMethodCall,
        resolveDefinitionCall,
        lookupReturnInfo,
        inferExprKind,
        out,
        errorOut);
  };
}

} // namespace primec::ir_lowerer
