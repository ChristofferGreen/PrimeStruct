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

void rewriteExperimentalSoaFieldViewHelperExpr(
    Expr &expr,
    const SoaBindingMap &bindings,
    const ExperimentalSoaRewriteScope &scope,
    const std::unordered_map<std::string, std::unordered_map<std::string, SoaFieldViewFieldInfo>>
        &structFieldInfo) {
  const std::unordered_set<std::string> &structPaths = scope.program.structPaths;
  const std::unordered_set<std::string> &visibleSoaFieldHelpers =
      scope.program.visibleSoaFieldHelpers;
  const std::string &definitionNamespace = scope.definitionNamespace;
  for (Expr &arg : expr.mutableArgsSpan()) {
    rewriteExperimentalSoaFieldViewHelperExpr(arg, bindings, scope, structFieldInfo);
  }
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.hasBodyArguments ||
      !expr.bodyArguments().empty() || semantics::hasNamedArguments(expr.argNames()) ||
      !expr.templateArgs().empty()) {
    return;
  }

  std::string fieldName;
  if (!expr.name().empty() && expr.name().front() == '/' &&
      semantics::splitSoaFieldViewHelperPath(expr.name(), &fieldName)) {
  } else {
    if (!expr.namespacePrefix().empty()) {
      return;
    }
    fieldName = expr.name();
    if (!fieldName.empty() && fieldName.front() == '/') {
      fieldName.erase(fieldName.begin());
    }
    if (fieldName.empty() || fieldName.find('/') != std::string::npos ||
        collection_helpers::isCountHelperName(fieldName) ||
        collection_helpers::isGetHelperName(fieldName) ||
        collection_helpers::isRefHelperName(fieldName) || fieldName == "to_soa" ||
        collection_helpers::isToAosHelperName(fieldName)) {
      return;
    }
  }

  if (visibleSoaFieldHelpers.count(collection_helpers::kRootedSoaPrefix + fieldName) > 0) {
    return;
  }
  if (expr.args().size() != 1) {
    return;
  }

  const auto receiverInfo = resolveSoaFieldViewReceiver(expr.args().front(), bindings, scope);
  if (!receiverInfo.has_value()) {
    return;
  }
  const std::string elementStructPath =
      resolveSoaFieldViewElementStruct(*receiverInfo, definitionNamespace, structPaths);
  auto structIt = structFieldInfo.find(elementStructPath);
  if (elementStructPath.empty() || structIt == structFieldInfo.end()) {
    return;
  }
  auto fieldIt = structIt->second.find(fieldName);
  if (fieldIt == structIt->second.end()) {
    return;
  }
  const std::string &receiverElemType = receiverInfo->elementType;
  const Expr *getReceiverExpr = &receiverInfo->valueExpr();

  Expr fieldViewCall;
  fieldViewCall.setKind(Expr::Kind::Call);
  fieldViewCall.setName(
      receiverInfo->usesCanonicalSoaVector
          ? collection_helpers::kCanonicalSoaFieldView
          : collection_paths::memberPath(collection_paths::kExperimentalSoaVectorFolder,
                                         collection_helpers::kSoaVectorFieldView));
  fieldViewCall.mutableTemplateArgs() = {receiverElemType, fieldIt->second.typeText};
  auto appendReceiverValueExpr = [&](Expr &callExpr) {
    if (!receiverInfo->needsDereference) {
      callExpr.mutableArgs().push_back(*getReceiverExpr);
      return;
    }
    if (getReceiverExpr->kind() == Expr::Kind::Call &&
        semantics::isSimpleCallName(*getReceiverExpr, "dereference") &&
        getReceiverExpr->args().size() == 1) {
      callExpr.mutableArgs().push_back(*getReceiverExpr);
      return;
    }
    Expr dereferenceCall;
    dereferenceCall.setKind(Expr::Kind::Call);
    dereferenceCall.setName("dereference");
    dereferenceCall.mutableArgs().push_back(*getReceiverExpr);
    dereferenceCall.mutableArgNames().resize(dereferenceCall.args().size());
    dereferenceCall.sourceLine = getReceiverExpr->sourceLine;
    dereferenceCall.sourceColumn = getReceiverExpr->sourceColumn;
    callExpr.mutableArgs().push_back(std::move(dereferenceCall));
  };
  appendReceiverValueExpr(fieldViewCall);
  fieldViewCall.mutableArgs().push_back(makeI32LiteralExpr(
      static_cast<uint64_t>(fieldIt->second.index), expr.sourceLine, expr.sourceColumn));
  fieldViewCall.mutableArgNames().resize(fieldViewCall.args().size());
  fieldViewCall.sourceLine = expr.sourceLine;
  fieldViewCall.sourceColumn = expr.sourceColumn;

  expr = std::move(fieldViewCall);
  expr.isMethodCall = false;
  expr.isFieldAccess = false;
  expr.mutableNamespacePrefix().clear();
}

bool rewriteExperimentalSoaFieldViewHelpers(Program &program, std::string &error) {
  error.clear();
  const ExperimentalSoaProgramData data = collectExperimentalSoaProgramData(program);
  const std::unordered_set<std::string> &structPaths = data.structPaths;
  std::unordered_map<std::string, std::unordered_map<std::string, SoaFieldViewFieldInfo>>
      structFieldInfo;

  static const std::unordered_map<std::string, std::string> emptyImportAliases;
  for (const Definition &def : program.definitions) {
    if (!semantics::isStructLikeDefinition(def)) {
      continue;
    }
    std::unordered_map<std::string, SoaFieldViewFieldInfo> fields;
    size_t fieldIndex = 0;
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding || isStaticStructField(stmt)) {
        continue;
      }
      semantics::BindingInfo binding;
      std::optional<std::string> restrictType;
      std::string parseError;
      if (semantics::parseBindingInfo(stmt,
                                      def.namespacePrefix,
                                      structPaths,
                                      emptyImportAliases,
                                      binding,
                                      restrictType,
                                      parseError)) {
        std::string typeText = binding.typeName;
        if (!binding.typeTemplateArg.empty()) {
          typeText += "<" + binding.typeTemplateArg + ">";
        }
        fields.emplace(stmt.name(),
                       SoaFieldViewFieldInfo{fieldIndex,
                                             qualifySoaFieldViewTypeText(
                                                 typeText, def.namespacePrefix, structPaths)});
      }
      ++fieldIndex;
    }
    if (!fields.empty()) {
      structFieldInfo.emplace(def.fullPath, std::move(fields));
    }
  }
  rewriteExperimentalSoaDefinitions(
      program,
      data,
      [&](Expr &expr, const SoaBindingMap &bindings, const ExperimentalSoaRewriteScope &scope) {
        rewriteExperimentalSoaFieldViewHelperExpr(expr, bindings, scope, structFieldInfo);
      });
  return true;
}

} // namespace primec
