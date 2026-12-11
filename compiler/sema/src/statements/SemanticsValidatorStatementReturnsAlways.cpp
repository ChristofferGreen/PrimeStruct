#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"

#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <array>
#include <cctype>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "statements/SemanticsValidatorStatementReturnsHelpers.h"

namespace primec::semantics {
using namespace statementReturnsHelpers;

bool TypeCheckerStatements::statementAlwaysReturns(const Expr &stmt) {
  auto branchAlwaysReturns = [&](const Expr &branch) -> bool {
    if (nameResolver_.isEnvelopeValueExpr(branch, true)) {
      return blockAlwaysReturns(branch.bodyArguments()) ||
             nameResolver_.getEnvelopeValueExpr(branch, true) != nullptr;
    }
    return statementAlwaysReturns(branch);
  };

  if (isReturnCall(stmt)) {
    return true;
  }
  if (isMatchCall(stmt)) {
    Expr expanded;
    std::string error;
    if (!lowerMatchToIf(stmt, expanded, error)) {
      return false;
    }
    return statementAlwaysReturns(expanded);
  }
  if (isIfCall(stmt) && stmt.args().size() == 3) {
    return branchAlwaysReturns(stmt.args()[1]) && branchAlwaysReturns(stmt.args()[2]);
  }
  if (nameResolver_.getEnvelopeValueExpr(stmt, false) != nullptr) {
    return true;
  }
  if (nameResolver_.isBuiltinBlockCall(stmt) && stmt.hasBodyArguments) {
    return blockAlwaysReturns(stmt.bodyArguments());
  }
  if (stmt.kind() == Expr::Kind::Call && !stmt.isBinding && !stmt.isMethodCall &&
      !stmt.isBraceConstructor && !stmt.isLambda && !stmt.name().empty()) {
    // A call to a never-returning definition terminates this control path.
    const std::string resolved = nameResolver_.resolveCalleePath(stmt);
    const auto defIt = state_.defMap.find(resolved.empty() ? stmt.name() : resolved);
    if (defIt != state_.defMap.end() && defIt->second != nullptr &&
        definitionHasNeverReturn(*defIt->second)) {
      return true;
    }
  }
  return false;
}

bool TypeCheckerStatements::blockAlwaysReturns(const std::vector<Expr> &statements) {
  for (const auto &stmt : statements) {
    if (statementAlwaysReturns(stmt)) {
      return true;
    }
  }
  return false;
}

} // namespace primec::semantics
