#include "collections/IrLowererKeyValueHelperCanonicalization.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

std::string resolveDirectKeyValueHelperPath(const HirExprView &exprIn) {
  if (!exprIn.name().empty() && exprIn.name().front() == '/') {
    return exprIn.name();
  }
  if (!exprIn.namespacePrefix().empty()) {
    std::string scoped = exprIn.namespacePrefix();
    if (!scoped.empty() && scoped.front() != '/') {
      scoped.insert(scoped.begin(), '/');
    }
    return scoped + "/" + exprIn.name();
  }
  return exprIn.name();
}

// The definition at `rawPath`, or a specialization or overload of it.
HirDefinitionPtr findDirectKeyValueHelperDefinition(const StatementServices &s,
                                                    const std::string &rawPath) {
  auto defIt = s.defMap.find(rawPath);
  if (defIt != s.defMap.end()) {
    return defIt->second;
  }
  const std::string specializedPrefix = rawPath + "__t";
  const std::string overloadPrefix = rawPath + "__ov";
  for (const auto &[path, def] : s.defMap) {
    if (def == nullptr) {
      continue;
    }
    if (path.rfind(specializedPrefix, 0) == 0 || path.rfind(overloadPrefix, 0) == 0) {
      return def;
    }
  }
  return nullptr;
}

// The canonical name one call of the expression gets, when its explicit builtin spelling is to be rewritten.
std::optional<std::string> canonicalKeyValueHelperName(const StatementServices &s,
                                                       const HirExprView &exprIn) {
  if (exprIn.kind() != HirExprKind::Call || exprIn.isMethodCall || exprIn.args().empty()) {
    return std::nullopt;
  }
  std::string helperName;
  if (!resolveKeyValueHelperAliasName(exprIn, helperName) ||
      (helperName != "count" && helperName != "contains" && helperName != "tryAt")) {
    return std::nullopt;
  }
  if (exprIn.name().find('/') == std::string::npos && exprIn.namespacePrefix().empty() &&
      exprIn.templateArgs().empty()) {
    return std::nullopt;
  }
  const std::string rawPath = resolveDirectKeyValueHelperPath(exprIn);
  std::string directHelperName;
  const auto *metadata = keyValueHelperSurfaceMetadata();
  if (metadata != nullptr &&
      resolvePublishedStdlibSurfaceMemberName(rawPath, metadata->id, directHelperName) &&
      findDirectKeyValueHelperDefinition(s, rawPath) != nullptr) {
    return std::nullopt;
  }
  return helperName;
}

} // namespace

bool needsKeyValueHelperCanonicalization(const StatementServices &s, const HirExprView &exprIn) {
  for (const HirExprView arg : exprIn.args()) {
    if (needsKeyValueHelperCanonicalization(s, arg)) {
      return true;
    }
  }
  for (const HirExprView body : exprIn.bodyArguments()) {
    if (needsKeyValueHelperCanonicalization(s, body)) {
      return true;
    }
  }
  return canonicalKeyValueHelperName(s, exprIn).has_value();
}

void canonicalizeExplicitBuiltinKeyValueHelpers(const StatementServices &s, HirBuiltExpr &exprIn) {
  for (auto &argExpr : exprIn.mutableArgsSpan()) {
    canonicalizeExplicitBuiltinKeyValueHelpers(s, argExpr);
  }
  for (auto &bodyExpr : exprIn.mutableBodyArgumentsSpan()) {
    canonicalizeExplicitBuiltinKeyValueHelpers(s, bodyExpr);
  }
  const std::optional<std::string> helperName = canonicalKeyValueHelperName(s, exprIn);
  if (!helperName.has_value()) {
    return;
  }
  exprIn.setName(*helperName);
  exprIn.mutableNamespacePrefix().clear();
  exprIn.mutableTemplateArgs().clear();
}

} // namespace primec::ir_lowerer
