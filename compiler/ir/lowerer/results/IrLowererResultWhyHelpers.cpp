#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "results/IrLowererResultInternal.h"
#include "strings/IrLowererStringPushMarks.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

std::string resolveSemanticQueryResultErrorTypeText(
    const SemanticProgramQueryFact &queryFact) {
  if (hasHirPublishedFacts() && hasHirPublishedFacts() &&
      queryFact.resultErrorTypeId != InvalidSymbolId) {
    std::string resolvedErrorType = std::string(hirString(queryFact.resultErrorTypeId));
    if (!resolvedErrorType.empty()) {
      return trimTemplateTypeText(resolvedErrorType);
    }
  }
  return trimTemplateTypeText(queryFact.resultErrorType);
}

bool resultErrorTypesMatch(std::string left, std::string right) {
  left = trimTemplateTypeText(left);
  right = trimTemplateTypeText(right);
  if (left == right) {
    return true;
  }
  if (!left.empty() && left.front() != '/' && "/" + left == right) {
    return true;
  }
  return !right.empty() && right.front() != '/' && left == "/" + right;
}

namespace {

HirExprPtr resultWhyValueArgument(const HirExprView &expr, std::string &error) {
  const bool methodCall = expr.isMethodCall && !expr.args().empty() &&
                          expr.args().front().kind() == HirExprKind::Name &&
                          expr.args().front().name() == "Result" && expr.name() == "why";
  const bool receiverArgCall = !expr.isMethodCall && !expr.args().empty() &&
                               expr.args().front().kind() == HirExprKind::Name &&
                               expr.args().front().name() == "Result" && expr.name() == "why";
  const bool qualifiedCall =
      !expr.isMethodCall &&
      ((expr.name() == "why" &&
        (expr.namespacePrefix() == "Result" || expr.namespacePrefix() == "/result/Result" ||
         expr.namespacePrefix() == "/std/result/Result")) ||
       expr.name() == "Result.why" || expr.sourceName() == "Result.why");
  if (!methodCall && !receiverArgCall && !qualifiedCall) {
    return nullptr;
  }
  const size_t expectedArgs = (methodCall || receiverArgCall) ? 2u : 1u;
  if (expr.args().size() != expectedArgs) {
    error = "Result.why requires exactly one argument";
    return nullptr;
  }
  return HirExprPtr(expr.args()[(methodCall || receiverArgCall) ? 1u : 0u]);
}

} // namespace

ResultWhyMethodCallEmitResult tryEmitResultWhyCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    int32_t &onErrorTempCounter,
    const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo,
    const ResolveCallDefinitionFn &resolveDefinitionCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<int32_t(const std::string &)> &internString,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<LocalInfo::Kind(const HirExprView &)> &bindingKind,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<LocalInfo::ValueKind(const std::string &)> &valueKindFromTypeName,
    const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &)>
        &emitInlineDefinitionCall,
    const std::function<bool(int32_t)> &emitFileErrorWhy,
    std::vector<IrInstruction> *instructionsOut,
    std::string &error) {
  std::string matchError;
  HirExprPtr valueArg = resultWhyValueArgument(expr, matchError);
  if (valueArg == nullptr && matchError.empty()) {
    return ResultWhyMethodCallEmitResult::NotHandled;
  }
  if (valueArg == nullptr) {
    error = std::move(matchError);
    return ResultWhyMethodCallEmitResult::Error;
  }

  ResultExprInfo resultInfo;
  if (!resolveResultExprInfo ||
      !resolveResultExprInfo(*valueArg, localsIn, resultInfo) ||
      !resultInfo.isResult) {
    error = "Result.why requires Result argument";
    return ResultWhyMethodCallEmitResult::Error;
  }

  auto hasImportedStdlibResultSum = [&]() {
    if (defMap.find("/std/result/Result") != defMap.end()) {
      return true;
    }
    for (const auto &entry : defMap) {
      if (entry.first.rfind("/std/result/Result__", 0) == 0) {
        return true;
      }
    }
    return false;
  };

  auto directCallReturnsImportedStdlibResultSum = [&](const HirExprView &valueExpr,
                                                      bool &returnsResultOut) {
    returnsResultOut = false;
    // A definition returning the stdlib Result sum returns its sum storage, whatever the
    // payload types (the semantic query fact decides when present); the legacy `Result.ok`
    // method form stays packed.
    if (valueExpr.kind() != HirExprKind::Call || valueExpr.isMethodCall || !resolveDefinitionCall ||
        !hasImportedStdlibResultSum()) {
      return true;
    }
    if (hasHirPublishedFacts() && hasHirPublishedFacts() && valueExpr.semanticNodeId != 0) {
      const SemanticProgramQueryFact *queryFact = findHirQueryFact(valueExpr);
      if (queryFact == nullptr) {
        error = "missing semantic-product Result.why source query fact: " + valueExpr.name();
        return false;
      }
      if (!queryFact->hasResultType || queryFact->resultTypeHasValue != resultInfo.hasValue ||
          resolveSemanticQueryResultErrorTypeText(*queryFact) !=
              trimTemplateTypeText(resultInfo.errorType)) {
        error = "stale semantic-product Result.why source query metadata: " + valueExpr.name();
        return false;
      }
      returnsResultOut = true;
      return true;
    }
    HirDefinitionPtr calleeDef = resolveDefinitionCall(valueExpr);
    if (calleeDef == nullptr) {
      return true;
    }
    for (const auto &transform : calleeDef->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      std::string base;
      std::string argList;
      if (!splitTemplateTypeName(trimTemplateTypeText(transform.templateArgs.front()), base, argList)) {
        continue;
      }
      if (normalizeCollectionBindingTypeName(base) == "Result") {
        returnsResultOut = true;
        return true;
      }
    }
    return true;
  };

  auto tryEmitStdlibResultSumValue = [&](bool &emittedOut) -> bool {
    emittedOut = false;
    const HirExprView valueExpr = *valueArg;
    if (valueExpr.kind() == HirExprKind::Name) {
      auto localIt = localsIn.find(valueExpr.name());
      if (localIt != localsIn.end()) {
        const std::string &structType = localIt->second.structTypeName;
        if (structType == "/std/result/Result" ||
            structType.rfind("/std/result/Result__", 0) == 0) {
          emittedOut = true;
          return emitExpr(valueExpr, localsIn);
        }
      }
    }
    if (valueExpr.kind() == HirExprKind::Call && isSimpleCallName(valueExpr, "dereference") &&
        valueExpr.args().size() == 1 && valueExpr.args().front().kind() == HirExprKind::Name &&
        hasImportedStdlibResultSum()) {
      auto localIt = localsIn.find(valueExpr.args().front().name());
      if (localIt != localsIn.end() &&
          (localIt->second.kind == LocalInfo::Kind::Reference ||
           localIt->second.kind == LocalInfo::Kind::Pointer) &&
          localIt->second.isResult &&
          resultErrorTypesMatch(localIt->second.resultErrorType,
                                resultInfo.errorType)) {
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
        emittedOut = true;
        return true;
      }
    }
    bool directCallReturnsStdlibResult = false;
    if (!directCallReturnsImportedStdlibResultSum(
            valueExpr, directCallReturnsStdlibResult)) {
      return false;
    }
    if (directCallReturnsStdlibResult) {
      emittedOut = true;
      return emitExpr(valueExpr, localsIn);
    }
    return true;
  };

  auto emitStdlibResultSumErrorWhy = [&](int32_t resultLocal) -> bool {
    std::string errorStructPath;
    if (resolveStructTypeName(resultInfo.errorType, expr.namespacePrefix(), errorStructPath)) {
      const std::string whyPath = errorStructPath + "/why";
      auto whyIt = defMap.find(whyPath);
      if (whyIt == defMap.end() || whyIt->second == nullptr ||
          whyIt->second->parameters.size() != 1) {
        return emitResultWhyEmptyString(internString, emitInstruction);
      }
      ReturnInfo whyReturn;
      if (!getReturnInfo || !getReturnInfo(whyIt->second->fullPath, whyReturn)) {
        return false;
      }
      if (whyReturn.returnsVoid || whyReturn.returnsArray ||
          whyReturn.kind != LocalInfo::ValueKind::String) {
        error = "Result.why requires a string-returning why() for " + resultInfo.errorType;
        return false;
      }
      StructSlotLayoutInfo errorLayout;
      if (!resolveStructSlotLayout(errorStructPath, errorLayout)) {
        return false;
      }
      const int32_t payloadPtrLocal = allocTempLocal();
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
      emitInstruction(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
      emitInstruction(IrOpcode::AddI64, 0);
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadPtrLocal));

      LocalMap callLocals = localsIn;
      const std::string payloadLocalName =
          "__result_sum_error_payload_" + std::to_string(onErrorTempCounter++);
      LocalInfo payloadInfo;
      payloadInfo.kind = LocalInfo::Kind::Value;
      payloadInfo.valueKind = LocalInfo::ValueKind::Int64;
      payloadInfo.structTypeName = errorStructPath;
      payloadInfo.structSlotCount = errorLayout.totalSlots;
      payloadInfo.index = payloadPtrLocal;
      callLocals.emplace(payloadLocalName, payloadInfo);

      HirBuiltExpr payloadExpr;
      payloadExpr.setKind(HirExprKind::Name);
      payloadExpr.setName(payloadLocalName);
      payloadExpr.setNamespacePrefix(expr.namespacePrefix());

      HirBuiltExpr callExpr;
      callExpr.setKind(HirExprKind::Call);
      callExpr.setName(whyPath);
      callExpr.setNamespacePrefix(expr.namespacePrefix());
      callExpr.isMethodCall = false;
      callExpr.isBinding = false;
      callExpr.mutableArgs().push_back(payloadExpr);
      callExpr.mutableArgNames().push_back(std::nullopt);
      return emitInlineDefinitionCall(callExpr, *whyIt->second, callLocals);
    }

    LocalInfo::ValueKind errorKind = valueKindFromTypeName(resultInfo.errorType);
    if (!isSupportedResultWhyErrorKind(errorKind)) {
      return emitResultWhyEmptyString(internString, emitInstruction);
    }
    const int32_t payloadLocal = allocTempLocal();
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
    emitInstruction(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
    emitInstruction(IrOpcode::AddI64, 0);
    emitInstruction(IrOpcode::LoadIndirect, 0);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadLocal));

    ResultWhyExprOps payloadOps = makeResultWhyExprOps(payloadLocal,
                                                       expr.namespacePrefix(),
                                                       onErrorTempCounter,
                                                       internString,
                                                       allocTempLocal,
                                                       emitInstruction);
    return emitResultWhyCallWithComposedOps(
        expr,
        resultInfo,
        localsIn,
        payloadLocal,
        defMap,
        payloadOps,
        resolveStructTypeName,
        getReturnInfo,
        bindingKind,
        resolveStructSlotLayout,
        valueKindFromTypeName,
        emitInlineDefinitionCall,
        emitFileErrorWhy,
        error);
  };

  bool emittedStdlibResultSum = false;
  if (instructionsOut != nullptr &&
      !tryEmitStdlibResultSumValue(emittedStdlibResultSum)) {
    return ResultWhyMethodCallEmitResult::Error;
  }
  if (emittedStdlibResultSum && instructionsOut != nullptr) {
    if (!emitExpr) {
      return ResultWhyMethodCallEmitResult::Error;
    }
    const int32_t resultLocal = allocTempLocal();
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
    emitInstruction(IrOpcode::PushI64, IrSlotBytes);
    emitInstruction(IrOpcode::AddI64, 0);
    emitInstruction(IrOpcode::LoadIndirect, 0);
    emitInstruction(IrOpcode::PushI32, 1);
    emitInstruction(IrOpcode::CmpEqI32, 0);
    const size_t jumpEmptyIndex = instructionsOut->size();
    emitInstruction(IrOpcode::JumpIfZero, 0);
    if (!emitStdlibResultSumErrorWhy(resultLocal)) {
      return ResultWhyMethodCallEmitResult::Error;
    }
    const size_t jumpEndIndex = instructionsOut->size();
    emitInstruction(IrOpcode::Jump, 0);
    const size_t emptyIndex = instructionsOut->size();
    (*instructionsOut)[jumpEmptyIndex].imm = static_cast<int32_t>(emptyIndex);
    if (!emitResultWhyEmptyString(internString, emitInstruction)) {
      return ResultWhyMethodCallEmitResult::Error;
    }
    const size_t endIndex = instructionsOut->size();
    (*instructionsOut)[jumpEndIndex].imm = static_cast<int32_t>(endIndex);
    return ResultWhyMethodCallEmitResult::Emitted;
  }

  int32_t errorLocal = 0;
  if (!emitResultWhyLocalsFromValueExpr(
          *valueArg,
          localsIn,
          resultInfo,
          emitExpr,
          allocTempLocal,
          emitInstruction,
          errorLocal)) {
    return ResultWhyMethodCallEmitResult::Error;
  }

  const ResultWhyExprOps resultWhyExprOps = makeResultWhyExprOps(errorLocal,
                                                                 expr.namespacePrefix(),
                                                                 onErrorTempCounter,
                                                                 internString,
                                                                 allocTempLocal,
                                                                 emitInstruction);

  if (instructionsOut != nullptr) {
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal));
    emitInstruction(IrOpcode::PushI64, 0);
    emitInstruction(IrOpcode::CmpEqI64, 0);
    const size_t jumpNonEmptyIndex = instructionsOut->size();
    emitInstruction(IrOpcode::JumpIfZero, 0);
    if (!resultWhyExprOps.emitEmptyString()) {
      return ResultWhyMethodCallEmitResult::Error;
    }
    const size_t jumpEndIndex = instructionsOut->size();
    emitInstruction(IrOpcode::Jump, 0);
    const size_t nonEmptyIndex = instructionsOut->size();
    (*instructionsOut)[jumpNonEmptyIndex].imm = static_cast<int32_t>(nonEmptyIndex);

    if (!emitResultWhyCallWithComposedOps(
            expr,
            resultInfo,
            localsIn,
            errorLocal,
            defMap,
            resultWhyExprOps,
            resolveStructTypeName,
            getReturnInfo,
            bindingKind,
            resolveStructSlotLayout,
            valueKindFromTypeName,
            emitInlineDefinitionCall,
            emitFileErrorWhy,
            error)) {
      return ResultWhyMethodCallEmitResult::Error;
    }

    const size_t endIndex = instructionsOut->size();
    (*instructionsOut)[jumpEndIndex].imm = static_cast<int32_t>(endIndex);
    return ResultWhyMethodCallEmitResult::Emitted;
  }

  return emitResultWhyCallWithComposedOps(
             expr,
             resultInfo,
             localsIn,
             errorLocal,
             defMap,
             resultWhyExprOps,
             resolveStructTypeName,
             getReturnInfo,
             bindingKind,
             resolveStructSlotLayout,
             valueKindFromTypeName,
             emitInlineDefinitionCall,
             emitFileErrorWhy,
             error)
             ? ResultWhyMethodCallEmitResult::Emitted
             : ResultWhyMethodCallEmitResult::Error;
}

ResultWhyDispatchEmitResult tryEmitResultWhyDispatchCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    int32_t &onErrorTempCounter,
    const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo,
    const ResolveCallDefinitionFn &resolveDefinitionCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<int32_t(const std::string &)> &internString,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<LocalInfo::Kind(const HirExprView &)> &bindingKind,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<LocalInfo::ValueKind(const std::string &)> &valueKindFromTypeName,
    const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &)>
        &emitInlineDefinitionCall,
    const std::function<bool(int32_t)> &emitFileErrorWhy,
    std::vector<IrInstruction> *instructionsOut,
    std::string &error) {
  const ResultWhyMethodCallEmitResult resultWhyCallResult = tryEmitResultWhyCall(
      expr,
      localsIn,
      defMap,
      onErrorTempCounter,
      resolveResultExprInfo,
      resolveDefinitionCall,
      emitExpr,
      allocTempLocal,
      emitInstruction,
      internString,
      resolveStructTypeName,
      getReturnInfo,
      bindingKind,
      resolveStructSlotLayout,
      valueKindFromTypeName,
      emitInlineDefinitionCall,
      emitFileErrorWhy,
      instructionsOut,
      error);
  if (resultWhyCallResult == ResultWhyMethodCallEmitResult::Emitted) {
    return ResultWhyDispatchEmitResult::Emitted;
  }
  if (resultWhyCallResult == ResultWhyMethodCallEmitResult::Error) {
    return ResultWhyDispatchEmitResult::Error;
  }

  std::function<void(int32_t)> emitFileErrorWhyThunk;
  if (emitFileErrorWhy) {
    emitFileErrorWhyThunk = [&](int32_t errorLocal) {
      (void)emitFileErrorWhy(errorLocal);
    };
  }
  const FileErrorWhyCallEmitResult fileErrorWhyResult = tryEmitFileErrorWhyCall(
      expr,
      localsIn,
      emitExpr,
      allocTempLocal,
      emitInstruction,
      emitFileErrorWhyThunk,
      error);
  if (fileErrorWhyResult == FileErrorWhyCallEmitResult::Emitted) {
    return ResultWhyDispatchEmitResult::Emitted;
  }
  if (fileErrorWhyResult == FileErrorWhyCallEmitResult::Error) {
    return ResultWhyDispatchEmitResult::Error;
  }
  return ResultWhyDispatchEmitResult::NotHandled;
}

bool emitResultWhyLocalsFromValueExpr(
    const HirExprView &valueExpr,
    const LocalMap &localsIn,
    const ResultExprInfo &resultInfo,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    int32_t &errorLocalOut) {
  if (!emitExpr || !emitExpr(valueExpr, localsIn)) {
    return false;
  }

  const int32_t resultLocal = allocTempLocal();
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
  errorLocalOut = allocTempLocal();
  emitResultWhyErrorLocalFromResult(
      resultLocal, resultInfo, errorLocalOut, allocTempLocal, emitInstruction);
  return true;
}

ResultWhyExprOps makeResultWhyExprOps(
    int32_t errorLocal,
    const std::string &namespacePrefix,
    int32_t &onErrorTempCounter,
    const std::function<int32_t(const std::string &)> &internString,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  ResultWhyExprOps ops;
  int32_t *tempCounter = &onErrorTempCounter;
  ops.emitEmptyString = [internString, emitInstruction]() {
    return emitResultWhyEmptyString(internString, emitInstruction);
  };
  ops.makeErrorValueExpr =
      [errorLocal, namespacePrefix, tempCounter](LocalMap &callLocals,
                                                 LocalInfo::ValueKind valueKind) {
        const int32_t tempOrdinal = (*tempCounter)++;
        return makeResultWhyErrorValueExpr(
            errorLocal, valueKind, namespacePrefix, tempOrdinal, callLocals);
      };
  ops.makeBoolErrorExpr =
      [errorLocal, namespacePrefix, tempCounter, allocTempLocal, emitInstruction](
          LocalMap &callLocals) {
        const int32_t tempOrdinal = (*tempCounter)++;
        return makeResultWhyBoolErrorExpr(
            errorLocal,
            namespacePrefix,
            tempOrdinal,
            callLocals,
            allocTempLocal,
            emitInstruction);
      };
  return ops;
}

ResultWhyCallOps makeResultWhyCallOps(
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<LocalInfo::Kind(const HirExprView &)> &bindingKind,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<LocalInfo::ValueKind(const std::string &)> &valueKindFromTypeName,
    const std::function<HirBuiltExpr(LocalMap &, LocalInfo::ValueKind)> &makeErrorValueExpr,
    const std::function<HirBuiltExpr(LocalMap &)> &makeBoolErrorExpr,
    const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &)>
        &emitInlineDefinitionCall,
    const std::function<bool(int32_t)> &emitFileErrorWhy,
    const std::function<bool()> &emitEmptyString) {
  ResultWhyCallOps ops;
  ops.resolveStructTypeName = resolveStructTypeName;
  ops.getReturnInfo = getReturnInfo;
  ops.bindingKind = bindingKind;
  ops.extractFirstBindingTypeTransform = [](const HirExprView &bindingExpr,
                                            std::string &typeNameOut,
                                            std::vector<std::string> &templateArgsOut) {
    return extractFirstBindingTypeTransform(bindingExpr, typeNameOut, templateArgsOut);
  };
  ops.resolveStructSlotLayout = resolveStructSlotLayout;
  ops.valueKindFromTypeName = valueKindFromTypeName;
  ops.makeErrorValueExpr = makeErrorValueExpr;
  ops.makeBoolErrorExpr = makeBoolErrorExpr;
  ops.emitInlineDefinitionCall = emitInlineDefinitionCall;
  ops.emitFileErrorWhy = emitFileErrorWhy;
  ops.emitEmptyString = emitEmptyString;
  return ops;
}

bool emitResultWhyCallWithComposedOps(
    const HirExprView &expr,
    const ResultExprInfo &resultInfo,
    const LocalMap &localsIn,
    int32_t errorLocal,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResultWhyExprOps &exprOps,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<LocalInfo::Kind(const HirExprView &)> &bindingKind,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<LocalInfo::ValueKind(const std::string &)> &valueKindFromTypeName,
    const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &)>
        &emitInlineDefinitionCall,
    const std::function<bool(int32_t)> &emitFileErrorWhy,
    std::string &error) {
  const ResultWhyCallOps ops = makeResultWhyCallOps(
      resolveStructTypeName,
      getReturnInfo,
      bindingKind,
      resolveStructSlotLayout,
      valueKindFromTypeName,
      [&](LocalMap &callLocals, LocalInfo::ValueKind valueKind) {
        return exprOps.makeErrorValueExpr(callLocals, valueKind);
      },
      [&](LocalMap &callLocals) { return exprOps.makeBoolErrorExpr(callLocals); },
      emitInlineDefinitionCall,
      emitFileErrorWhy,
      [&]() { return exprOps.emitEmptyString(); });
  return emitResolvedResultWhyCall(
             expr, resultInfo, localsIn, errorLocal, defMap, ops, error) ==
         ResultWhyCallEmitResult::Emitted;
}

bool isSupportedResultWhyErrorKind(LocalInfo::ValueKind kind) {
  return kind == LocalInfo::ValueKind::Int32 || kind == LocalInfo::ValueKind::Int64 ||
         (kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8) || kind == LocalInfo::ValueKind::Bool;
}

std::string normalizeResultWhyErrorName(const std::string &errorType, LocalInfo::ValueKind errorKind) {
  if (errorType == "FileError" || errorType == "/std/file/FileError") {
    return "FileError";
  }
  switch (errorKind) {
    case LocalInfo::ValueKind::Int32:
      return "i32";
    case LocalInfo::ValueKind::Int64:
      return "i64";
    case LocalInfo::ValueKind::UInt64:
      return "u64";
      case LocalInfo::ValueKind::UInt8:
      return "u8";
    case LocalInfo::ValueKind::Bool:
      return "bool";
    default:
      return errorType;
  }
}

void emitResultWhyErrorLocalFromResult(
    int32_t resultLocal,
    const ResultExprInfo &resultInfo,
    int32_t errorLocal,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  if (usesInlineBufferResultErrorDiscriminator(resultInfo)) {
    const int32_t upperLocal = allocTempLocal();
    const int32_t lowerLocal = allocTempLocal();
    const int32_t isErrorLocal = allocTempLocal();
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
    emitInstruction(IrOpcode::PushI64, 4294967296ull);
    emitInstruction(IrOpcode::DivI64, 0);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(upperLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(upperLocal));
    emitInstruction(IrOpcode::PushI64, 4294967296ull);
    emitInstruction(IrOpcode::MulI64, 0);
    emitInstruction(IrOpcode::SubI64, 0);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(lowerLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(lowerLocal));
    emitInstruction(IrOpcode::PushI64, 0);
    emitInstruction(IrOpcode::CmpEqI64, 0);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(isErrorLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(upperLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(isErrorLocal));
    emitInstruction(IrOpcode::MulI64, 0);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
    return;
  }
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
  if (resultInfo.hasValue) {
    emitInstruction(IrOpcode::PushI64, 4294967296ull);
    emitInstruction(IrOpcode::DivI64, 0);
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
}

void emitPackedResultPayloadLocalFromResult(
    int32_t resultLocal,
    const ResultExprInfo &resultInfo,
    int32_t errorLocal,
    int32_t payloadLocal,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
  if (!usesInlineBufferResultErrorDiscriminator(resultInfo)) {
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal));
    emitInstruction(IrOpcode::PushI64, 4294967296ull);
    emitInstruction(IrOpcode::MulI64, 0);
    emitInstruction(IrOpcode::SubI64, 0);
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadLocal));
}

bool emitResultWhyEmptyString(
    const std::function<int32_t(const std::string &)> &internString,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  const int32_t index = internString("");
  emitInstruction(stringLiteralPushOp(IrOpcode::PushI64), static_cast<uint64_t>(index));
  return true;
}

HirBuiltExpr makeResultWhyErrorValueExpr(int32_t errorLocal,
                                         LocalInfo::ValueKind valueKind,
                                         const std::string &namespacePrefix,
                                         int32_t tempOrdinal,
                                         LocalMap &callLocals) {
  std::string localName = "__result_why_err_" + std::to_string(tempOrdinal);
  LocalInfo info;
  info.index = errorLocal;
  info.isMutable = false;
  info.kind = LocalInfo::Kind::Value;
  info.valueKind = valueKind;
  callLocals.emplace(localName, info);

  HirBuiltExpr errorExpr;
  errorExpr.setKind(HirExprKind::Name);
  errorExpr.setName(std::move(localName));
  errorExpr.setNamespacePrefix(namespacePrefix);
  return errorExpr;
}

HirBuiltExpr
makeResultWhyBoolErrorExpr(int32_t errorLocal,
                           const std::string &namespacePrefix,
                           int32_t tempOrdinal,
                           LocalMap &callLocals,
                           const std::function<int32_t()> &allocTempLocal,
                           const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  const int32_t boolLocal = allocTempLocal();
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal));
  emitInstruction(IrOpcode::PushI64, 0);
  emitInstruction(IrOpcode::CmpEqI64, 0);
  emitInstruction(IrOpcode::PushI64, 0);
  emitInstruction(IrOpcode::CmpEqI64, 0);
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(boolLocal));

  std::string localName = "__result_why_bool_" + std::to_string(tempOrdinal);
  LocalInfo info;
  info.index = boolLocal;
  info.isMutable = false;
  info.kind = LocalInfo::Kind::Value;
  info.valueKind = LocalInfo::ValueKind::Bool;
  callLocals.emplace(localName, info);

  HirBuiltExpr errorExpr;
  errorExpr.setKind(HirExprKind::Name);
  errorExpr.setName(std::move(localName));
  errorExpr.setNamespacePrefix(namespacePrefix);
  return errorExpr;
}

ResultWhyCallEmitResult
emitResolvedResultWhyCall(const HirExprView &expr,
                          const ResultExprInfo &resultInfo,
                          const LocalMap &localsIn,
                          int32_t errorLocal,
                          const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                          const ResultWhyCallOps &ops,
                          std::string &error) {
  std::string errorStructPath;
  if (ops.resolveStructTypeName(resultInfo.errorType, expr.namespacePrefix(), errorStructPath)) {
    const std::string whyPath = errorStructPath + "/why";
    auto whyIt = defMap.find(whyPath);
    if (whyIt != defMap.end() && whyIt->second && whyIt->second->parameters.size() == 1) {
      ReturnInfo whyReturn;
      if (!ops.getReturnInfo || !ops.getReturnInfo(whyIt->second->fullPath, whyReturn)) {
        return ResultWhyCallEmitResult::Error;
      }
      if (whyReturn.returnsVoid || whyReturn.returnsArray ||
          whyReturn.kind != LocalInfo::ValueKind::String) {
        error = "Result.why requires a string-returning why() for " + resultInfo.errorType;
        return ResultWhyCallEmitResult::Error;
      }
      const HirExprView param = whyIt->second->parameters.front();
      LocalInfo::Kind paramKind = ops.bindingKind(param);
      std::string paramTypeName;
      std::vector<std::string> paramTemplateArgs;
      if (paramKind == LocalInfo::Kind::Value &&
          ops.extractFirstBindingTypeTransform(param, paramTypeName, paramTemplateArgs) &&
          paramTemplateArgs.empty()) {
        std::string paramStructPath;
        LocalMap callLocals = localsIn;
        if (ops.resolveStructTypeName(paramTypeName, param.namespacePrefix(), paramStructPath) &&
            paramStructPath == errorStructPath) {
          StructSlotLayoutInfo layout;
          if (!ops.resolveStructSlotLayout(errorStructPath, layout)) {
            return ResultWhyCallEmitResult::Error;
          }
          if (layout.fields.size() != 1 || !layout.fields.front().structPath.empty() ||
              !isSupportedResultWhyErrorKind(layout.fields.front().valueKind)) {
            return ops.emitEmptyString() ? ResultWhyCallEmitResult::Emitted
                                         : ResultWhyCallEmitResult::Error;
          }
          HirBuiltExpr errorValueExpr =
              layout.fields.front().valueKind == LocalInfo::ValueKind::Bool
                  ? ops.makeBoolErrorExpr(callLocals)
                  : ops.makeErrorValueExpr(callLocals, layout.fields.front().valueKind);
          HirBuiltExpr ctorExpr;
          ctorExpr.setKind(HirExprKind::Call);
          ctorExpr.setName(errorStructPath);
          ctorExpr.setNamespacePrefix(expr.namespacePrefix());
          ctorExpr.isMethodCall = false;
          ctorExpr.isBinding = false;
          ctorExpr.mutableArgs().push_back(errorValueExpr);
          ctorExpr.mutableArgNames().push_back(std::nullopt);
          HirBuiltExpr callExpr;
          callExpr.setKind(HirExprKind::Call);
          callExpr.setName(whyPath);
          callExpr.setNamespacePrefix(expr.namespacePrefix());
          callExpr.isMethodCall = false;
          callExpr.isBinding = false;
          callExpr.mutableArgs().push_back(ctorExpr);
          callExpr.mutableArgNames().push_back(std::nullopt);
          return ops.emitInlineDefinitionCall(callExpr, *whyIt->second, callLocals)
                     ? ResultWhyCallEmitResult::Emitted
                     : ResultWhyCallEmitResult::Error;
        }
        LocalInfo::ValueKind paramKindValue = ops.valueKindFromTypeName(paramTypeName);
        if (isSupportedResultWhyErrorKind(paramKindValue)) {
          HirBuiltExpr errorValueExpr = paramKindValue == LocalInfo::ValueKind::Bool
                                            ? ops.makeBoolErrorExpr(callLocals)
                                            : ops.makeErrorValueExpr(callLocals, paramKindValue);
          HirBuiltExpr callExpr;
          callExpr.setKind(HirExprKind::Call);
          callExpr.setName(whyPath);
          callExpr.setNamespacePrefix(expr.namespacePrefix());
          callExpr.isMethodCall = false;
          callExpr.isBinding = false;
          callExpr.mutableArgs().push_back(errorValueExpr);
          callExpr.mutableArgNames().push_back(std::nullopt);
          return ops.emitInlineDefinitionCall(callExpr, *whyIt->second, callLocals)
                     ? ResultWhyCallEmitResult::Emitted
                     : ResultWhyCallEmitResult::Error;
        }
      }
    }
  }

  LocalInfo::ValueKind errorKind = ops.valueKindFromTypeName(resultInfo.errorType);
  if (isSupportedResultWhyErrorKind(errorKind)) {
    const std::string whyPath =
        "/" + normalizeResultWhyErrorName(resultInfo.errorType, errorKind) + "/why";
    auto whyIt = defMap.find(whyPath);
    if (whyIt != defMap.end() && whyIt->second && whyIt->second->parameters.size() == 1) {
      ReturnInfo whyReturn;
      if (!ops.getReturnInfo || !ops.getReturnInfo(whyIt->second->fullPath, whyReturn)) {
        return ResultWhyCallEmitResult::Error;
      }
      if (whyReturn.returnsVoid || whyReturn.returnsArray ||
          whyReturn.kind != LocalInfo::ValueKind::String) {
        error = "Result.why requires a string-returning why() for " + resultInfo.errorType;
        return ResultWhyCallEmitResult::Error;
      }
      LocalMap callLocals = localsIn;
      HirBuiltExpr errorValueExpr = errorKind == LocalInfo::ValueKind::Bool
                                        ? ops.makeBoolErrorExpr(callLocals)
                                        : ops.makeErrorValueExpr(callLocals, errorKind);
      HirBuiltExpr callExpr;
      callExpr.setKind(HirExprKind::Call);
      callExpr.setName(whyPath);
      callExpr.setNamespacePrefix(expr.namespacePrefix());
      callExpr.isMethodCall = false;
      callExpr.isBinding = false;
      callExpr.mutableArgs().push_back(errorValueExpr);
      callExpr.mutableArgNames().push_back(std::nullopt);
      return ops.emitInlineDefinitionCall(callExpr, *whyIt->second, callLocals)
                 ? ResultWhyCallEmitResult::Emitted
                 : ResultWhyCallEmitResult::Error;
    }
  }

  if (resultInfo.errorType == "FileError" || resultInfo.errorType == "/std/file/FileError") {
    if (!ops.emitFileErrorWhy) {
      error = "FileError.why emitter is unavailable";
      return ResultWhyCallEmitResult::Error;
    }
    return ops.emitFileErrorWhy(errorLocal) ? ResultWhyCallEmitResult::Emitted
                                            : ResultWhyCallEmitResult::Error;
  }
  return ops.emitEmptyString() ? ResultWhyCallEmitResult::Emitted
                               : ResultWhyCallEmitResult::Error;
}

} // namespace primec::ir_lowerer
