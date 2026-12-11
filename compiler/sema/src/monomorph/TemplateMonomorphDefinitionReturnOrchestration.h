#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "monomorph/TemplateMonomorphContext.h"
#include "primec/ast/Ast.h"
#include "helpers/SemanticsHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"

namespace primec {

bool isDefinitionReturnPathStatement(const Expr &stmt,
                                     size_t stmtIndex,
                                     const DefinitionReturnStatementSelection &selection);

template <typename RewriteVectorFn, typename RewriteKeyValueFn>
bool rewriteDefinitionReturnConstructors(Expr &expr,
                                         const ExperimentalCollectionReturnRewritePlan &plan,
                                         RewriteVectorFn &&rewriteVectorReturn,
                                         RewriteKeyValueFn &&rewriteKeyValueReturn,
                                         std::string &error) {
  if (plan.expectedCollectionVectorReturn) {
    rewriteVectorReturn(expr);
    if (!error.empty()) {
      return false;
    }
  }
  if (plan.expectedExperimentalKeyValueReturn) {
    rewriteKeyValueReturn(expr);
    if (!error.empty()) {
      return false;
    }
  }
  return true;
}

} // namespace primec
