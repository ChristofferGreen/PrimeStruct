#include "flow/IrLowererTryResultInfo.h"
#include "collections/IrLowererCollectionTypeNames.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "statements/IrLowererReturnShapes.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"
#include "structs/IrLowererStructInitializerCallee.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/SourceLocationMapper.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <limits>

namespace primec::ir_lowerer {

namespace {

class TryResultResolver : public TryContext {
public:
  TryResultResolver(const TryContext &context, ResultExprInfo &resultInfoIn)
      : TryContext(context), resultInfo(resultInfoIn) {
  }

  auto resolveSemanticTryProductTypeText(const std::string &typeText, SymbolId typeTextId) {
    const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
    if (semanticTargets.semanticProgram != nullptr && typeTextId != InvalidSymbolId) {
      std::string resolvedTypeText = std::string(
          semanticProgramResolveCallTargetString(*semanticTargets.semanticProgram, typeTextId));
      if (!resolvedTypeText.empty()) {
        return trimTemplateTypeText(resolvedTypeText);
      }
    }
    return trimTemplateTypeText(typeText);
  }
  auto applySemanticTryValueType(const std::string &valueTypeText, ResultExprInfo &resultInfoOut) {
    const std::string trimmedValueType = trimTemplateTypeText(valueTypeText);
    if (trimmedValueType.empty()) {
      return false;
    }
    resultInfoOut.valueCollectionKind = LocalInfo::Kind::Value;
    resultInfoOut.valueKind = LocalInfo::ValueKind::Unknown;
    resultInfoOut.valueMapKeyKind = LocalInfo::ValueKind::Unknown;
    resultInfoOut.valueIsFileHandle = false;
    resultInfoOut.valueStructType.clear();
    if (ir_lowerer::resolveSupportedResultCollectionType(trimmedValueType,
                                                         resultInfoOut.valueCollectionKind,
                                                         resultInfoOut.valueKind,
                                                         &resultInfoOut.valueMapKeyKind)) {
      return true;
    }
    std::string baseType;
    std::string typeArgs;
    if (splitTemplateTypeName(trimmedValueType, baseType, typeArgs) &&
        normalizeCollectionBindingTypeName(baseType) == "File") {
      resultInfoOut.valueKind = LocalInfo::ValueKind::Int64;
      resultInfoOut.valueIsFileHandle = true;
      return true;
    }
    if (trimmedValueType == "ContainerError" ||
        trimmedValueType == collection_helpers::kCanonicalContainerErrorType) {
      resultInfoOut.valueStructType = collection_helpers::kCanonicalContainerErrorType;
      return true;
    }
    if (trimmedValueType == "ImageError" || trimmedValueType == "/std/image/ImageError") {
      resultInfoOut.valueStructType = "/std/image/ImageError";
      return true;
    }
    if (trimmedValueType == "GfxError" || trimmedValueType == "/std/gfx/GfxError" ||
        trimmedValueType == "/std/gfx/experimental/GfxError") {
      resultInfoOut.valueStructType = trimmedValueType == "/std/gfx/experimental/GfxError"
                                          ? "/std/gfx/experimental/GfxError"
                                          : "/std/gfx/GfxError";
      return true;
    }
    resultInfoOut.valueKind = valueKindFromTypeName(trimmedValueType);
    if (resultInfoOut.valueKind != LocalInfo::ValueKind::Unknown) {
      return true;
    }
    std::string resolvedStructPath;
    if (resolveStructTypeName(trimmedValueType, expr.namespacePrefix(), resolvedStructPath)) {
      resultInfoOut.valueStructType = std::move(resolvedStructPath);
      return true;
    }
    resultInfoOut.valueStructType = trimmedValueType;
    if (!resultInfoOut.valueStructType.empty() && resultInfoOut.valueStructType.front() != '/') {
      resultInfoOut.valueStructType.insert(resultInfoOut.valueStructType.begin(), '/');
    }
    return true;
  }
  auto applySemanticOperandResultType(const Expr &operandExpr, ResultExprInfo &resultInfoOut) {
    if (!callResolutionAdapters.semanticProductTargets.hasSemanticProduct ||
        operandExpr.semanticNodeId == 0) {
      return false;
    }
    const auto *queryFact = findSemanticProductQueryFactBySemanticId(
        callResolutionAdapters.semanticProductTargets.semanticIndex, operandExpr);
    if (queryFact == nullptr || !queryFact->hasResultType) {
      return false;
    }
    resultInfoOut.isResult = true;
    resultInfoOut.hasValue = queryFact->resultTypeHasValue;
    resultInfoOut.errorType =
        resolveSemanticTryProductTypeText(queryFact->resultErrorType, queryFact->resultErrorTypeId);
    if (!resultInfoOut.hasValue) {
      return true;
    }
    return applySemanticTryValueType(
        resolveSemanticTryProductTypeText(queryFact->resultValueType, queryFact->resultValueTypeId),
        resultInfoOut);
  }
  auto resolveLambdaReturnedValueExpr(const Expr &lambdaExpr, const Expr *&valueExprOut) {
    valueExprOut = nullptr;
    if (!lambdaExpr.isLambda) {
      return false;
    }
    for (size_t i = 0; i < lambdaExpr.bodyArguments().size(); ++i) {
      const Expr &bodyExpr = lambdaExpr.bodyArguments()[i];
      const bool isLast = (i + 1 == lambdaExpr.bodyArguments().size());
      if (bodyExpr.isBinding || !isLast) {
        continue;
      }
      if (isSimpleCallName(bodyExpr, "return")) {
        if (bodyExpr.args().size() != 1) {
          return false;
        }
        valueExprOut = &bodyExpr.args().front();
        return true;
      }
      valueExprOut = &bodyExpr;
      return true;
    }
    return false;
  }
  auto applyBuiltinCombinatorStructFallback(const Expr &operandExpr,
                                            ResultExprInfo &resultInfoOut) {
    if (operandExpr.kind() != Expr::Kind::Call) {
      return false;
    }
    const Expr *candidateValueExpr = nullptr;
    if ((operandExpr.name() == "map" && operandExpr.args().size() == 3) ||
        (operandExpr.name() == "and_then" && operandExpr.args().size() == 3)) {
      if (!resolveLambdaReturnedValueExpr(operandExpr.args()[2], candidateValueExpr)) {
        return false;
      }
    } else if (operandExpr.name() == "map2" && operandExpr.args().size() == 4) {
      if (!resolveLambdaReturnedValueExpr(operandExpr.args()[3], candidateValueExpr)) {
        return false;
      }
    } else {
      return false;
    }
    if (candidateValueExpr == nullptr) {
      return false;
    }
    const auto isResultOkCall = [&](const Expr &candidateExpr) {
      return candidateExpr.kind() == Expr::Kind::Call && candidateExpr.name() == "ok" &&
             candidateExpr.args().size() == 2 &&
             candidateExpr.args().front().kind() == Expr::Kind::Name &&
             candidateExpr.args().front().name() == "Result";
    };
    if (operandExpr.name() == "and_then" && isResultOkCall(*candidateValueExpr)) {
      candidateValueExpr = &candidateValueExpr->args()[1];
    }
    if (candidateValueExpr->kind() != Expr::Kind::Call) {
      return false;
    }
    auto resolveScopedCallPath = [](const Expr &candidateExpr) {
      if (!candidateExpr.name().empty() && candidateExpr.name().front() == '/') {
        return candidateExpr.name();
      }
      if (candidateExpr.namespacePrefix().empty()) {
        return candidateExpr.name();
      }
      std::string scopedPath = candidateExpr.namespacePrefix();
      if (!scopedPath.empty() && scopedPath.front() != '/') {
        scopedPath.insert(scopedPath.begin(), '/');
      }
      if (!candidateExpr.name().empty()) {
        if (!scopedPath.empty() && scopedPath.back() != '/') {
          scopedPath.push_back('/');
        }
        scopedPath += candidateExpr.name();
      }
      return scopedPath;
    };
    std::string valueStructType;
    const Definition *valueDef = resolveDefinitionCall(*candidateValueExpr);
    const std::string candidateValuePath = resolveScopedCallPath(*candidateValueExpr);
    if (valueDef != nullptr && isStructDefinition(*valueDef)) {
      valueStructType = valueDef->fullPath;
    } else if (candidateValuePath == "ContainerError" ||
               candidateValuePath == collection_helpers::kCanonicalContainerErrorType) {
      valueStructType = collection_helpers::kCanonicalContainerErrorType;
    } else if (candidateValuePath == "ImageError" ||
               candidateValuePath == "/std/image/ImageError") {
      valueStructType = "/std/image/ImageError";
    } else if (candidateValuePath == "GfxError" || candidateValuePath == "/std/gfx/GfxError" ||
               candidateValuePath == "/std/gfx/experimental/GfxError") {
      valueStructType = candidateValuePath == "/std/gfx/experimental/GfxError"
                            ? "/std/gfx/experimental/GfxError"
                            : "/std/gfx/GfxError";
    }
    if (valueStructType.empty()) {
      return false;
    }
    resultInfoOut.isResult = true;
    resultInfoOut.hasValue = true;
    resultInfoOut.valueCollectionKind = LocalInfo::Kind::Value;
    resultInfoOut.valueKind = LocalInfo::ValueKind::Unknown;
    resultInfoOut.valueMapKeyKind = LocalInfo::ValueKind::Unknown;
    resultInfoOut.valueIsFileHandle = false;
    resultInfoOut.valueStructType = std::move(valueStructType);
    return true;
  }
  auto applyBuiltinCombinatorValueKindFallback(const Expr &operandExpr,
                                               ResultExprInfo &resultInfoOut) {
    if (operandExpr.kind() != Expr::Kind::Call ||
        resultInfoOut.valueCollectionKind != LocalInfo::Kind::Value ||
        resultInfoOut.valueKind != LocalInfo::ValueKind::Unknown ||
        resultInfoOut.valueMapKeyKind != LocalInfo::ValueKind::Unknown ||
        !resultInfoOut.valueStructType.empty() || resultInfoOut.valueIsFileHandle) {
      return false;
    }
    const Expr *candidateValueExpr = nullptr;
    if ((operandExpr.name() == "map" && operandExpr.args().size() == 3) ||
        (operandExpr.name() == "and_then" && operandExpr.args().size() == 3)) {
      if (!resolveLambdaReturnedValueExpr(operandExpr.args()[2], candidateValueExpr)) {
        return false;
      }
    } else if (operandExpr.name() == "map2" && operandExpr.args().size() == 4) {
      if (!resolveLambdaReturnedValueExpr(operandExpr.args()[3], candidateValueExpr)) {
        return false;
      }
    } else {
      return false;
    }
    const auto isResultOkCall = [&](const Expr &candidateExpr) {
      return candidateExpr.kind() == Expr::Kind::Call && candidateExpr.name() == "ok" &&
             candidateExpr.args().size() == 2 &&
             candidateExpr.args().front().kind() == Expr::Kind::Name &&
             candidateExpr.args().front().name() == "Result";
    };
    if (operandExpr.name() == "and_then" && candidateValueExpr != nullptr &&
        isResultOkCall(*candidateValueExpr)) {
      candidateValueExpr = &candidateValueExpr->args()[1];
    }
    if (candidateValueExpr == nullptr) {
      return false;
    }
    std::string builtinComparisonName;
    if (!ir_lowerer::getBuiltinComparisonName(*candidateValueExpr, builtinComparisonName)) {
      return false;
    }
    resultInfoOut.isResult = true;
    resultInfoOut.hasValue = true;
    resultInfoOut.valueCollectionKind = LocalInfo::Kind::Value;
    resultInfoOut.valueKind = LocalInfo::ValueKind::Bool;
    resultInfoOut.valueMapKeyKind = LocalInfo::ValueKind::Unknown;
    resultInfoOut.valueIsFileHandle = false;
    resultInfoOut.valueStructType.clear();
    return true;
  }

  auto resolveResultFieldInfo(const Expr &valueExpr, ResultExprInfo &fieldResultOut) {
    fieldResultOut = ResultExprInfo{};
    if (!(valueExpr.kind() == Expr::Kind::Call && valueExpr.isFieldAccess &&
          valueExpr.args().size() == 1)) {
      return false;
    }

    const std::string receiverStructPath = inferStructExprPath(valueExpr.args().front(), localsIn);
    if (receiverStructPath.empty()) {
      return false;
    }

    LayoutFieldBinding fieldBinding;
    if (!ir_lowerer::resolveStructLayoutFieldBinding(
            receiverStructPath, valueExpr.name(), structFieldInfoByName, defMap, fieldBinding) ||
        normalizeCollectionBindingTypeName(fieldBinding.typeName) != "Result") {
      return false;
    }

    std::vector<std::string> resultArgs;
    if (fieldBinding.typeTemplateArg.empty() ||
        !splitTemplateArgs(fieldBinding.typeTemplateArg, resultArgs) ||
        (resultArgs.size() != 1 && resultArgs.size() != 2)) {
      return false;
    }

    fieldResultOut.isResult = true;
    fieldResultOut.hasValue = (resultArgs.size() == 2);
    fieldResultOut.errorType = trimTemplateTypeText(resultArgs.back());
    if (!fieldResultOut.hasValue) {
      return true;
    }

    const std::string valueTypeText = trimTemplateTypeText(resultArgs.front());
    fieldResultOut.valueCollectionKind = LocalInfo::Kind::Value;
    fieldResultOut.valueKind = LocalInfo::ValueKind::Unknown;
    fieldResultOut.valueMapKeyKind = LocalInfo::ValueKind::Unknown;
    if (!ir_lowerer::resolveSupportedResultCollectionType(valueTypeText,
                                                          fieldResultOut.valueCollectionKind,
                                                          fieldResultOut.valueKind,
                                                          &fieldResultOut.valueMapKeyKind)) {
      std::string valueStructType;
      if (resolveStructTypeName(valueTypeText, valueExpr.namespacePrefix(), valueStructType)) {
        fieldResultOut.valueStructType = std::move(valueStructType);
      } else {
        fieldResultOut.valueKind = valueKindFromTypeName(valueTypeText);
      }
    }
    return fieldResultOut.valueCollectionKind != LocalInfo::Kind::Value ||
           fieldResultOut.valueKind != LocalInfo::ValueKind::Unknown ||
           !fieldResultOut.valueStructType.empty();
  }

  auto normalizeSpecializedMapResultInfo(ResultExprInfo &valueResultInfo) {
    if (valueResultInfo.valueCollectionKind != LocalInfo::Kind::Value ||
        valueResultInfo.valueKind != LocalInfo::ValueKind::Unknown ||
        valueResultInfo.valueStructType.empty()) {
      return;
    }
    auto resolveSpecializedVectorElementKind = [&](const std::string &typeText,
                                                   LocalInfo::ValueKind &elemKindOut) {
      elemKindOut = LocalInfo::ValueKind::Unknown;
      std::string normalized = trimTemplateTypeText(typeText);
      if (!normalized.empty() && normalized.front() != '/') {
        normalized.insert(normalized.begin(), '/');
      }
      if (!matchesGeneratedSpecializedCollectionType(normalized, "vector", "Vector")) {
        return false;
      }
      Expr syntheticExpr;
      syntheticExpr.setKind(Expr::Kind::Call);
      syntheticExpr.setName(normalized);
      const Definition *structDef = resolveDefinitionCall(syntheticExpr);
      if (structDef == nullptr || !isStructDefinition(*structDef)) {
        return false;
      }
      for (const auto &fieldExpr : structDef->statements) {
        if (!fieldExpr.isBinding || fieldExpr.name() != "data") {
          continue;
        }
        for (const auto &transform : fieldExpr.transforms()) {
          if (transform.name == "effects" || transform.name == "capabilities" ||
              isLayoutQualifierName(transform.name) || !transform.arguments.empty()) {
            continue;
          }
          if (normalizeCollectionBindingTypeName(transform.name) != "Pointer" ||
              transform.templateArgs.size() != 1) {
            break;
          }
          std::string elementType = trimTemplateTypeText(transform.templateArgs.front());
          if (!extractTopLevelUninitializedTypeText(elementType, elementType)) {
            break;
          }
          elemKindOut = valueKindFromTypeName(elementType);
          return elemKindOut != LocalInfo::ValueKind::Unknown;
        }
      }
      return false;
    };
    auto resolveSpecializedMapTypeKinds = [&](const std::string &typeText,
                                              LocalInfo::ValueKind &keyKindOut,
                                              LocalInfo::ValueKind &valueKindOut) {
      keyKindOut = LocalInfo::ValueKind::Unknown;
      valueKindOut = LocalInfo::ValueKind::Unknown;
      std::string normalized = trimTemplateTypeText(typeText);
      if (!normalized.empty() && normalized.front() != '/') {
        normalized.insert(normalized.begin(), '/');
      }
      if (normalized.rfind(keyValueStorageStructRootPath() + "__", 0) != 0) {
        return false;
      }
      Expr syntheticExpr;
      syntheticExpr.setKind(Expr::Kind::Call);
      syntheticExpr.setName(normalized);
      const Definition *structDef = resolveDefinitionCall(syntheticExpr);
      if (structDef == nullptr || !isStructDefinition(*structDef)) {
        return false;
      }
      for (const auto &fieldExpr : structDef->statements) {
        if (!fieldExpr.isBinding) {
          continue;
        }
        for (const auto &transform : fieldExpr.transforms()) {
          if (transform.name == "effects" || transform.name == "capabilities" ||
              isLayoutQualifierName(transform.name) || !transform.arguments.empty()) {
            continue;
          }
          const std::string rawTypeName = transform.name;
          if (normalizeCollectionBindingTypeName(rawTypeName) != "vector") {
            break;
          }
          LocalInfo::ValueKind fieldKind = LocalInfo::ValueKind::Unknown;
          if (transform.templateArgs.size() == 1) {
            fieldKind = valueKindFromTypeName(trimTemplateTypeText(transform.templateArgs.front()));
          } else if (!resolveSpecializedVectorElementKind(rawTypeName, fieldKind)) {
            break;
          }
          if (fieldKind == LocalInfo::ValueKind::Unknown) {
            break;
          }
          if (fieldExpr.name() == "keys") {
            keyKindOut = fieldKind;
          } else if (fieldExpr.name() == "payloads") {
            valueKindOut = fieldKind;
          }
          break;
        }
      }
      return keyKindOut != LocalInfo::ValueKind::Unknown &&
             valueKindOut != LocalInfo::ValueKind::Unknown;
    };
    LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
    LocalInfo::ValueKind payloadKind = LocalInfo::ValueKind::Unknown;
    if (!resolveSpecializedMapTypeKinds(valueResultInfo.valueStructType, keyKind, payloadKind)) {
      return;
    }
    valueResultInfo.valueCollectionKind = LocalInfo::Kind::Value;
    valueResultInfo.valueMapKeyKind = keyKind;
    valueResultInfo.valueKind = payloadKind;
    valueResultInfo.valueStructType.clear();
  }

  bool run() {
    if (callResolutionAdapters.semanticProductTargets.hasSemanticProduct &&
        expr.semanticNodeId != 0) {
      const auto *tryFact = findSemanticProductTryFactBySemanticId(
          callResolutionAdapters.semanticProductTargets.semanticIndex, expr);
      if (tryFact != nullptr) {
        resultInfo.isResult = true;
        resultInfo.hasValue = true;
        resultInfo.errorType =
            resolveSemanticTryProductTypeText(tryFact->errorType, tryFact->errorTypeId);
        if (!applySemanticTryValueType(
                resolveSemanticTryProductTypeText(tryFact->valueType, tryFact->valueTypeId),
                resultInfo)) {
          semanticTryFactError = "incomplete semantic-product try fact: try";
          resultInfo = ResultExprInfo{};
        }
      } else {
        semanticTryFactError = "missing semantic-product try fact: try";
      }
    }
    if (((!resultInfo.isResult &&
          !ir_lowerer::resolveResultExprInfoFromLocals(
              expr.args().front(),
              localsIn,
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return resolveMethodCallDefinition(callExpr, callLocals);
              },
              [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
              [&](const std::string &definitionPath, ReturnInfo &returnInfoOut) {
                return getReturnInfo && getReturnInfo(definitionPath, returnInfoOut);
              },
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return inferExprKind(valueExpr, valueLocals);
              },
              resultInfo,
              callResolutionAdapters.semanticProgram,
              &callResolutionAdapters.semanticProductTargets.semanticIndex,
              &error)) ||
         !resultInfo.isResult) &&
        !resolveResultFieldInfo(expr.args().front(), resultInfo)) {
      if (error.empty()) {
        error =
            !semanticTryFactError.empty() ? semanticTryFactError : "try requires Result argument";
      }
      return false;
    }
    if (resultInfo.isResult && resultInfo.hasValue &&
        resultInfo.valueCollectionKind == LocalInfo::Kind::Value &&
        resultInfo.valueMapKeyKind == LocalInfo::ValueKind::Unknown &&
        resultInfo.valueStructType.empty() && !resultInfo.valueIsFileHandle) {
      (void)applySemanticOperandResultType(expr.args().front(), resultInfo);
      if (resultInfo.valueStructType.empty()) {
        (void)applyBuiltinCombinatorStructFallback(expr.args().front(), resultInfo);
      }
      (void)applyBuiltinCombinatorValueKindFallback(expr.args().front(), resultInfo);
    }
    normalizeSpecializedMapResultInfo(resultInfo);
    return true;
  }

private:
  ResultExprInfo &resultInfo;
  std::string semanticTryFactError;
};

} // namespace

bool resolveTryOperandResultInfo(const TryContext &context, ResultExprInfo &resultInfo) {
  TryResultResolver resolver(context, resultInfo);
  return resolver.run();
}

} // namespace primec::ir_lowerer
