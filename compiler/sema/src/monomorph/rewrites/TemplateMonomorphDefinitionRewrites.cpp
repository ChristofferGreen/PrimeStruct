#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
#include "monomorph/rewrites/TemplateMonomorphIntegerLiteralConversion.h"
#include "monomorph/TemplateMonomorphDefinitionBindingSetup.h"
#include "monomorph/collections/TemplateMonomorphDefinitionExperimentalCollectionRewrites.h"
#include "monomorph/TemplateMonomorphDefinitionReturnOrchestration.h"
#include "monomorph/rewrites/TemplateMonomorphDefinitionRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExecutionRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionArgumentRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTargetValueRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionRewrite.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphFinalOrchestration.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphMethodTargets.h"
#include "monomorph/TemplateMonomorphTemplateSpecialization.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "helpers/SemanticsHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "monomorph/TemplateMonomorphCoreUtilities.h"
#include "monomorph/TemplateMonomorphSetupUtilities.h"
#include "monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.h"
#include "monomorph/TemplateMonomorphSourceDefinitionSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorPaths.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <sstream>


namespace primec {

bool isSumDefinitionForMonomorphRefresh(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "sum") {
      return true;
    }
  }
  return false;
}

std::string sumPayloadTypeTextForMonomorphRefresh(const Transform &transform) {
  if (transform.templateArgs.empty()) {
    return transform.name;
  }
  return transform.name + "<" + semantics::joinTemplateArgs(transform.templateArgs) + ">";
}

std::string stripGeneratedSumUnitVariantSuffix(std::string name) {
  const size_t overloadSuffix = name.find("__ov");
  if (overloadSuffix != std::string::npos) {
    name.erase(overloadSuffix);
  }
  const size_t specializationSuffix = name.find("__t");
  if (specializationSuffix != std::string::npos) {
    name.erase(specializationSuffix);
  }
  return name;
}

std::string generatedSumUnitVariantName(const Expr &stmt, const Definition &def) {
  if (def.fullPath.find("__t") == std::string::npos || stmt.kind() != Expr::Kind::Call ||
      stmt.isBinding || stmt.name().empty() || !stmt.args().empty() || !stmt.argNames().empty() ||
      !stmt.bodyArguments().empty() || stmt.hasBodyArguments || !stmt.transforms().empty() ||
      !stmt.templateArgs().empty()) {
    return {};
  }
  std::string name = stmt.name();
  if (!name.empty() && name.front() == '/') {
    name.erase(name.begin());
  }
  if (name.find('/') == std::string::npos &&
      name.find("__ov") == std::string::npos &&
      name.find("__t") == std::string::npos) {
    return {};
  }
  const size_t slash = name.find_last_of('/');
  if (slash != std::string::npos) {
    name = name.substr(slash + 1);
  }
  return stripGeneratedSumUnitVariantSuffix(std::move(name));
}

void refreshMonomorphizedSumVariants(Definition &def) {
  if (!isSumDefinitionForMonomorphRefresh(def)) {
    return;
  }

  def.sumVariants.clear();
  def.sumVariants.reserve(def.statements.size());
  for (const auto &stmt : def.statements) {
    if (stmt.isBinding && stmt.transforms().size() == 1) {
      const Transform &payload = stmt.transforms().front();
      def.sumVariants.push_back(SumVariant{
          stmt.name(),
          true,
          payload.name,
          payload.templateArgs,
          sumPayloadTypeTextForMonomorphRefresh(payload),
          def.sumVariants.size(),
          stmt.sourceLine,
          stmt.sourceColumn,
          stmt.semanticNodeId,
      });
      continue;
    }
    const std::string generatedUnitName = generatedSumUnitVariantName(stmt, def);
    if (!generatedUnitName.empty()) {
      def.sumVariants.push_back(SumVariant{
          generatedUnitName,
          false,
          {},
          {},
          {},
          def.sumVariants.size(),
          stmt.sourceLine,
          stmt.sourceColumn,
          stmt.semanticNodeId,
      });
      continue;
    }
    if (stmt.kind() == Expr::Kind::Name && !stmt.name().empty() && stmt.args().empty() &&
        stmt.argNames().empty() && stmt.bodyArguments().empty() && !stmt.hasBodyArguments &&
        stmt.transforms().empty() && stmt.templateArgs().empty()) {
      def.sumVariants.push_back(SumVariant{
          stmt.name(),
          false,
          {},
          {},
          {},
          def.sumVariants.size(),
          stmt.sourceLine,
          stmt.sourceColumn,
          stmt.semanticNodeId,
      });
    }
  }
}

bool isTupleDestructuringIdentifier(std::string_view name) {
  if (name.empty()) {
    return false;
  }
  const auto isStart = [](char c) {
    const unsigned char uc = static_cast<unsigned char>(c);
    return std::isalpha(uc) || c == '_';
  };
  const auto isBody = [](char c) {
    const unsigned char uc = static_cast<unsigned char>(c);
    return std::isalnum(uc) || c == '_';
  };
  if (!isStart(name.front())) {
    return false;
  }
  return std::all_of(name.begin() + 1, name.end(), isBody);
}

bool isPrimitiveTupleDestructuringTypeName(const std::string &name) {
  const std::string normalized = semantics::normalizeBindingTypeName(name);
  return normalized == "auto" || normalized == "int" || normalized == "i32" ||
         normalized == "i64" || normalized == "u64" || normalized == "u8" || normalized == "bool" ||
         normalized == "f32" || normalized == "f64" || normalized == "string";
}

bool isKnownTupleDestructuringBracketEntry(const Transform &transform,
                                           const std::string &namespacePrefix,
                                           const Context &ctx) {
  if (!transform.arguments.empty() || !transform.templateArgs.empty() ||
      isNonTypeTransformName(transform.name) ||
      semantics::isBindingAuxTransformName(transform.name) ||
      isPrimitiveTupleDestructuringTypeName(transform.name) ||
      isBuiltinTemplateContainer(transform.name) ||
      semantics::isRootBuiltinName(transform.name)) {
    return true;
  }
  const std::string resolvedPath =
      resolveNameToPath(transform.name,
                        namespacePrefix,
                        scopedImportAliasesForNamespace(namespacePrefix, ctx),
                        ctx.sourceDefs);
  return ctx.sourceDefs.count(resolvedPath) > 0;
}

bool isStdlibTupleMonomorphPath(std::string_view path) {
  return path == "/std/tuple/tuple" ||
         path.rfind("/std/tuple/tuple__t", 0) == 0;
}

std::string resolveTupleMonomorphBasePath(const std::string &base,
                                          const std::string &namespacePrefix,
                                          const Context &ctx) {
  std::string normalizedBase = semantics::normalizeBindingTypeName(base);
  if (normalizedBase.empty()) {
    return {};
  }
  if (isStdlibTupleMonomorphPath(normalizedBase)) {
    return normalizedBase;
  }
  if (!normalizedBase.empty() && normalizedBase.front() == '/') {
    return {};
  }
  return resolveNameToPath(normalizedBase,
                           namespacePrefix,
                           scopedImportAliasesForNamespace(namespacePrefix, ctx),
                           ctx.sourceDefs);
}

bool extractTupleDestructuringArgsFromTypeText(std::string typeText,
                                               const std::string &namespacePrefix,
                                               const Context &ctx,
                                               bool &borrowedOut,
                                               std::vector<std::string> &tupleArgsOut) {
  borrowedOut = false;
  tupleArgsOut.clear();
  typeText = semantics::normalizeBindingTypeName(std::move(typeText));

  while (true) {
    std::string wrapperBase;
    std::string wrapperArgText;
    if (!semantics::splitTemplateTypeName(typeText, wrapperBase, wrapperArgText)) {
      break;
    }
    wrapperBase = semantics::normalizeBindingTypeName(wrapperBase);
    if (wrapperBase != "Reference" && wrapperBase != "Pointer") {
      break;
    }
    std::vector<std::string> wrapperArgs;
    if (!semantics::splitTopLevelTemplateArgs(wrapperArgText, wrapperArgs) ||
        wrapperArgs.size() != 1) {
      return false;
    }
    borrowedOut = true;
    typeText = semantics::normalizeBindingTypeName(wrapperArgs.front());
  }

  std::string tupleBase;
  std::string tupleArgText;
  if (semantics::splitTemplateTypeName(typeText, tupleBase, tupleArgText)) {
    if (!isStdlibTupleMonomorphPath(
            resolveTupleMonomorphBasePath(tupleBase, namespacePrefix, ctx))) {
      return false;
    }
    if (tupleArgText.empty()) {
      return true;
    }
    return semantics::splitTopLevelTemplateArgs(tupleArgText, tupleArgsOut);
  }

  const std::string tuplePath =
      resolveTupleMonomorphBasePath(typeText, namespacePrefix, ctx);
  if (!isStdlibTupleMonomorphPath(tuplePath)) {
    return false;
  }
  auto defIt = ctx.sourceDefs.find(tuplePath);
  if (defIt == ctx.sourceDefs.end()) {
    return false;
  }
  for (const TemplatePackBinding &packBinding : defIt->second.templatePackBindings) {
    if (packBinding.parameterName == "Ts") {
      tupleArgsOut = packBinding.arguments;
      return true;
    }
  }
  return false;
}

const semantics::BindingInfo *findTupleDestructuringOperandBinding(
    std::string_view name,
    const std::vector<semantics::ParameterInfo> &params,
    const LocalTypeMap &locals) {
  if (auto localIt = locals.find(std::string(name)); localIt != locals.end()) {
    return &localIt->second;
  }
  for (const semantics::ParameterInfo &param : params) {
    if (param.name == name) {
      return &param.binding;
    }
  }
  return nullptr;
}

bool isTupleDestructuringStatementCandidate(const Expr &stmt,
                                            const std::vector<semantics::ParameterInfo> &params,
                                            const LocalTypeMap &locals) {
  return stmt.isBinding && stmt.args().empty() && !stmt.transforms().empty() &&
         !stmt.name().empty() &&
         findTupleDestructuringOperandBinding(stmt.name(), params, locals) != nullptr;
}

Expr makeTupleDestructuringNameExpr(const std::string &name,
                                    const Expr &source) {
  Expr expr;
  expr.setKind(Expr::Kind::Name);
  expr.setName(name);
  expr.setSourceName(name);
  expr.sourceLine = source.sourceLine;
  expr.sourceColumn = source.sourceColumn;
  return expr;
}

Expr makeTupleDestructuringGetExpr(const std::string &receiverName,
                                   size_t index,
                                   const std::vector<std::string> &tupleArgs,
                                   const Expr &source) {
  Expr get;
  get.setKind(Expr::Kind::Call);
  get.setName("/std/tuple/get");
  get.setSourceName(get.name());
  get.sourceLine = source.sourceLine;
  get.sourceColumn = source.sourceColumn;
  get.mutableArgs().push_back(makeTupleDestructuringNameExpr(receiverName, source));
  get.mutableArgNames().push_back(std::nullopt);
  get.mutableTemplateArgs().reserve(tupleArgs.size() + 1);
  get.mutableTemplateArgDetails().reserve(tupleArgs.size() + 1);
  get.mutableTemplateArgs().push_back(std::to_string(index));
  get.mutableTemplateArgDetails().push_back(
      TemplateArgument::integer(get.templateArgs().front(), index));
  for (const std::string &tupleArg : tupleArgs) {
    get.mutableTemplateArgs().push_back(tupleArg);
    get.mutableTemplateArgDetails().push_back(TemplateArgument::type(tupleArg));
  }
  return get;
}

Expr makeTupleDestructuringBindingExpr(const std::string &bindingName,
                                       const std::string &receiverName,
                                       size_t index,
                                       const std::vector<std::string> &tupleArgs,
                                       const Expr &source) {
  Expr binding;
  binding.setKind(Expr::Kind::Call);
  binding.setName(bindingName);
  binding.setSourceName(bindingName);
  // Each binding at its own name's position: the type facts of inferred locals are keyed by position, and bindings
  // that shared the statement's would share one type.
  const Transform &nameEntry = source.transforms()[index];
  const bool hasNamePosition = nameEntry.sourceLine > 0;
  binding.sourceLine = hasNamePosition ? nameEntry.sourceLine : source.sourceLine;
  binding.sourceColumn = hasNamePosition ? nameEntry.sourceColumn : source.sourceColumn;
  binding.isBinding = true;
  Transform autoTransform;
  autoTransform.name = "auto";
  binding.mutableTransforms().push_back(std::move(autoTransform));
  binding.mutableArgs().push_back(
      makeTupleDestructuringGetExpr(receiverName, index, tupleArgs, source));
  binding.mutableArgNames().push_back(std::nullopt);
  return binding;
}

bool tryExpandTupleDestructuringStatement(const Expr &stmt,
                                          const std::vector<semantics::ParameterInfo> &params,
                                          const LocalTypeMap &locals,
                                          const std::string &namespacePrefix,
                                          Context &ctx,
                                          std::string &error,
                                          std::vector<Expr> &expandedOut) {
  expandedOut.clear();
  if (!isTupleDestructuringStatementCandidate(stmt, params, locals)) {
    return true;
  }

  const semantics::BindingInfo *operandBinding =
      findTupleDestructuringOperandBinding(stmt.name(), params, locals);
  if (operandBinding == nullptr) {
    return true;
  }

  bool borrowedOperand = false;
  std::vector<std::string> tupleArgs;
  const bool isTupleOperand = extractTupleDestructuringArgsFromTypeText(
      bindingTypeToString(*operandBinding),
      namespacePrefix,
      ctx,
      borrowedOperand,
      tupleArgs);
  bool hasFreshEntry = false;
  bool hasKnownEntry = false;
  for (const Transform &transform : stmt.transforms()) {
    const bool knownEntry =
        isKnownTupleDestructuringBracketEntry(transform, namespacePrefix, ctx);
    hasKnownEntry = hasKnownEntry || knownEntry;
    hasFreshEntry = hasFreshEntry || !knownEntry;
  }

  if (!hasFreshEntry) {
    return true;
  }
  if (hasKnownEntry) {
    error = "tuple destructuring pattern cannot mix binding names with type or modifier transforms";
    return false;
  }
  if (!isTupleOperand) {
    error = "tuple destructuring operand must have tuple type: " + stmt.name();
    return false;
  }
  if (borrowedOperand) {
    error = "tuple destructuring does not support borrowed tuple operands yet";
    return false;
  }
  if (stmt.transforms().size() != tupleArgs.size()) {
    error = "tuple destructuring arity mismatch: pattern has " +
            std::to_string(stmt.transforms().size()) + " names but tuple has " +
            std::to_string(tupleArgs.size()) + " elements";
    return false;
  }

  std::unordered_set<std::string> names;
  for (const Transform &transform : stmt.transforms()) {
    if (!isTupleDestructuringIdentifier(transform.name)) {
      error = "tuple destructuring binding name must be an identifier: " +
              transform.name;
      return false;
    }
    if (!names.insert(transform.name).second) {
      error = "duplicate tuple destructuring binding name: " + transform.name;
      return false;
    }
    if (findTupleDestructuringOperandBinding(transform.name, params, locals) !=
        nullptr) {
      error = "duplicate binding name: " + transform.name;
      return false;
    }
  }

  expandedOut.reserve(stmt.transforms().size());
  for (size_t index = 0; index < stmt.transforms().size(); ++index) {
    expandedOut.push_back(makeTupleDestructuringBindingExpr(
        stmt.transforms()[index].name, stmt.name(), index, tupleArgs, stmt));
  }
  return true;
}

// `[leftResult rightResult] wait(left, right)` binds the results of several tasks: it splits into a hidden binding of
// the result tuple, `__wait_resultsN{wait(left, right)}`, and the destructuring `[leftResult rightResult]
// __wait_resultsN`, which then expand as any tuple destructuring does (docs/architecture/MultithreadingPrototype.md, Multi-Wait).
bool trySplitWaitDestructuringStatement(const Expr &stmt,
                                        const std::string &namespacePrefix,
                                        const Context &ctx,
                                        size_t ordinal,
                                        std::vector<Expr> &splitOut) {
  splitOut.clear();
  if (stmt.kind() != Expr::Kind::Call || stmt.isBinding || stmt.isMethodCall ||
      stmt.isFieldAccess || stmt.transforms().empty() || stmt.args().size() < 2 ||
      stmt.hasBodyArguments || !stmt.bodyArguments().empty() || !stmt.templateArgs().empty() ||
      !semantics::isSimpleCallName(stmt, "wait")) {
    return false;
  }
  for (const Transform &transform : stmt.transforms()) {
    if (isKnownTupleDestructuringBracketEntry(transform, namespacePrefix, ctx)) {
      return false;
    }
  }
  const std::string tupleName = "__wait_results" + std::to_string(ordinal);

  Expr waitCall = stmt;
  waitCall.mutableTransforms().clear();
  Expr binding;
  binding.setKind(Expr::Kind::Call);
  binding.isBinding = true;
  binding.setName(tupleName);
  binding.setSourceName(tupleName);
  binding.setNamespacePrefix(stmt.namespacePrefix());
  // At the first handle's position: local-auto type facts are keyed by position, and the destructured names take the
  // statement's.
  binding.sourceLine = stmt.args().front().sourceLine;
  binding.sourceColumn = stmt.args().front().sourceColumn;
  binding.mutableArgs().push_back(std::move(waitCall));
  binding.mutableArgNames().push_back(std::nullopt);

  Expr destructuring;
  destructuring.setKind(Expr::Kind::Call);
  destructuring.isBinding = true;
  destructuring.setName(tupleName);
  destructuring.setSourceName(tupleName);
  destructuring.setNamespacePrefix(stmt.namespacePrefix());
  destructuring.sourceLine = stmt.sourceLine;
  destructuring.sourceColumn = stmt.sourceColumn;
  destructuring.mutableTransforms() = stmt.transforms();

  splitOut.push_back(std::move(binding));
  splitOut.push_back(std::move(destructuring));
  return true;
}

bool expandDestructuringStatementAt(std::vector<Expr> &statements,
                                    size_t index,
                                    const std::vector<semantics::ParameterInfo> &params,
                                    const LocalTypeMap &locals,
                                    const std::string &namespacePrefix,
                                    Context &ctx,
                                    std::string &error,
                                    bool &expandedOut) {
  expandedOut = false;
  std::vector<Expr> replacement;
  if (trySplitWaitDestructuringStatement(
          statements[index], namespacePrefix, ctx, ctx.waitDestructuringOrdinal, replacement)) {
    ++ctx.waitDestructuringOrdinal;
  } else if (!tryExpandTupleDestructuringStatement(
                 statements[index], params, locals, namespacePrefix, ctx, error, replacement)) {
    return false;
  }
  if (replacement.empty()) {
    return true;
  }
  statements.erase(statements.begin() + static_cast<std::ptrdiff_t>(index));
  statements.insert(statements.begin() + static_cast<std::ptrdiff_t>(index),
                    std::make_move_iterator(replacement.begin()),
                    std::make_move_iterator(replacement.end()));
  expandedOut = true;
  return true;
}

bool hasTypePackExpansionTransform(const Expr &expr) {
  for (const Transform &transform : expr.transforms()) {
    if (transform.isPackExpansion) {
      return true;
    }
  }
  return false;
}

std::string generatedPackFieldName(const std::string &sourceName,
                                   size_t index) {
  return "__pack_" + sourceName + "_" + std::to_string(index);
}

std::string templateSpecializationBasePath(std::string path) {
  const size_t marker = path.rfind("__t");
  if (marker != std::string::npos) {
    bool allHex = marker + 3 < path.size();
    for (size_t i = marker + 3; i < path.size(); ++i) {
      if (!std::isxdigit(static_cast<unsigned char>(path[i]))) {
        allHex = false;
        break;
      }
    }
    if (allHex) {
      path.erase(marker);
    }
  }
  return path;
}

enum class TypePackBindingExpansionKind {
  StructField,
  Parameter,
  Local,
};

const char *typePackBindingExpansionLabel(TypePackBindingExpansionKind kind) {
  switch (kind) {
    case TypePackBindingExpansionKind::StructField:
      return "field";
    case TypePackBindingExpansionKind::Parameter:
      return "parameter";
    case TypePackBindingExpansionKind::Local:
      return "local";
  }
  return "binding";
}

std::string typePackBindingExpansionPath(const Definition &def,
                                         const Expr &binding,
                                         TypePackBindingExpansionKind kind) {
  if (kind == TypePackBindingExpansionKind::StructField) {
    return def.fullPath + "/" + binding.name();
  }
  return def.fullPath + "(" + binding.name() + ")";
}

bool expandTypePackBindingList(Definition &def,
                               std::vector<Expr> &bindings,
                               TypePackBindingExpansionKind kind,
                               std::string &error) {
  bool hasExpansion = false;
  for (const Expr &binding : bindings) {
    if (hasTypePackExpansionTransform(binding)) {
      hasExpansion = true;
      break;
    }
  }
  if (!hasExpansion) {
    return true;
  }
  std::vector<Expr> expandedBindings;
  expandedBindings.reserve(bindings.size());
  std::unordered_set<std::string> bindingNames;
  bindingNames.reserve(bindings.size());
  for (const Expr &binding : bindings) {
    if (!binding.isBinding) {
      if (hasTypePackExpansionTransform(binding)) {
        error = "type-pack expansion is only supported in binding declarations: " +
                typePackBindingExpansionPath(def, binding, kind);
        return false;
      }
      expandedBindings.push_back(binding);
      continue;
    }
    if (!hasTypePackExpansionTransform(binding)) {
      if (!binding.name().empty()) {
        bindingNames.insert(binding.name());
      }
      expandedBindings.push_back(binding);
      continue;
    }
    const char *label = typePackBindingExpansionLabel(kind);
    size_t packTransformIndex = binding.transforms().size();
    for (size_t tIdx = 0; tIdx < binding.transforms().size(); ++tIdx) {
      if (binding.transforms()[tIdx].isPackExpansion) {
        if (packTransformIndex != binding.transforms().size()) {
          error = std::string("type-pack ") + label +
                  " expansion accepts only one pack transform: " +
                  typePackBindingExpansionPath(def, binding, kind);
          return false;
        }
        packTransformIndex = tIdx;
      }
    }
    const Transform &packTransform = binding.transforms()[packTransformIndex];
    const bool isMappedExpansion =
        !packTransform.templateArgs.empty() && packTransform.arguments.empty();
    if (!isMappedExpansion && kind != TypePackBindingExpansionKind::Parameter &&
        binding.transforms().size() != 1) {
      error = std::string("type-pack ") + label +
              " expansion does not accept modifiers: " +
              typePackBindingExpansionPath(def, binding, kind);
      return false;
    }
    if (!isMappedExpansion &&
        (!packTransform.isPackExpansion || !packTransform.templateArgs.empty() ||
         !packTransform.templateArgDetails.empty() || !packTransform.arguments.empty())) {
      error = std::string("type-pack ") + label + " expansion requires a bare pack parameter: " +
              typePackBindingExpansionPath(def, binding, kind);
      return false;
    }
    if (isMappedExpansion && !packTransform.arguments.empty()) {
      error = std::string("type-pack ") + label +
              " expansion does not accept transform arguments: " +
              typePackBindingExpansionPath(def, binding, kind);
      return false;
    }
    if (!isMappedExpansion && (!binding.args().empty() || !binding.argNames().empty())) {
      error = std::string("type-pack ") + label +
              " expansion does not accept default initializers: " +
              typePackBindingExpansionPath(def, binding, kind);
      return false;
    }
    const TemplatePackBinding *packBinding = nullptr;
    if (isMappedExpansion) {
      std::string lookupError;
      packBinding =
          findMappedPackBindingInTemplateArgs(def,
                                              packTransform.templateArgs,
                                              lookupError,
                                              std::string("type-pack ") + label + " expansion");
      if (!lookupError.empty()) {
        error = std::move(lookupError);
        return false;
      }
      if (packBinding == nullptr) {
        error = std::string("unknown type-pack parameter for ") + label +
                " expansion: " + packTransform.name;
        return false;
      }
    } else {
      packBinding = findTemplatePackBinding(def, packTransform.name);
      if (packBinding == nullptr) {
        error = std::string("unknown type-pack parameter for ") + label +
                " expansion: " + packTransform.name;
        return false;
      }
    }
    const std::string defTemplateBase = templateSpecializationBasePath(def.fullPath);
    for (size_t packIndex = 0; packIndex < packBinding->arguments.size(); ++packIndex) {
      if (!isMappedExpansion && kind == TypePackBindingExpansionKind::StructField &&
          templateSpecializationBasePath(packBinding->arguments[packIndex]) == defTemplateBase) {
        error = "recursive pack-expanded storage not supported: " +
                typePackBindingExpansionPath(def, binding, kind);
        return false;
      }
      Expr expanded = binding;
      expanded.setName(generatedPackFieldName(binding.name(), packIndex));
      expanded.setSourceName(expanded.name());
      if (isMappedExpansion) {
        expanded.mutableTransforms() = binding.transforms();
        Transform &mapped = expanded.mutableTransforms()[packTransformIndex];
        mapped.isPackExpansion = false;
        for (std::string &arg : mapped.templateArgs) {
          arg = substituteIdentifierToken(
              arg, packBinding->parameterName, packBinding->arguments[packIndex]);
        }
        mapped.templateArgDetails.clear();
        for (Expr &initArg : expanded.mutableArgs()) {
          substituteTypeTokenInExpr(
              initArg, packBinding->parameterName, packBinding->arguments[packIndex]);
        }
      } else {
        expanded.mutableTransforms() = binding.transforms();
        Transform &mapped = expanded.mutableTransforms()[packTransformIndex];
        mapped = Transform{};
        mapped.name = packBinding->arguments[packIndex];
      }
      if (!bindingNames.insert(expanded.name()).second) {
        error = std::string("generated type-pack ") + label +
                " conflicts with existing binding: " +
                typePackBindingExpansionPath(def, expanded, kind);
        return false;
      }
      expandedBindings.push_back(std::move(expanded));
    }
  }
  bindings = std::move(expandedBindings);
  return true;
}

bool expandTypePackHelperBindings(Definition &def, std::string &error) {
  if (!expandTypePackBindingList(def, def.parameters, TypePackBindingExpansionKind::Parameter, error)) {
    return false;
  }
  if (isStructDefinition(def)) {
    return expandTypePackBindingList(def, def.statements, TypePackBindingExpansionKind::StructField, error);
  }
  return expandTypePackBindingList(def, def.statements, TypePackBindingExpansionKind::Local, error);
}

bool rejectUnsupportedTypePackStatementExpansions(const Definition &def, std::string &error) {
  if (isStructDefinition(def)) {
    return true;
  }
  for (const Expr &stmt : def.statements) {
    if (hasTypePackExpansionTransform(stmt) && !stmt.isBinding) {
      error = "type-pack expansion is only supported in binding declarations: " + def.fullPath +
              "/" + stmt.name();
      return false;
    }
  }
  return true;
}

namespace {

bool isBareTypeIdentifier(const std::string &name) {
  if (name.empty() || !(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_')) {
    return false;
  }
  for (const char c : name) {
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) {
      return false;
    }
  }
  return true;
}

// The struct or sum a bare type name reaches through the imports (`StringView` after `import /std/text/view/*`) or the
// namespaces around it, as its full path, or empty when the name is not a struct or sum or already resolves where it
// is written.
std::string importedStructPath(const std::string &name, const std::string &namespacePrefix, Context &ctx) {
  if (!isBareTypeIdentifier(name)) {
    return {};
  }
  // A method and the `call` method of a closure are written in a struct's namespace (`/zed/Boss/score`,
  // `/zed/run_job__lambda0/call`) but see the names of the namespaces around that struct: a struct is not a scope of
  // names of its own, so the search continues at the namespace that holds it.
  std::string searchPrefix = namespacePrefix;
  while (true) {
    const std::string path = resolveNameToPath(
        name, searchPrefix, scopedImportAliasesForNamespace(searchPrefix, ctx), ctx.sourceDefs);
    if (path.empty() || path.front() != '/' || path == "/" + name) {
      return {};
    }
    const auto found = ctx.sourceDefs.find(path);
    if (found != ctx.sourceDefs.end() &&
        (isStructDefinition(found->second) || isSumDefinitionForMonomorphRefresh(found->second))) {
      return path;
    }
    const auto owner = ctx.sourceDefs.find(searchPrefix);
    if (owner == ctx.sourceDefs.end() || !isStructDefinition(owner->second)) {
      return {};
    }
    searchPrefix.erase(searchPrefix.find_last_of('/'));
  }
}

void qualifyImportedStructTypes(Expr &expr, const std::string &namespacePrefix, Context &ctx) {
  if (expr.isBinding) {
    for (Transform &transform : expr.mutableTransformsSpan()) {
      if (transform.templateArgs.empty() && transform.arguments.empty()) {
        const std::string path = importedStructPath(transform.name, namespacePrefix, ctx);
        if (!path.empty()) {
          transform.name = path;
        }
      } else if ((transform.name == "Reference" || transform.name == "Pointer") &&
                 transform.templateArgs.size() == 1) {
        // `[Reference<Response>] res`: the borrowed struct, like a bare one. Collection element types keep their
        // spelling, which names the collection's instance.
        const std::string path = importedStructPath(transform.templateArgs.front(), namespacePrefix, ctx);
        if (!path.empty()) {
          transform.templateArgs.front() = path;
        }
      }
    }
  }
  for (Expr &arg : expr.mutableArgsSpan()) {
    qualifyImportedStructTypes(arg, namespacePrefix, ctx);
  }
  for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
    qualifyImportedStructTypes(arg, namespacePrefix, ctx);
  }
}

// Parameter, return, field and local types written with a bare imported struct name get the struct's full path, so
// every later stage sees one spelling.
void qualifyImportedStructTypes(Definition &def, Context &ctx) {
  for (Transform &transform : def.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      const std::string path = importedStructPath(transform.templateArgs.front(), def.namespacePrefix, ctx);
      if (!path.empty()) {
        transform.templateArgs.front() = path;
      }
    }
  }
  for (Expr &param : def.parameters) {
    qualifyImportedStructTypes(param, def.namespacePrefix, ctx);
  }
  // Fields of a struct; the locals of a body keep the spelling they were written with (implicit conversions such as
  // `[Quat] q{Mat3{...}}` look at it).
  if (isStructDefinition(def)) {
    for (Expr &stmt : def.statements) {
      qualifyImportedStructTypes(stmt, def.namespacePrefix, ctx);
    }
  }
}

} // namespace

std::string qualifiedImportedStructTypeText(const std::string &typeText,
                                            const std::string &namespacePrefix,
                                            Context &ctx) {
  const std::string path = importedStructPath(typeText, namespacePrefix, ctx);
  return path.empty() ? typeText : path;
}

// `returnExpr` is a copy of the value of the definition's last top-level return statement. A plain literal there takes
// the declared return type in the statement (a wide literal needs it); the copy follows.
void adoptRetypedReturnLiteral(Definition &def) {
  if (!def.returnExpr.has_value() ||
      (!isAdaptableIntegerLiteral(*def.returnExpr) && !isAdaptableFloatLiteral(*def.returnExpr))) {
    return;
  }
  for (auto it = def.statements.rbegin(); it != def.statements.rend(); ++it) {
    if (it->kind() == Expr::Kind::Call && !it->isBinding && it->name() == "return" &&
        it->args().size() == 1) {
      if (it->args().front().kind() == def.returnExpr->kind()) {
        *def.returnExpr = it->args().front();
      }
      return;
    }
  }
}

bool rewriteDefinition(Definition &def,
                       const SubstMap &mapping,
                       const std::unordered_set<std::string> &allowedParams,
                       Context &ctx,
                       std::string &error) {
  const std::string previousDefinitionPath = ctx.currentDefinitionPath;
  const Definition *previousRewriteDefinition = ctx.currentRewriteDefinition;
  const size_t previousWaitDestructuringOrdinal = ctx.waitDestructuringOrdinal;
  ctx.currentDefinitionPath = def.fullPath;
  ctx.currentRewriteDefinition = &def;
  auto restoreDefinitionPath = [&]() {
    ctx.currentDefinitionPath = previousDefinitionPath;
    ctx.currentRewriteDefinition = previousRewriteDefinition;
    ctx.waitDestructuringOrdinal = previousWaitDestructuringOrdinal;
  };
  if (!rejectUnsupportedTypePackStatementExpansions(def, error) ||
      !expandTypePackHelperBindings(def, error)) {
    restoreDefinitionPath();
    return false;
  }
  if (!isStructDefinition(def) && !expandCtForInStatements(def.statements, def, mapping, error)) {
    restoreDefinitionPath();
    return false;
  }
  if (!rewriteTransforms(def.transforms, mapping, allowedParams, def.namespacePrefix, ctx, error)) {
    restoreDefinitionPath();
    return false;
  }
  qualifyImportedStructTypes(def, ctx);
  const bool allowMathBare = hasMathImport(ctx);
  std::vector<semantics::ParameterInfo> params;
  LocalTypeMap locals;
  const ExperimentalCollectionReturnRewritePlan returnRewritePlan =
      inferExperimentalCollectionReturnRewritePlan(def, mapping, allowedParams, allowMathBare, ctx);
  params.reserve(def.parameters.size());
  locals.reserve(def.parameters.size() + def.statements.size());
  const DefinitionReturnStatementSelection returnStatementSelection =
      determineDefinitionReturnStatementSelection(def);
  if (!rewriteDefinitionParameters(
          def.parameters, mapping, allowedParams, def.namespacePrefix, ctx, error, locals, params, allowMathBare)) {
    restoreDefinitionPath();
    return false;
  }
  // A template parameter substituted with an imported struct's short name (`[Handler mut] h` with `Handler` =
  // `Router` after `import /std/http/*`) gets the full path too.
  for (Expr &param : def.parameters) {
    qualifyImportedStructTypes(param, def.namespacePrefix, ctx);
  }
  if (locals.count("this") == 0) {
    // A struct method sees its receiver as `this`, so `ident(this.field)` can infer from the field's type.
    auto ownerIt = ctx.sourceDefs.find(def.namespacePrefix);
    if (ownerIt != ctx.sourceDefs.end() && ownerIt->second.templateArgs.empty() &&
        isStructDefinition(ownerIt->second)) {
      semantics::BindingInfo thisBinding;
      thisBinding.typeName = def.namespacePrefix;
      for (const Transform &transform : def.transforms) {
        if (transform.name == "mut") {
          thisBinding.isMutable = true;
        }
      }
      locals.emplace("this", std::move(thisBinding));
    }
  }
  ctx.waitDestructuringOrdinal = 0;
  for (size_t stmtIndex = 0; stmtIndex < def.statements.size(); ++stmtIndex) {
    auto &stmt = def.statements[stmtIndex];
    bool expandedDestructuring = false;
    if (!isStructDefinition(def) && !expandDestructuringStatementAt(def.statements,
                                                                    stmtIndex,
                                                                    params,
                                                                    locals,
                                                                    def.namespacePrefix,
                                                                    ctx,
                                                                    error,
                                                                    expandedDestructuring)) {
      restoreDefinitionPath();
      return false;
    }
    if (expandedDestructuring) {
      --stmtIndex;
      continue;
    }
    auto &rewrittenStmt = def.statements[stmtIndex];
    const bool isReturnPathStmt = isDefinitionReturnPathStatement(stmt, stmtIndex, returnStatementSelection);
    if (isReturnPathStmt &&
        !rewriteDefinitionExperimentalReturnConstructors(rewrittenStmt,
                                                         returnRewritePlan,
                                                         locals,
                                                         params,
                                                         mapping,
                                                         allowedParams,
                                                         def.namespacePrefix,
                                                         ctx,
                                                         allowMathBare,
                                                         error)) {
      restoreDefinitionPath();
      return false;
    }
    if (!rewriteExpr(rewrittenStmt, mapping, allowedParams, def.namespacePrefix, ctx, error, locals, params, allowMathBare)) {
      restoreDefinitionPath();
      return false;
    }
    if (isReturnPathStmt &&
        !rewriteDefinitionExperimentalReturnConstructors(rewrittenStmt,
                                                         returnRewritePlan,
                                                         locals,
                                                         params,
                                                         mapping,
                                                         allowedParams,
                                                         def.namespacePrefix,
                                                         ctx,
                                                         allowMathBare,
                                                         error)) {
      restoreDefinitionPath();
      return false;
    }
    recordDefinitionStatementBindingLocal(rewrittenStmt, params, locals, allowMathBare, ctx, locals);
  }
  if (def.returnExpr.has_value()) {
    if (!rewriteDefinitionExperimentalReturnConstructors(*def.returnExpr,
                                                         returnRewritePlan,
                                                         locals,
                                                         params,
                                                         mapping,
                                                         allowedParams,
                                                         def.namespacePrefix,
                                                         ctx,
                                                         allowMathBare,
                                                         error)) {
      restoreDefinitionPath();
      return false;
    }
    if (!rewriteExpr(*def.returnExpr, mapping, allowedParams, def.namespacePrefix, ctx, error, locals, params,
                     allowMathBare)) {
      restoreDefinitionPath();
      return false;
    }
    adoptRetypedReturnLiteral(def);
    if (!rewriteDefinitionExperimentalReturnConstructors(*def.returnExpr,
                                                         returnRewritePlan,
                                                         locals,
                                                         params,
                                                         mapping,
                                                         allowedParams,
                                                         def.namespacePrefix,
                                                         ctx,
                                                         allowMathBare,
                                                         error)) {
      return false;
    }
  }
  refreshMonomorphizedSumVariants(def);
  restoreDefinitionPath();
  return true;
}

} // namespace primec
