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

} // namespace

void canonicalizeExplicitBuiltinKeyValueHelpers(const StatementServices &s, Expr &exprIn) {
  for (auto &argExpr : exprIn.mutableArgsSpan()) {
    canonicalizeExplicitBuiltinKeyValueHelpers(s, argExpr);
  }
  for (auto &bodyExpr : exprIn.mutableBodyArgumentsSpan()) {
    canonicalizeExplicitBuiltinKeyValueHelpers(s, bodyExpr);
  }
  if (exprIn.kind() != Expr::Kind::Call || exprIn.isMethodCall || exprIn.args().empty()) {
    return;
  }
  std::string helperName;
  if (!resolveKeyValueHelperAliasName(exprIn, helperName) ||
      (helperName != "count" && helperName != "contains" && helperName != "tryAt")) {
    return;
  }
  if (exprIn.name().find('/') == std::string::npos && exprIn.namespacePrefix().empty() &&
      exprIn.templateArgs().empty()) {
    return;
  }
  const std::string rawPath = resolveDirectKeyValueHelperPath(exprIn);
  std::string directHelperName;
  const auto *metadata = keyValueHelperSurfaceMetadata();
  if (metadata != nullptr &&
      resolvePublishedStdlibSurfaceMemberName(rawPath, metadata->id, directHelperName) &&
      findDirectKeyValueHelperDefinition(s, rawPath) != nullptr) {
    return;
  }
  exprIn.setName(helperName);
  exprIn.mutableNamespacePrefix().clear();
  exprIn.mutableTemplateArgs().clear();
}

} // namespace primec::ir_lowerer
