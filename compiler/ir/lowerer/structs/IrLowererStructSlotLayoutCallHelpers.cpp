#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirExprView.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

std::string inferStructPathFromCallTarget(
    const HirExprView &expr,
    const ExprStringFn &resolveExprPath,
    const IsKnownStructPathFn &isKnownStructPath,
    const InferDefinitionStructReturnPathFn &inferDefinitionStructReturnPath) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || expr.isFieldAccess) {
    return "";
  }

  std::string collectionName;
  if (getBuiltinCollectionName(expr, collectionName) && expr.templateArgs().size() == 1) {
    if (collectionName == "vector") {
      return collection_helpers::kRootedVector;
    }
    if (collectionName == "soa") {
      return collection_helpers::kRootedSoa;
    }
  }

  std::string normalizedName = expr.name();
  if (!normalizedName.empty() && normalizedName.front() == '/') {
    normalizedName.erase(normalizedName.begin());
  }
  auto resolveExperimentalKeyValueConstructorStructPath =
      [&](const std::string &path) -> std::string {
    return inferPublishedKeyValueStorageStructPathFromConstructorPath(path);
  };
  if (const std::string experimentalStructPath =
          resolveExperimentalKeyValueConstructorStructPath(normalizedName);
      !experimentalStructPath.empty() && isKnownStructPath(experimentalStructPath)) {
    return experimentalStructPath;
  }

  const std::string resolved = resolveExprPath(expr);
  if (isKnownStructPath(resolved)) {
    return resolved;
  }

  if (const std::string inferred = inferDefinitionStructReturnPath(resolved); !inferred.empty()) {
    return inferred;
  }

  const std::string scopedCallPath = resolveStructLayoutExprPathFromScope(expr, {}, {});
  if (!scopedCallPath.empty() && scopedCallPath != resolved) {
    return inferDefinitionStructReturnPath(scopedCallPath);
  }
  return "";
}

} // namespace primec::ir_lowerer
