#include "IrLowererKeyValueDirectHelper.h"

#include "IrLowererCountAccessClassifiers.h"
#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/CollectionSpellingClassifier.h"

namespace primec::ir_lowerer {

namespace {

KeyValueCallResult inlineCall(const Expr &expr,
                              const Definition &callee,
                              const LocalMap &locals,
                              const KeyValueCallServices &services) {
  return services.emitInlineDefinitionCall(expr, callee, locals, true) ? KeyValueCallResult::Emitted
                                                                       : KeyValueCallResult::Failed;
}

bool isKeyValueTargetOf(const Expr &target,
                        const LocalMap &locals,
                        const KeyValueCallServices &services) {
  return resolveCollectionPairTypeInfo(
             target, locals, {}, services.semanticProgram, services.semanticIndex)
      .isKeyValueTarget;
}

// The leaf of `rawPath` without a generated `__` suffix.
std::string helperLeafOf(const std::string &rawPath) {
  const size_t leafStart = rawPath.find_last_of('/');
  std::string leaf = leafStart == std::string::npos ? rawPath : rawPath.substr(leafStart + 1);
  const size_t generatedSuffix = leaf.find("__");
  if (generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  return leaf;
}

// A `map(key, value, ...)` of entry constructors, or the key-value constructor, called through the direct helper.
KeyValueCallResult tryInlineKeyValueConstructor(const Expr &expr,
                                                const LocalMap &locals,
                                                const Definition &directCallee,
                                                const std::string &rawPath,
                                                const std::string &resolvedExprPath,
                                                const KeyValueCallServices &services) {
  StatementsExprContext &helpers = services.helpers;
  if (helpers.hasKeyValueEntryCtorArgs(expr) &&
      helpers.extractHelperTail(normalizeCollectionHelperPath(directCallee.fullPath)) == "map" &&
      (helpers.isCanonicalKeyValueHelperFamilyPath(rawPath) ||
       helpers.isCanonicalKeyValueHelperFamilyPath(resolvedExprPath)) &&
      helpers.isDirectHelperDefinitionFamily(expr, directCallee)) {
    return inlineCall(expr, directCallee, locals, services);
  }
  if (!helpers.hasKeyValueEntryCtorArgs(expr) &&
      (helpers.isCanonicalKeyValueConstructorPath(rawPath) ||
       helpers.isCanonicalKeyValueConstructorPath(resolvedExprPath) ||
       helpers.isCanonicalKeyValueConstructorPath(directCallee.fullPath)) &&
      helpers.isDirectHelperDefinitionFamily(expr, directCallee) &&
      isKeyValueTargetOf(expr, locals, services)) {
    return inlineCall(expr, directCallee, locals, services);
  }
  return KeyValueCallResult::NotThisKind;
}

// `count`, `contains`, `tryAt`, `at`, `at_unsafe` and insert helpers of the key-value family, inlined. A wrapper's
// `at` result is diagnosed, and `count` of a key-value receiver is left to the builtin emitter.
KeyValueCallResult tryInlineKeyValueFamilyHelper(const Expr &expr,
                                                 const LocalMap &locals,
                                                 const Definition &directCallee,
                                                 const std::string &rawPath,
                                                 const KeyValueCallServices &services,
                                                 std::string &error) {
  StatementsExprContext &helpers = services.helpers;
  std::string helperName;
  const bool hasKeyValueHelperAlias =
      count_access_detail::resolveKeyValueHelperAliasName(expr, helperName);
  bool hasSameFamilyKeyValueHelperAlias = false;
  if (!hasKeyValueHelperAlias) {
    const std::string helperLeaf = helperLeafOf(rawPath);
    if (collection_helpers::isTryAtHelperName(helperLeaf)) {
      helperName = "tryAt";
    } else if (collection_helpers::isAtHelperName(helperLeaf)) {
      helperName = "at";
    } else if (collection_helpers::isAtUnsafeHelperName(helperLeaf)) {
      helperName = "at_unsafe";
    }
    if (helperName.empty() && !expr.args().empty()) {
      hasSameFamilyKeyValueHelperAlias = helpers.resolveSameFamilyKeyValueHelperMemberName(
          expr, expr.args().front(), helperName, locals);
    }
  }
  const bool hasCanonicalKeyValueHelperFamily =
      helpers.isCanonicalKeyValueHelperFamilyPath(rawPath) ||
      helpers.isCanonicalKeyValueHelperFamilyPath(directCallee.fullPath);
  if (helperName.empty() ||
      !(helperName == "count" || helperName == "contains" || helperName == "tryAt" ||
        helperName == "at" || helperName == "at_unsafe" ||
        collection_helpers::isInsertHelperName(helperName)) ||
      !(hasCanonicalKeyValueHelperFamily || hasSameFamilyKeyValueHelperAlias) ||
      !helpers.isDirectHelperDefinitionFamily(expr, directCallee)) {
    return KeyValueCallResult::NotThisKind;
  }
  const bool deferKeyValueCountToBuiltinEmitter =
      helperName == "count" && expr.args().size() == 1 &&
      expr.args().front().kind() == Expr::Kind::Call &&
      helpers.hasSemanticKeyValueHelperDefinition(helperName) &&
      helpers.resolveKeyValueAccessReceiverInfo(expr, expr.args().front(), locals).isKeyValueTarget;
  const bool wrapperReturnedAccess = (helperName == "at" || helperName == "at_unsafe") &&
                                     expr.args().size() == 2 &&
                                     expr.args().front().kind() == Expr::Kind::Call;
  if (wrapperReturnedAccess) {
    error = "struct parameter type mismatch";
    return KeyValueCallResult::Failed;
  }
  if (!deferKeyValueCountToBuiltinEmitter) {
    return inlineCall(expr, directCallee, locals, services);
  }
  return KeyValueCallResult::NotThisKind;
}

// An explicit `at`/`at_unsafe` through a canonical key-value helper path: of a key-value receiver it is the builtin
// access, of anything else the native backend rejects it.
KeyValueCallResult tryLowerExplicitCanonicalKeyValueAccess(const Expr &expr,
                                                           const LocalMap &locals,
                                                           const Definition &directCallee,
                                                           const std::string &rawPath,
                                                           const KeyValueCallServices &services,
                                                           std::string &error) {
  StatementsExprContext &helpers = services.helpers;
  std::string accessName;
  std::string explicitKeyValueAccessHelperName;
  std::string canonicalKeyValueAccessLeaf;
  if (helpers.isCanonicalKeyValueHelperFamilyPath(rawPath)) {
    canonicalKeyValueAccessLeaf = helperLeafOf(rawPath);
  }
  const bool isExplicitCanonicalKeyValueAccess =
      (getBuiltinArrayAccessName(expr, accessName) && expr.args().size() == 2 &&
       helpers.isCanonicalKeyValueHelperFamilyPath(rawPath)) ||
      (count_access_detail::resolveKeyValueHelperAliasName(expr,
                                                           explicitKeyValueAccessHelperName) &&
       (collection_helpers::isAtHelperName(explicitKeyValueAccessHelperName) ||
        collection_helpers::isAtUnsafeHelperName(explicitKeyValueAccessHelperName)) &&
       expr.args().size() == 2 && helpers.isCanonicalKeyValueHelperFamilyPath(rawPath)) ||
      ((collection_helpers::isAtHelperName(canonicalKeyValueAccessLeaf) ||
        collection_helpers::isAtUnsafeHelperName(canonicalKeyValueAccessLeaf)) &&
       expr.args().size() == 2 && helpers.isCanonicalKeyValueHelperFamilyPath(rawPath));
  if (!isExplicitCanonicalKeyValueAccess ||
      !helpers.isDirectHelperDefinitionFamily(expr, directCallee)) {
    return KeyValueCallResult::NotThisKind;
  }
  if (isKeyValueTargetOf(expr.args().front(), locals, services)) {
    std::string builtinAccessName = accessName;
    if (builtinAccessName.empty()) {
      builtinAccessName = explicitKeyValueAccessHelperName;
    }
    if (builtinAccessName.empty()) {
      builtinAccessName = canonicalKeyValueAccessLeaf;
    }
    if (builtinAccessName == collection_helpers::kAtRef) {
      builtinAccessName = "at";
    } else if (builtinAccessName == collection_helpers::kAtUnsafeRef) {
      builtinAccessName = "at_unsafe";
    }
    Expr rewrittenExpr = expr;
    rewrittenExpr.setName(builtinAccessName);
    rewrittenExpr.mutableNamespacePrefix().clear();
    rewrittenExpr.semanticNodeId = 0;
    rewrittenExpr.mutableTemplateArgs().clear();
    return services.emitExpr(rewrittenExpr, locals) ? KeyValueCallResult::Emitted
                                                    : KeyValueCallResult::Failed;
  }
  error = "native backend only supports "
          "arithmetic/comparison/clamp/min/max/abs/sign/saturate/convert/pointer/"
          "assign/increment/decrement calls in expressions (call=" +
          services.resolveExprPath(expr) + ", name=" + expr.name() +
          ", args=" + std::to_string(expr.args().size()) +
          ", method=" + std::string(expr.isMethodCall ? "true" : "false") + ")";
  return KeyValueCallResult::Failed;
}

} // namespace

bool isWrapperReturnedKeyValueAccessCall(const Expr &candidate,
                                         const KeyValueCallServices &services) {
  if (candidate.kind() != Expr::Kind::Call || candidate.args().size() < 2 ||
      candidate.args().front().kind() != Expr::Kind::Call) {
    return false;
  }
  StatementsExprContext &helpers = services.helpers;
  std::string helperName;
  if (count_access_detail::resolveKeyValueHelperAliasName(candidate, helperName)) {
    return helperName == "at" || helperName == "at_unsafe" ||
           helperName == collection_helpers::kAtRef ||
           helperName == collection_helpers::kAtUnsafeRef;
  }
  auto isAccessHelperPath = [&](std::string path) {
    path = classifierStripGeneratedHelperSuffix(normalizeCollectionHelperPath(std::move(path)));
    return helpers.isKeyValueHelperMemberPath(path, "at") ||
           helpers.isKeyValueHelperMemberPath(path, "at_unsafe") || path == "at" ||
           path == "at_unsafe" || path == collection_helpers::kCanonicalMapAt ||
           path == collection_helpers::kCanonicalMapAtUnsafe;
  };
  return isAccessHelperPath(candidate.name()) ||
         isAccessHelperPath(helpers.resolveDirectHelperPath(candidate)) ||
         isAccessHelperPath(services.resolveExprPath(candidate));
}

KeyValueCallResult tryLowerKeyValueDirectCall(const Expr &expr,
                                              const LocalMap &locals,
                                              const Definition &directCallee,
                                              const std::string &rawPath,
                                              const std::string &resolvedExprPath,
                                              const KeyValueCallServices &services,
                                              std::string &error) {
  KeyValueCallResult result =
      tryInlineKeyValueConstructor(expr, locals, directCallee, rawPath, resolvedExprPath, services);
  if (result != KeyValueCallResult::NotThisKind) {
    return result;
  }
  result = tryInlineKeyValueFamilyHelper(expr, locals, directCallee, rawPath, services, error);
  if (result != KeyValueCallResult::NotThisKind) {
    return result;
  }
  return tryLowerExplicitCanonicalKeyValueAccess(
      expr, locals, directCallee, rawPath, services, error);
}

} // namespace primec::ir_lowerer
