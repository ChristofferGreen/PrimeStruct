#include "HirLowererInternal.h"

#include "primec/support/CallNames.h"
#include "primec/support/TypeText.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace primec::hir_detail {
namespace {

bool isEmptyBlockEnvelopeArg(const Expr &arg) {
  if (arg.kind() != Expr::Kind::Call || arg.isBinding || arg.isMethodCall) {
    return false;
  }
  if (!arg.args().empty() || !arg.templateArgs().empty()) {
    return false;
  }
  for (const auto &argName : arg.argNames()) {
    if (argName.has_value()) {
      return false;
    }
  }
  const bool isBlockName = arg.name().empty() || isSingleSegmentName(arg.name(), call_names::Block);
  return isBlockName && arg.hasBodyArguments && arg.bodyArguments().empty();
}

std::optional<uint32_t> extractSumUnitVariantIndex(const HirLowerContext &ctx,
                                                    const HirStruct &sumStruct,
                                                    const Expr &arg) {
  const std::string sumPath(ctx.module.resolveSymbol(sumStruct.fullPathId));
  const auto mapIt = ctx.sumVariantIndexByPathAndName.find(sumPath);
  if (mapIt == ctx.sumVariantIndexByPathAndName.end()) {
    return std::nullopt;
  }

  const Expr *nameNode = nullptr;
  if (arg.kind() == Expr::Kind::Name) {
    nameNode = &arg;
  } else if (arg.kind() == Expr::Kind::Call && !arg.isBinding && !arg.isMethodCall &&
             (arg.name().empty() || isSingleSegmentName(arg.name(), call_names::Block)) &&
             arg.args().empty() && arg.templateArgs().empty() && arg.hasBodyArguments &&
             arg.bodyArguments().size() == 1 &&
             arg.bodyArguments().front().kind() == Expr::Kind::Name) {
    nameNode = &arg.bodyArguments().front();
  }
  if (nameNode == nullptr) {
    return std::nullopt;
  }

  const auto varIt = mapIt->second.find(nameNode->name());
  if (varIt == mapIt->second.end() || varIt->second >= sumStruct.sumVariants.size()) {
    return std::nullopt;
  }
  if (sumStruct.sumVariants[varIt->second].hasPayload) {
    return std::nullopt;
  }
  return varIt->second;
}

std::optional<uint32_t> findPayloadVariantFromTransforms(const HirLowerContext &ctx,
                                                         const HirStruct &sumStruct,
                                                         const Expr &arg) {
  const std::string sumPath(ctx.module.resolveSymbol(sumStruct.fullPathId));
  const auto mapIt = ctx.sumVariantIndexByPathAndName.find(sumPath);
  if (mapIt == ctx.sumVariantIndexByPathAndName.end()) {
    return std::nullopt;
  }
  std::optional<uint32_t> matched;
  for (const Transform &t : arg.transforms()) {
    if (!t.arguments.empty()) {
      continue;
    }
    const auto varIt = mapIt->second.find(t.name);
    if (varIt == mapIt->second.end() || varIt->second >= sumStruct.sumVariants.size()) {
      continue;
    }
    if (!sumStruct.sumVariants[varIt->second].hasPayload) {
      continue;
    }
    if (matched.has_value()) {
      return std::nullopt;
    }
    matched = varIt->second;
  }
  return matched;
}

std::optional<uint32_t> findUniquePayloadVariantByType(HirLowerContext &ctx,
                                                       const HirStruct &sumStruct,
                                                       TypeId payloadTypeId) {
  if (payloadTypeId == InvalidTypeId) {
    return std::nullopt;
  }
  const TypeId cleanArgType = unwrapTypeForFieldOrDeref(ctx, payloadTypeId, false);
  std::optional<uint32_t> matched;
  for (const HirSumVariant &variant : sumStruct.sumVariants) {
    if (!variant.hasPayload) {
      continue;
    }
    const TypeId cleanVariantType = unwrapTypeForFieldOrDeref(ctx, variant.payloadTypeId, false);
    if (variant.payloadTypeId == payloadTypeId || cleanVariantType == cleanArgType) {
      if (matched.has_value()) {
        return std::nullopt;
      }
      matched = variant.variantIndex;
    }
  }
  return matched;
}

std::string resolveResultHelperLeafName(const Expr &callExpr) {
  if (!callExpr.resolvedCallPath().empty()) {
    std::string_view p = callExpr.resolvedCallPath();
    const size_t slash = p.find_last_of('/');
    return std::string(slash == std::string_view::npos ? p : p.substr(slash + 1));
  }
  return callExpr.name();
}

TypeId unwrapReferenceTypeId(const HirLowerContext &ctx, TypeId id) {
  if (id == InvalidTypeId) {
    return InvalidTypeId;
  }
  const CanonicalType *ct = ctx.module.resolveType(id);
  if (ct != nullptr && ct->kind == TypeKind::Reference && !ct->typeArgs.empty()) {
    return ct->typeArgs.front();
  }
  return id;
}

bool wrapperMatchesTemplateStruct(const HirLowerContext &ctx,
                                  const CanonicalType &wrapperType,
                                  const HirStruct &st) {
  const std::string_view wrapperBase = ctx.module.resolveSymbol(wrapperType.baseNameId);
  const std::string_view structLeaf = ctx.module.resolveSymbol(st.nameId);
  const std::string_view templateOrigin = ctx.module.resolveSymbol(st.templateOriginPathId);
  auto leafOf = [](std::string_view path) -> std::string_view {
    const size_t slash = path.find_last_of('/');
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
  };
  std::string_view cleanStruct = leafOf(templateOrigin.empty() ? structLeaf : templateOrigin);
  if (const size_t tpos = cleanStruct.find("__t"); tpos != std::string_view::npos) {
    cleanStruct = cleanStruct.substr(0, tpos);
  }
  if (wrapperBase == "vector") {
    return cleanStruct == "Vector" || cleanStruct == "vector";
  }
  if (wrapperBase == "map" || wrapperBase == "Map") {
    return cleanStruct == "Map" || cleanStruct == "map";
  }
  return wrapperBase == cleanStruct;
}

bool typesMatchStructAndTemplateWrapper(const HirLowerContext &ctx,
                                        TypeId argTypeId,
                                        TypeId paramTypeId) {
  if (argTypeId == InvalidTypeId || paramTypeId == InvalidTypeId) {
    return false;
  }
  const TypeId unwrappedArg = unwrapReferenceTypeId(ctx, argTypeId);
  const TypeId unwrappedParam = unwrapReferenceTypeId(ctx, paramTypeId);
  if (unwrappedArg == unwrappedParam) {
    return true;
  }
  const CanonicalType *argCt = ctx.module.resolveType(unwrappedArg);
  const std::string paramStructPath = extractStructPathFromTypeId(ctx, unwrappedParam);
  if (argCt == nullptr || paramStructPath.empty() || argCt->typeArgs.empty()) {
    return false;
  }
  if (argCt->kind != TypeKind::Struct && argCt->kind != TypeKind::Named) {
    return false;
  }
  if (argCt->kind == TypeKind::Named) {
    const std::string_view wrapperBase = ctx.module.resolveSymbol(argCt->baseNameId);
    if (wrapperBase == "vector" || wrapperBase == "array" || wrapperBase == "args") {
      return false;
    }
  }
  const auto stIt = ctx.structDefIdByPath.find(paramStructPath);
  if (stIt == ctx.structDefIdByPath.end()) {
    return false;
  }
  const HirStruct *st = ctx.module.findStruct(stIt->second);
  if (st == nullptr || st->specializationTypeArgs.empty()) {
    return false;
  }
  return wrapperMatchesTemplateStruct(ctx, *argCt, *st) &&
         st->specializationTypeArgs == argCt->typeArgs;
}

bool areTypesCompatibleForOverload(const HirLowerContext &ctx,
                                   const HirExpr *argExpr,
                                   TypeId paramTypeId) {
  if (argExpr == nullptr || argExpr->typeId == InvalidTypeId || paramTypeId == InvalidTypeId) {
    return true;
  }
  const TypeId unwrappedArg = unwrapReferenceTypeId(ctx, argExpr->typeId);
  const TypeId unwrappedParam = unwrapReferenceTypeId(ctx, paramTypeId);
  if (unwrappedArg == unwrappedParam ||
      typesMatchStructAndTemplateWrapper(ctx, argExpr->typeId, paramTypeId)) {
    return true;
  }
  const CanonicalType *argCt = ctx.module.resolveType(unwrappedArg);
  const CanonicalType *paramCt = ctx.module.resolveType(unwrappedParam);
  if (argCt == nullptr || paramCt == nullptr) {
    return false;
  }
  auto isIntegerKind = [](TypeKind k) {
    return k == TypeKind::I32 || k == TypeKind::I64 || k == TypeKind::U64 || k == TypeKind::U8 ||
           k == TypeKind::I8 || k == TypeKind::I16 || k == TypeKind::U16 || k == TypeKind::U32 ||
           k == TypeKind::Integer;
  };
  auto isFloatKind = [](TypeKind k) {
    return k == TypeKind::F32 || k == TypeKind::F64 || k == TypeKind::Decimal;
  };
  if (std::holds_alternative<HirIntLiteralExpr>(argExpr->payload)) {
    const auto &lit = std::get<HirIntLiteralExpr>(argExpr->payload);
    if (lit.hasImplicitSuffix && (isIntegerKind(paramCt->kind) || isFloatKind(paramCt->kind))) {
      return true;
    }
  }
  if ((isIntegerKind(argCt->kind) && isIntegerKind(paramCt->kind)) ||
      (isFloatKind(argCt->kind) && isFloatKind(paramCt->kind))) {
    return true;
  }
  if (argCt->kind == TypeKind::Pointer && paramCt->kind == TypeKind::Pointer &&
      !argCt->typeArgs.empty() && !paramCt->typeArgs.empty()) {
    return argCt->typeArgs.front() == paramCt->typeArgs.front();
  }
  if (argCt->kind == TypeKind::Struct || paramCt->kind == TypeKind::Struct ||
      !extractStructPathFromTypeId(ctx, unwrappedArg).empty() ||
      !extractStructPathFromTypeId(ctx, unwrappedParam).empty()) {
    return false;
  }
  return argCt->kind == paramCt->kind && argCt->baseNameId == paramCt->baseNameId &&
         argCt->typeArgs == paramCt->typeArgs;
}

} // namespace

DefId matchFunctionCandidate(const HirLowerContext &ctx,
                             const Expr &expr,
                             const std::string &path,
                             const std::vector<TypeId> &explicitTypeArgs,
                             const std::vector<HirExprId> &argIds,
                             TypeId expectedReturnTypeId) {
  if (const auto exact = ctx.functionDefIdByPath.find(path);
      exact != ctx.functionDefIdByPath.end()) {
    return exact->second;
  }
  const auto ovIt = ctx.overloadCandidatesByBase.find(path);
  if (ovIt == ctx.overloadCandidatesByBase.end()) {
    return InvalidDefId;
  }

  DefId bestDefId = InvalidDefId;
  int bestScore = -1000000;
  for (const std::string &candidatePath : ovIt->second) {
    const auto defIt = ctx.astDefByPath.find(candidatePath);
    const auto idIt = ctx.functionDefIdByPath.find(candidatePath);
    if (defIt == ctx.astDefByPath.end() || defIt->second == nullptr ||
        idIt == ctx.functionDefIdByPath.end()) {
      continue;
    }
    const DefId candidateId = idIt->second;
    const HirFunction *fn = ctx.module.findFunction(candidateId);
    if (fn == nullptr) {
      continue;
    }

    int score = 0;
    const size_t paramCount = defIt->second->parameters.size();
    const bool exactArity = (paramCount == argIds.size());
    const bool methodArity = (expr.isMethodCall && paramCount + 1 == argIds.size());
    if (exactArity) {
      score += 80;
    } else if (methodArity) {
      score += 75;
    } else if (argIds.size() <= paramCount) {
      score += 10;
    } else {
      continue;
    }

    if (!explicitTypeArgs.empty() && !fn->specializationTypeArgs.empty()) {
      if (fn->specializationTypeArgs == explicitTypeArgs) {
        score += 400;
      } else {
        continue;
      }
    }

    if (expectedReturnTypeId != InvalidTypeId && fn->returnTypeId != InvalidTypeId) {
      if (fn->returnTypeId == expectedReturnTypeId) {
        score += 200;
      } else if (unwrapReferenceTypeId(ctx, fn->returnTypeId) ==
                 unwrapReferenceTypeId(ctx, expectedReturnTypeId)) {
        score += 150;
      } else {
        score -= 100;
      }
    }

    if (const auto paramIt = ctx.functionParamTypeIdsByDefId.find(candidateId);
        paramIt != ctx.functionParamTypeIdsByDefId.end()) {
      const std::vector<TypeId> &paramTypes = paramIt->second;
      const size_t argOffset = methodArity ? 1 : 0;
      if (methodArity && !argIds.empty() && fn->ownerStructDefId != InvalidDefId) {
        if (const HirExpr *recv = ctx.getExpr(argIds.front())) {
          const std::string recvPath = extractStructPathFromTypeId(ctx, recv->typeId);
          if (const auto recvDefIt = ctx.structDefIdByPath.find(recvPath);
              recvDefIt != ctx.structDefIdByPath.end() &&
              recvDefIt->second == fn->ownerStructDefId) {
            score += 80;
          }
        }
      }
      const size_t availArgs = argIds.size() > argOffset ? (argIds.size() - argOffset) : 0;
      const size_t compared = std::min(paramTypes.size(), availArgs);
      bool compatible = true;
      for (size_t k = 0; k < compared; ++k) {
        const HirExpr *argExpr = ctx.getExpr(argIds[k + argOffset]);
        if (argExpr == nullptr) {
          continue;
        }
        if (argExpr->typeId == paramTypes[k]) {
          score += 100;
        } else if (unwrapReferenceTypeId(ctx, argExpr->typeId) ==
                   unwrapReferenceTypeId(ctx, paramTypes[k])) {
          score += 70;
        } else if (typesMatchStructAndTemplateWrapper(ctx, argExpr->typeId, paramTypes[k])) {
          score += 90;
        } else if (areTypesCompatibleForOverload(ctx, argExpr, paramTypes[k])) {
          score -= 20;
        } else {
          compatible = false;
          break;
        }
      }
      if (!compatible) {
        continue;
      }
    }

    if (bestDefId == InvalidDefId || score > bestScore) {
      bestScore = score;
      bestDefId = candidateId;
    }
  }
  return bestDefId;
}

const HirStruct *tryResolveSumTargetForExpr(HirLowerContext &ctx, const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.isFieldAccess || expr.isLambda) {
    return nullptr;
  }
  const std::string resolvedPath = resolveCallTargetPathFromFacts(ctx, expr, {});
  if (!resolvedPath.empty()) {
    if (const auto stIt = ctx.structDefIdByPath.find(resolvedPath);
        stIt != ctx.structDefIdByPath.end() &&
        ctx.functionDefIdByPath.count(resolvedPath) == 0) {
      const HirStruct *st = ctx.module.findStruct(stIt->second);
      if (st != nullptr && st->category == HirStructCategory::Sum) {
        return st;
      }
    }
  }
  if (expr.isBraceConstructor) {
    const TypeId expectedType = findExpectedExprTypeIdFromFacts(ctx, expr);
    const std::string expectedPath = extractStructPathFromTypeId(ctx, expectedType);
    if (!expectedPath.empty()) {
      if (const auto stIt = ctx.structDefIdByPath.find(expectedPath);
          stIt != ctx.structDefIdByPath.end()) {
        const HirStruct *st = ctx.module.findStruct(stIt->second);
        if (st != nullptr && st->category == HirStructCategory::Sum) {
          return st;
        }
      }
    }
  }
  return nullptr;
}

bool tryLowerSumInitializerForBinding(HirLowerContext &ctx,
                                      TypeId targetTypeId,
                                      const Expr &initExpr,
                                      HirExprId &exprIdOut,
                                      bool &handledOut) {
  handledOut = false;
  exprIdOut = InvalidHirExprId;
  const std::string targetPath = extractStructPathFromTypeId(ctx, targetTypeId);
  if (targetPath.empty()) {
    return true;
  }
  const auto stIt = ctx.structDefIdByPath.find(targetPath);
  if (stIt == ctx.structDefIdByPath.end()) {
    return true;
  }
  const HirStruct *sumStruct = ctx.module.findStruct(stIt->second);
  if (sumStruct == nullptr || sumStruct->category != HirStructCategory::Sum) {
    return true;
  }

  std::optional<uint32_t> variantIndex;
  if (isEmptyBlockEnvelopeArg(initExpr)) {
    if (!sumStruct->sumVariants.empty() && !sumStruct->sumVariants.front().hasPayload) {
      variantIndex = 0;
    }
  } else {
    variantIndex = extractSumUnitVariantIndex(ctx, *sumStruct, initExpr);
  }
  if (!variantIndex.has_value()) {
    return true;
  }

  HirExpr hir;
  hir.typeId = (sumStruct->selfTypeId != InvalidTypeId) ? sumStruct->selfTypeId : targetTypeId;
  hir.span = {initExpr.sourceLine, initExpr.sourceColumn};
  hir.semanticNodeId = initExpr.semanticNodeId;
  hir.payload = HirConstructExpr{
      .structDefId = sumStruct->id,
      .structPathId = sumStruct->fullPathId,
      .sumVariantIndex = variantIndex,
  };
  exprIdOut = ctx.addExpr(std::move(hir));
  handledOut = true;
  return true;
}

bool lowerSumConstructExpr(HirLowerContext &ctx,
                           const Expr &expr,
                           const HirStruct &sumStruct,
                           HirExprId &exprIdOut) {
  const std::string sumPath(ctx.module.resolveSymbol(sumStruct.fullPathId));
  std::optional<uint32_t> selectedVariant;
  std::vector<HirExprId> argIds;
  std::vector<SymbolId> argNameIds;

  const bool singleEmptyBlock =
      expr.args().size() == 1 &&
      (expr.argNames().empty() || !expr.argNames().front().has_value()) &&
      isEmptyBlockEnvelopeArg(expr.args().front());

  if (expr.args().empty() || singleEmptyBlock) {
    if (!sumStruct.sumVariants.empty() && !sumStruct.sumVariants.front().hasPayload) {
      selectedVariant = 0;
    }
  } else if (expr.args().size() == 1 &&
             (expr.argNames().empty() || !expr.argNames().front().has_value())) {
    if (const auto unitIdx = extractSumUnitVariantIndex(ctx, sumStruct, expr.args().front());
        unitIdx.has_value()) {
      selectedVariant = unitIdx;
    } else {
      HirExprId argId = InvalidHirExprId;
      if (!lowerExprToHir(ctx, expr.args().front(), argId)) {
        return false;
      }
      argIds.push_back(argId);
      argNameIds.push_back(InvalidSymbolId);
      selectedVariant = findPayloadVariantFromTransforms(ctx, sumStruct, expr.args().front());
      if (!selectedVariant.has_value()) {
        if (const HirExpr *argExpr = ctx.getExpr(argId)) {
          selectedVariant = findUniquePayloadVariantByType(ctx, sumStruct, argExpr->typeId);
        }
      }
    }
  } else if (expr.args().size() == 1 && !expr.argNames().empty() &&
             expr.argNames().front().has_value()) {
    const std::string &varName = *expr.argNames().front();
    if (const auto mapIt = ctx.sumVariantIndexByPathAndName.find(sumPath);
        mapIt != ctx.sumVariantIndexByPathAndName.end()) {
      if (const auto varIt = mapIt->second.find(varName);
          varIt != mapIt->second.end() && varIt->second < sumStruct.sumVariants.size()) {
        selectedVariant = varIt->second;
      }
    }
    const bool expectUnit =
        selectedVariant.has_value() && !sumStruct.sumVariants[*selectedVariant].hasPayload &&
        isEmptyBlockEnvelopeArg(expr.args().front());
    if (!expectUnit) {
      HirExprId argId = InvalidHirExprId;
      if (!lowerExprToHir(ctx, expr.args().front(), argId)) {
        return false;
      }
      argIds.push_back(argId);
      argNameIds.push_back(ctx.intern(varName));
    }
  } else {
    argIds.reserve(expr.args().size());
    argNameIds.reserve(expr.argNames().size());
    for (const Expr &arg : expr.args()) {
      HirExprId argId = InvalidHirExprId;
      if (!lowerExprToHir(ctx, arg, argId)) {
        return false;
      }
      argIds.push_back(argId);
    }
    for (const auto &argName : expr.argNames()) {
      argNameIds.push_back(argName.has_value() ? ctx.intern(*argName) : InvalidSymbolId);
    }
  }

  std::vector<HirStmtId> bodyStmts;
  if (!expr.bodyArguments().empty()) {
    if (!lowerBlockStmtsToHir(ctx, expr.bodyArguments(), bodyStmts, true)) {
      return false;
    }
  }

  HirExpr hir;
  hir.typeId = sumStruct.selfTypeId != InvalidTypeId
                   ? sumStruct.selfTypeId
                   : internResolvedTypeText(ctx, sumPath, ctx.currentNamespacePrefix);
  hir.span = {expr.sourceLine, expr.sourceColumn};
  hir.semanticNodeId = expr.semanticNodeId;
  hir.payload = HirConstructExpr{
      .structDefId = sumStruct.id,
      .structPathId = sumStruct.fullPathId,
      .sumVariantIndex = selectedVariant,
      .args = std::move(argIds),
      .argNames = std::move(argNameIds),
      .bodyStmts = std::move(bodyStmts),
      .hasBodyArguments = expr.hasBodyArguments,
  };
  exprIdOut = ctx.addExpr(std::move(hir));
  return true;
}

void extractResultLambdaExpectedParamTypes(const HirLowerContext &ctx,
                                           const Expr &callExpr,
                                           const std::vector<HirExprId> &precedingArgIds,
                                           std::vector<TypeId> &paramTypesOut) {
  paramTypesOut.clear();
  if (callExpr.kind() != Expr::Kind::Call || callExpr.isBinding) {
    return;
  }
  const std::string leaf = resolveResultHelperLeafName(callExpr);
  if (leaf != "map" && leaf != "and_then" && leaf != "map2") {
    return;
  }
  const bool isMap2 = (leaf == "map2");
  const size_t minNeeded = isMap2 ? 2 : 1;
  if (precedingArgIds.size() < minNeeded) {
    return;
  }

  if (!isMap2) {
    const HirExpr *srcExpr = ctx.getExpr(precedingArgIds.back());
    if (srcExpr == nullptr) {
      return;
    }
    TypeId valType = InvalidTypeId;
    TypeId errType = InvalidTypeId;
    if (extractResultValueAndErrorTypes(ctx, srcExpr->typeId, valType, errType) &&
        valType != InvalidTypeId) {
      paramTypesOut.push_back(valType);
    }
    return;
  }

  const HirExpr *leftExpr = ctx.getExpr(precedingArgIds[precedingArgIds.size() - 2]);
  const HirExpr *rightExpr = ctx.getExpr(precedingArgIds[precedingArgIds.size() - 1]);
  TypeId leftVal = InvalidTypeId;
  TypeId leftErr = InvalidTypeId;
  TypeId rightVal = InvalidTypeId;
  TypeId rightErr = InvalidTypeId;
  if (leftExpr != nullptr &&
      extractResultValueAndErrorTypes(ctx, leftExpr->typeId, leftVal, leftErr) &&
      rightExpr != nullptr &&
      extractResultValueAndErrorTypes(ctx, rightExpr->typeId, rightVal, rightErr)) {
    paramTypesOut.push_back(leftVal != InvalidTypeId ? leftVal : ctx.builtins.i32Id);
    paramTypesOut.push_back(rightVal != InvalidTypeId ? rightVal : ctx.builtins.i32Id);
  }
}

bool lowerLambdaExpr(HirLowerContext &ctx,
                     const Expr &expr,
                     const std::vector<TypeId> &expectedParamTypes,
                     HirExprId &exprIdOut) {
  ctx.localScope.pushFrame();

  HirLambdaExpr lambdaPayload;
  lambdaPayload.hasBodyArguments = expr.hasBodyArguments;

  for (const std::string &capture : expr.lambdaCaptures()) {
    lambdaPayload.captureNames.push_back(ctx.intern(capture));
  }

  for (const Expr &initCap : expr.lambdaInitCaptures()) {
    HirStmtId initStmtId = InvalidHirStmtId;
    if (!lowerStmtToHir(ctx, initCap, initStmtId)) {
      ctx.localScope.popFrame();
      return false;
    }
    lambdaPayload.initCaptureStmts.push_back(initStmtId);
  }

  std::vector<TypeId> paramTypes;
  paramTypes.reserve(expr.args().size());
  lambdaPayload.paramLocalIds.reserve(expr.args().size());
  for (size_t i = 0; i < expr.args().size(); ++i) {
    const Expr &param = expr.args()[i];
    const std::string paramNs =
        param.namespacePrefix().empty() ? ctx.currentNamespacePrefix : param.namespacePrefix();

    TypeId paramTypeId = tryResolveExplicitOrFactBindingTypeId(ctx, param, paramNs);
    if (paramTypeId == InvalidTypeId && i < expectedParamTypes.size() &&
        expectedParamTypes[i] != InvalidTypeId) {
      paramTypeId = expectedParamTypes[i];
    }
    if (paramTypeId == InvalidTypeId && !param.args().empty()) {
      HirExprId defaultArgId = InvalidHirExprId;
      if (!lowerExprToHir(ctx, param.args().front(), defaultArgId)) {
        ctx.localScope.popFrame();
        return false;
      }
      if (const HirExpr *defaultExpr = ctx.getExpr(defaultArgId);
          defaultExpr != nullptr && defaultExpr->typeId != InvalidTypeId) {
        paramTypeId = defaultExpr->typeId;
      }
    }
    if (paramTypeId == InvalidTypeId) {
      paramTypeId = ctx.builtins.i32Id;
    }

    HirLocalDecl pDecl;
    pDecl.nameId = ctx.intern(param.name());
    pDecl.typeId = paramTypeId;
    pDecl.scopePathId = ctx.intern(ctx.currentScopePath);
    pDecl.isParam = true;
    extractBindingModifiers(param, pDecl);
    pDecl.span = {param.sourceLine, param.sourceColumn};
    pDecl.semanticNodeId = param.semanticNodeId;

    const LocalId lid = ctx.localScope.declare(std::move(pDecl), param.name());
    lambdaPayload.paramLocalIds.push_back(lid);
    paramTypes.push_back(paramTypeId);
  }

  lambdaPayload.resultTypeId = ctx.builtins.voidId;
  if (!expr.bodyArguments().empty()) {
    if (!lowerBlockBodyStatementsAndValue(ctx,
                                          expr.bodyArguments(),
                                          lambdaPayload.bodyStmts,
                                          lambdaPayload.valueExpr,
                                          lambdaPayload.resultTypeId,
                                          false)) {
      ctx.localScope.popFrame();
      return false;
    }
  }

  ctx.localScope.popFrame();

  std::vector<TypeId> fnTypeArgs;
  fnTypeArgs.reserve(1 + paramTypes.size());
  fnTypeArgs.push_back(lambdaPayload.resultTypeId != InvalidTypeId ? lambdaPayload.resultTypeId
                                                                   : ctx.builtins.voidId);
  for (TypeId pType : paramTypes) {
    fnTypeArgs.push_back(pType);
  }
  const SymbolId fnBase = ctx.intern("Function");
  const TypeId fnTypeId =
      ctx.module.types.intern(TypeKind::Function, fnBase, fnTypeArgs, {}, ctx.module.symbols);

  HirExpr hir;
  hir.typeId = (fnTypeId != InvalidTypeId) ? fnTypeId : lambdaPayload.resultTypeId;
  hir.span = {expr.sourceLine, expr.sourceColumn};
  hir.semanticNodeId = expr.semanticNodeId;
  hir.payload = std::move(lambdaPayload);
  exprIdOut = ctx.addExpr(std::move(hir));
  return true;
}

} // namespace primec::hir_detail
