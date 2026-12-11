#include "soa/SemanticsValidateExperimentalSoaFieldViewRewrites.h"

#include "helpers/SemanticsHelpers.h"
#include "soa/SemanticsValidateBuiltinSoaMetadata.h"
#include "soa/SemanticsValidateSoaFieldViewReceiver.h"
#include "soa/SemanticsValidateSoaRewriteSupport.h"
#include "soa/SemanticsValidateExperimentalSoaMethodRewrites.h"
#include "soa/SemanticsValidateSoaBindingExtraction.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec {

void rewriteExperimentalSoaFieldViewIndexExpr(
    Expr &expr,
    const SoaBindingMap &bindings,
    const ExperimentalSoaRewriteScope &scope,
    const std::unordered_map<std::string, std::vector<std::string>> &structFieldNames) {
  const std::unordered_set<std::string> &structPaths = scope.program.structPaths;
  const std::unordered_set<std::string> &visibleSoaFieldHelpers =
      scope.program.visibleSoaFieldHelpers;
  const std::string &definitionNamespace = scope.definitionNamespace;
  for (Expr &arg : expr.mutableArgsSpan()) {
    rewriteExperimentalSoaFieldViewIndexExpr(arg, bindings, scope, structFieldNames);
  }
  if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || expr.templateArgs().size() != 0 ||
      expr.hasBodyArguments || !expr.bodyArguments().empty() ||
      semantics::hasNamedArguments(expr.argNames()) || expr.args().size() != 2) {
    return;
  }

  std::string builtinAccessName;
  if (!semantics::getBuiltinArrayAccessName(expr, builtinAccessName) ||
      builtinAccessName != "at") {
    return;
  }

  const Expr &fieldViewExpr = expr.args().front();
  if (fieldViewExpr.kind() != Expr::Kind::Call || fieldViewExpr.isBinding ||
      fieldViewExpr.name().empty() || fieldViewExpr.name().find('/') != std::string::npos ||
      !fieldViewExpr.templateArgs().empty() || fieldViewExpr.hasBodyArguments ||
      !fieldViewExpr.bodyArguments().empty() ||
      semantics::hasNamedArguments(fieldViewExpr.argNames()) || fieldViewExpr.args().size() != 1) {
    return;
  }

  if (visibleSoaFieldHelpers.count(collection_helpers::kRootedSoaPrefix + fieldViewExpr.name()) >
      0) {
    return;
  }

  const auto receiverInfo =
      resolveSoaFieldViewReceiver(fieldViewExpr.args().front(), bindings, scope);
  if (!receiverInfo.has_value()) {
    return;
  }
  const std::string elementStructPath =
      resolveSoaFieldViewElementStruct(*receiverInfo, definitionNamespace, structPaths);
  auto fieldIt = structFieldNames.find(elementStructPath);
  if (elementStructPath.empty() || fieldIt == structFieldNames.end() ||
      std::find(fieldIt->second.begin(), fieldIt->second.end(), fieldViewExpr.name()) ==
          fieldIt->second.end()) {
    return;
  }
  const std::string &receiverElemType = receiverInfo->elementType;
  const Expr *getReceiverExpr = &receiverInfo->valueExpr();

  Expr getCall;
  getCall.setKind(Expr::Kind::Call);
  const bool useBorrowedGetHelper = receiverInfo->needsDereference;
  const std::string getHelperName = useBorrowedGetHelper ? collection_helpers::kGetRef : "get";
  getCall.setName(receiverInfo->usesCanonicalSoaVector
                      ? semantics::publicSoaHelperTargetPath(getHelperName)
                      : semantics::compatibilitySoaHelperTargetPath(getHelperName));
  getCall.mutableTemplateArgs() = {receiverElemType};
  auto appendReceiverValueExpr = [&](Expr &callExpr) {
    if (!useBorrowedGetHelper) {
      callExpr.mutableArgs().push_back(*getReceiverExpr);
      return;
    }
    if (getReceiverExpr->kind() == Expr::Kind::Call &&
        semantics::isSimpleCallName(*getReceiverExpr, "dereference") &&
        getReceiverExpr->args().size() == 1) {
      callExpr.mutableArgs().push_back(getReceiverExpr->args().front());
      return;
    }
    callExpr.mutableArgs().push_back(*getReceiverExpr);
  };
  appendReceiverValueExpr(getCall);
  getCall.mutableArgs().push_back(expr.args()[1]);
  getCall.mutableArgNames().resize(getCall.args().size());
  getCall.sourceLine = expr.sourceLine;
  getCall.sourceColumn = expr.sourceColumn;

  Expr fieldAccess;
  fieldAccess.setKind(Expr::Kind::Call);
  fieldAccess.setName(fieldViewExpr.name());
  fieldAccess.isMethodCall = true;
  fieldAccess.isFieldAccess = true;
  fieldAccess.mutableArgs().push_back(std::move(getCall));
  fieldAccess.mutableArgNames().push_back(std::nullopt);
  fieldAccess.sourceLine = fieldViewExpr.sourceLine;
  fieldAccess.sourceColumn = fieldViewExpr.sourceColumn;
  expr = std::move(fieldAccess);
}

bool rewriteExperimentalSoaFieldViewIndexes(Program &program, std::string &error) {
  error.clear();
  const ExperimentalSoaProgramData data = collectExperimentalSoaProgramData(program);
  const auto structFieldNames = collectSoaStructFieldNames(program);
  rewriteExperimentalSoaDefinitions(
      program,
      data,
      [&](Expr &expr, const SoaBindingMap &bindings, const ExperimentalSoaRewriteScope &scope) {
        rewriteExperimentalSoaFieldViewIndexExpr(expr, bindings, scope, structFieldNames);
      });
  return true;
}

} // namespace primec
