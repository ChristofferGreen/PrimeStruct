#include "inline/IrLowererInlineCallDispatcher.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineNativeCallDispatchFileLocal.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/ast/AstCallPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/StdlibSurfaceRegistry.h"

namespace primec::ir_lowerer {
using namespace inline_native_call_dispatch_file_local;

bool InlineCallDispatcher::inferCallKeyValueTargetInfo(const Expr &targetExpr,
                                                       CollectionPairTypeInfo &targetInfoOut) {
  targetInfoOut = {};
  const Definition *callee = resolveDefinitionCallFn(targetExpr);
  if (callee == nullptr) {
    return false;
  }
  std::string collectionName;
  std::vector<std::string> collectionArgs;
  if (!inferDeclaredReturnCollection(*callee, collectionName, collectionArgs) ||
      collectionName != "map" || collectionArgs.size() != 2) {
    return inferForwardedCollectionPairTypeInfo(targetExpr, *callee, localsIn, {}, targetInfoOut);
  }
  targetInfoOut.isKeyValueTarget = true;
  targetInfoOut.keyValueKeyKind = valueKindFromTypeName(collectionArgs.front());
  targetInfoOut.keyValueValueKind = valueKindFromTypeName(collectionArgs.back());
  return targetInfoOut.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         targetInfoOut.keyValueValueKind != LocalInfo::ValueKind::Unknown;
}

bool InlineCallDispatcher::isPublishedKeyValueLocalName(const Expr &receiverExpr) {
  if (semanticProgram == nullptr || receiverExpr.kind() != Expr::Kind::Name) {
    return false;
  }
  const auto *metadata = inlineKeyValueHelperMetadata();
  if (metadata == nullptr) {
    return false;
  }
  return std::any_of(semanticProgram->collectionSpecializations.begin(),
                     semanticProgram->collectionSpecializations.end(),
                     [&](const SemanticProgramCollectionSpecialization &collectionFact) {
                       return collectionFact.name == receiverExpr.name() &&
                              collectionFact.helperSurfaceId.has_value() &&
                              *collectionFact.helperSurfaceId == metadata->id;
                     });
}

bool InlineCallDispatcher::isRewrittenSlashMethodKeyValueAccess() {
  if (semanticProgram == nullptr) {
    return false;
  }
  const SemanticProgramQueryFact *queryFact = nullptr;
  if (semanticIndexPtr != nullptr) {
    queryFact = findSemanticProductQueryFact(semanticProgram, *semanticIndexPtr, expr);
  }
  if (queryFact == nullptr) {
    std::vector<std::pair<int, int>> sourcePositions;
    if (expr.sourceLine != 0 && expr.sourceColumn != 0) {
      sourcePositions.emplace_back(expr.sourceLine, expr.sourceColumn);
    }
    if (!expr.args().empty() && expr.args().front().sourceLine != 0 &&
        expr.args().front().sourceColumn != 0) {
      sourcePositions.emplace_back(expr.args().front().sourceLine,
                                   expr.args().front().sourceColumn);
    }
    for (const auto &candidate : semanticProgram->queryFacts) {
      const bool sameSourcePosition = std::any_of(
          sourcePositions.begin(), sourcePositions.end(), [&](const auto &sourcePosition) {
            return candidate.sourceLine == sourcePosition.first &&
                   candidate.sourceColumn == sourcePosition.second;
          });
      if (!sameSourcePosition) {
        continue;
      }
      const std::string_view callName =
          candidate.callNameId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram, candidate.callNameId)
              : std::string_view(candidate.callName);
      if (callName == expr.name() ||
          (!expr.sourceName().empty() && callName == expr.sourceName())) {
        queryFact = &candidate;
        break;
      }
    }
  }
  if (queryFact == nullptr || queryFact->resolvedPathId == InvalidSymbolId) {
    return false;
  }
  const std::string resolvedPath = std::string(
      semanticProgramResolveCallTargetString(*semanticProgram, queryFact->resolvedPathId));
  if (resolvedPath != "/at" && resolvedPath != "/at_unsafe") {
    return false;
  }
  const std::string queryType = trimTemplateTypeText(
      targets.resolveInlineSemanticTypeText(queryFact->queryTypeTextId, queryFact->queryTypeText));
  const std::string bindingType = trimTemplateTypeText(targets.resolveInlineSemanticTypeText(
      queryFact->bindingTypeTextId, queryFact->bindingTypeText));
  return queryType == "string" ||
         collection_helpers::isCollectionFamilyRoot(queryType,
                                                    collection_helpers::CollectionFamily::String) ||
         bindingType == "string" ||
         collection_helpers::isCollectionFamilyRoot(bindingType,
                                                    collection_helpers::CollectionFamily::String);
}

CollectionPairTypeInfo InlineCallDispatcher::resolveKeyValueTargetInfo(const Expr &targetExpr) {
  return resolveCollectionPairTypeInfo(
      targetExpr,
      localsIn,
      [&](const Expr &callTarget, CollectionPairTypeInfo &targetInfoOut) {
        return inferCallKeyValueTargetInfo(callTarget, targetInfoOut);
      },
      semanticProgram,
      semanticIndexPtr);
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleBarePreferredKeyValueHelper() {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  if (const Definition *directCallee = resolveDefinitionCallFn(expr);
      directCallee != nullptr &&
      isSemanticBarePreferredKeyValueHelperDefinitionCall(expr, *directCallee)) {
    return emitCanonicalInlineDefinitionCall(expr, *directCallee)
               ? InlineCallDispatchResult::Emitted
               : InlineCallDispatchResult::Error;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleCanonicalKeyValueHelperCall() {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  const std::string rawPath = resolveInlineCallPathWithoutFallbackProbes(expr);
  const bool isCanonicalStdKeyValueHelperCall =
      isCanonicalPublishedInlineKeyValueHelperPath(rawPath);
  if (isCanonicalStdKeyValueHelperCall && !expr.args().empty()) {
    const auto targetInfo = resolveKeyValueTargetInfo(expr.args().front());
    std::string directHelperName = rawPath;
    const size_t lastSlash = directHelperName.find_last_of('/');
    if (lastSlash != std::string::npos) {
      directHelperName = directHelperName.substr(lastSlash + 1);
    }
    directHelperName = canonicalInlineKeyValueHelperName(std::move(directHelperName));
    if (targetInfo.isKeyValueTarget &&
        (directHelperName == "count" || directHelperName == "contains" ||
         directHelperName == "tryAt" || directHelperName == "at" ||
         directHelperName == "at_unsafe")) {
      if (directHelperName == "at" || directHelperName == "at_unsafe") {
        return InlineCallDispatchResult::NotHandled;
      }
      if (directHelperName == "count" && expr.args().front().kind() == Expr::Kind::Call) {
        return InlineCallDispatchResult::NotHandled;
      }
      if (const Definition *callee = resolveDefinitionCallFn(expr); callee != nullptr) {
        return emitCanonicalInlineDefinitionCall(expr, *callee) ? InlineCallDispatchResult::Emitted
                                                                : InlineCallDispatchResult::Error;
      }
      return InlineCallDispatchResult::NotHandled;
    }
    if (!targetInfo.isKeyValueTarget && expr.args().size() >= 2 &&
        (directHelperName == "contains" || directHelperName == "tryAt" ||
         directHelperName == "at" || directHelperName == "at_unsafe")) {
      const auto alternateTargetInfo = resolveKeyValueTargetInfo(expr.args()[1]);
      if (alternateTargetInfo.isKeyValueTarget) {
        const LocalInfo::ValueKind keyKind = inferExprKind
                                                 ? inferExprKind(expr.args().front(), localsIn)
                                                 : LocalInfo::ValueKind::Unknown;
        if (keyKind == LocalInfo::ValueKind::Unknown ||
            alternateTargetInfo.keyValueKeyKind == LocalInfo::ValueKind::Unknown ||
            keyKind != alternateTargetInfo.keyValueKeyKind) {
          return InlineCallDispatchResult::NotHandled;
        }
        if (const Definition *callee = resolveDefinitionCallFn(expr); callee != nullptr) {
          return emitCanonicalInlineDefinitionCall(expr, *callee)
                     ? InlineCallDispatchResult::Emitted
                     : InlineCallDispatchResult::Error;
        }
      }
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleKeyValueAccessAlias() {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  std::string keyValueHelperName;
  const bool isCanonicalStdKeyValueHelperCall = isCanonicalPublishedInlineKeyValueHelperPath(
      resolveInlineCallPathWithoutFallbackProbes(expr));
  if (!expr.args().empty() &&
      (resolveKeyValueHelperAliasName(expr, keyValueHelperName) ||
       (getBuiltinArrayAccessName(expr, keyValueHelperName) && expr.args().size() == 2))) {
    keyValueHelperName = canonicalInlineKeyValueHelperName(std::move(keyValueHelperName));
    const auto keyValueTargetInfo = resolveKeyValueTargetInfo(expr.args().front());
    if (keyValueTargetInfo.isKeyValueTarget && !isCanonicalStdKeyValueHelperCall &&
        (expr.sourceIsMethodCall || isRewrittenSlashMethodKeyValueAccess() ||
         expr.name().find('/') == std::string::npos) &&
        (keyValueHelperName == "at" || keyValueHelperName == "at_unsafe")) {
      Expr canonicalKeyValueHelperExpr = expr;
      canonicalKeyValueHelperExpr.isMethodCall = false;
      canonicalKeyValueHelperExpr.isFieldAccess = false;
      canonicalKeyValueHelperExpr.mutableNamespacePrefix().clear();
      canonicalKeyValueHelperExpr.setName(canonicalKeyValueHelperPath(keyValueHelperName));
      if (const Definition *callee = resolveDefinitionCallFn(canonicalKeyValueHelperExpr);
          callee != nullptr &&
          !keepsBuiltinInlineReturnForPublishedKeyValueHelper(keyValueHelperName, *callee)) {
        return emitCanonicalInlineDefinitionCall(canonicalKeyValueHelperExpr, *callee)
                   ? InlineCallDispatchResult::Emitted
                   : InlineCallDispatchResult::Error;
      }
    }
    if (keyValueTargetInfo.isKeyValueTarget && !isCanonicalStdKeyValueHelperCall &&
        resolveDefinitionCallFn(expr) == nullptr) {
      return InlineCallDispatchResult::NotHandled;
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::rulePublishedKeyValueLocalAccess() {
  if (!expr.isMethodCall && expr.args().size() == 2 &&
      (isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe")) &&
      (isPublishedKeyValueLocalName(expr.args()[0]) ||
       isPublishedKeyValueLocalName(expr.args()[1]))) {
    return InlineCallDispatchResult::NotHandled;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleKeyValueAccessHelper() {
  if (!expr.isMethodCall && expr.args().size() == 2) {
    std::string keyValueAccessHelperName;
    const std::string inlineCallPath = resolveInlineCallPathWithoutFallbackProbes(expr);
    std::string inlineCallLeaf = inlineCallPath;
    if (const size_t slash = inlineCallLeaf.find_last_of('/'); slash != std::string::npos) {
      inlineCallLeaf = inlineCallLeaf.substr(slash + 1);
    }
    const bool isKeyValueAccessHelper =
        (resolveKeyValueHelperAliasName(expr, keyValueAccessHelperName) &&
         (collection_helpers::isAtHelperName(keyValueAccessHelperName) ||
          collection_helpers::isAtUnsafeHelperName(keyValueAccessHelperName))) ||
        (isCanonicalPublishedInlineKeyValueHelperPath(inlineCallPath) &&
         (collection_helpers::isAtHelperName(inlineCallLeaf) ||
          collection_helpers::isAtUnsafeHelperName(inlineCallLeaf)));
    if (isKeyValueAccessHelper) {
      return InlineCallDispatchResult::NotHandled;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
