#include "primec/semantics/PurityAssertions.h"
#include "primec/semantics/TestTransform.h"
#include "primec/semantics/SemanticsSummaryTransform.h"
#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"

namespace primec::semantics {
namespace {

bool isSumTransformName(const std::string &name) {
  return name == "sum";
}

bool isSumLayoutTransformName(const std::string &name) {
  return name == "struct" || name == "enum" || name == "pod" || name == "handle" ||
         name == "gpu_lane" || name == "no_padding" || name == "platform_independent_padding";
}

bool isUnsupportedSumPayloadEnvelope(const Transform &transform) {
  return transform.name == "auto" || transform.name == "void" || transform.name == "return" ||
         transform.name == "effects" || transform.name == "capabilities" ||
         transform.name == "on_error" || transform.name == "compute" ||
         transform.name == "workgroup_size" || transform.name == "unsafe" ||
         transform.name == "unsafe_api" || transform.name == "require" || transform.name == "ast" ||
         transform.name == "reflect" || transform.name == "generate" ||
         transform.name == "static" || transform.name == "public" || transform.name == "private" ||
         transform.name == "mut" || transform.name == "copy" || transform.name == "move" ||
         transform.name == "restrict" || transform.name == "align_bytes" ||
         transform.name == "align_kbytes" || isStructTransformName(transform.name);
}

// True when the definition has a `require` (or `ensure`, `postcondition`) clause that is an expression.
bool hasContractClause(const Definition &def, bool postcondition) {
  for (const ContractClause &clause : def.contractClauses) {
    if (clause.postcondition == postcondition) {
      return true;
    }
  }
  return false;
}

// Why `ensure(...)` cannot sit on this definition, or empty: it is a postcondition of a function that returns a
// value, and it names that value `result`, so no parameter may.
std::string ensureTransformDefinitionError(const Definition &def) {
  for (const Transform &transform : def.transforms) {
    if (isStructTransformName(transform.name) || transform.name == "sum" ||
        transform.name == "compute") {
      return "ensure applies to functions that run on the host, not to " + transform.name +
             " definitions: " + def.fullPath;
    }
  }
  for (const Expr &parameter : def.parameters) {
    if (parameter.name() == "result") {
      return "ensure names the returned value `result`, so no parameter of " + def.fullPath +
             " may be called `result`";
    }
  }
  const bool hasMutRefParam =
      std::any_of(def.parameters.begin(), def.parameters.end(), [](const Expr &parameter) {
        bool hasRef = false;
        bool hasMut = false;
        for (const Transform &t : parameter.transforms()) {
          hasRef = hasRef || t.name == "Reference";
          hasMut = hasMut || t.name == "mut";
        }
        return hasRef && hasMut;
      });
  const bool hasModifies = std::any_of(def.transforms.begin(),
                                       def.transforms.end(),
                                       [](const Transform &t) { return t.name == "modifies"; });
  const bool hasProve = std::any_of(def.transforms.begin(),
                                    def.transforms.end(),
                                    [](const Transform &t) { return t.name == "prove"; });
  const bool hasLemma = std::any_of(def.transforms.begin(),
                                    def.transforms.end(),
                                    [](const Transform &t) { return t.name == "lemma"; });
  for (const Transform &transform : def.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        (transform.templateArgs.front() == "void" || transform.templateArgs.front() == "never")) {
      if (transform.templateArgs.front() == "void" &&
          (hasModifies || hasLemma || (hasProve && hasMutRefParam))) {
        continue;
      }
      return "ensure needs a returned value to check, but " + def.fullPath + " returns " +
             transform.templateArgs.front();
    }
  }
  return {};
}

bool isLowerCamelIdentifier(const std::string &name) {
  return !name.empty() && name.front() >= 'a' && name.front() <= 'z';
}

std::string generatedUnitVariantName(const Expr &stmt, const Definition &def) {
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
  if (name.find('/') == std::string::npos && name.find("__ov") == std::string::npos &&
      name.find("__t") == std::string::npos) {
    return {};
  }
  const size_t slash = name.find_last_of('/');
  if (slash != std::string::npos) {
    name = name.substr(slash + 1);
  }
  return stripGeneratedHelperSuffix(std::move(name));
}

std::string sumPayloadTypeTextForBuildTransformValidation(const Transform &payload) {
  if (payload.templateArgs.empty()) {
    return payload.name;
  }
  return payload.name + "<" + joinTemplateArgs(payload.templateArgs) + ">";
}

bool isDirectRecursiveSumPayload(const Definition &def, const Transform &payload) {
  if (!payload.templateArgs.empty()) {
    return false;
  }
  if (payload.name == def.fullPath || payload.name == def.name) {
    return true;
  }
  if (!def.namespacePrefix.empty() && payload.name == def.namespacePrefix + "/" + def.name) {
    return true;
  }
  return false;
}

} // namespace

bool TypeChecker::validateDefinitionBuildTransforms(
    const Definition &def,
    bool isStructHelper,
    bool isLifecycleHelper,
    std::unordered_set<std::string> &explicitStructs,
    std::vector<SemanticDiagnosticRecord> *transformDiagnosticRecords,
    bool &definitionTransformError) {
  definitionTransformError = false;
  std::unordered_set<std::string> seenEffects;
  std::unordered_set<std::string> seenCompileTimeEffects;
  bool sawCapabilities = false;
  bool sawOnError = false;
  bool sawCompute = false;
  bool sawUnsafe = false;
  bool sawRequire = false;
  bool sawEnsure = false;
  bool sawRestrict = false;
  bool sawWorkgroupSize = false;
  bool sawNoPadding = false;
  bool sawPlatformPadding = false;
  bool sawVisibility = false;
  bool isPublic = false;
  bool sawStatic = false;
  bool sawAst = false;
  bool sawReflect = false;
  bool sawGenerate = false;
  bool sawSum = false;
  bool sawCollectionType = false;
  bool sawKeyValueType = false;
  bool sawSendable = false;
  const Transform *firstSummary = nullptr;
  bool hasReturnTransform = false;
  const bool collectTransformDiagnostics =
      transformDiagnosticRecords != nullptr && diagnostics_.shouldCollectStructuredDiagnostics();

  auto addTransformDiagnostic = [&](const std::string &message) -> bool {
    if (!collectTransformDiagnostics) {
      (void)diagnostics_.failDefinitionDiagnostic(def, message);
      return true;
    }
    SemanticDiagnosticRecord record;
    record.message = message;
    if (def.sourceLine > 0 && def.sourceColumn > 0) {
      record.primarySpan.line = def.sourceLine;
      record.primarySpan.column = def.sourceColumn;
      record.primarySpan.endLine = def.sourceLine;
      record.primarySpan.endColumn = def.sourceColumn;
      record.hasPrimarySpan = true;
    }
    SemanticDiagnosticRelatedSpan related;
    related.span.line = def.sourceLine;
    related.span.column = def.sourceColumn;
    related.span.endLine = def.sourceLine;
    related.span.endColumn = def.sourceColumn;
    related.label = "definition: " + def.fullPath;
    record.relatedSpans.push_back(std::move(related));
    diagnostics_.rememberFirstCollectedDiagnosticMessage(message);
    transformDiagnosticRecords->push_back(std::move(record));
    definitionTransformError = true;
    return false;
  };

  for (const auto &transform : def.transforms) {
    if (transform.name == "public" || transform.name == "private") {
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic(transform.name +
                                   " transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic(transform.name + " transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (sawVisibility) {
        if (addTransformDiagnostic("definition visibility transforms are mutually exclusive: " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      sawVisibility = true;
      isPublic = (transform.name == "public");
      continue;
    }
    if (transform.name == "return") {
      hasReturnTransform = true;
    }
    if (isSumTransformName(transform.name)) {
      if (sawSum) {
        if (addTransformDiagnostic("duplicate sum transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawSum = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("sum transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("sum transform does not accept arguments on " + def.fullPath)) {
          return false;
        }
        break;
      }
      continue;
    }
    if (transform.name == "static") {
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("static transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("static transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (sawStatic) {
        if (addTransformDiagnostic("duplicate static transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawStatic = true;
      if (!isStructHelper || isLifecycleHelper) {
        if (addTransformDiagnostic(
                "binding visibility/static transforms are only valid on bindings: " +
                def.fullPath)) {
          return false;
        }
        break;
      }
      continue;
    }
    if (transform.name == "no_padding" || transform.name == "platform_independent_padding") {
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic(transform.name +
                                   " transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic(transform.name + " transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (transform.name == "no_padding") {
        if (sawNoPadding) {
          if (addTransformDiagnostic("duplicate no_padding transform on " + def.fullPath)) {
            return false;
          }
          break;
        }
        sawNoPadding = true;
      } else {
        if (sawPlatformPadding) {
          if (addTransformDiagnostic("duplicate platform_independent_padding transform on " +
                                     def.fullPath)) {
            return false;
          }
          break;
        }
        sawPlatformPadding = true;
      }
      continue;
    }
    if (isBindingQualifierName(transform.name)) {
      if (addTransformDiagnostic(
              "binding visibility/static transforms are only valid on bindings: " + def.fullPath)) {
        return false;
      }
      break;
    }
    if (transform.name == "copy") {
      if (addTransformDiagnostic("copy transform is only supported on bindings and parameters: " +
                                 def.fullPath)) {
        return false;
      }
      break;
    }
    if (transform.name == "move") {
      if (addTransformDiagnostic("move transform is only supported on parameters: " +
                                 def.fullPath)) {
        return false;
      }
      break;
    }
    if (transform.name == "restrict") {
      if (sawRestrict) {
        if (addTransformDiagnostic(
                "duplicate restrict transform; combine predicates into one restrict<...>")) {
          return false;
        }
        break;
      }
      sawRestrict = true;
      if (transform.templateArgs.empty()) {
        if (addTransformDiagnostic("restrict transform requires a template argument on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("restrict transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      continue;
    }
    if (transform.name == "return") {
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("return transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "on_error") {
      if (sawOnError) {
        if (addTransformDiagnostic("duplicate on_error transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawOnError = true;
      if (transform.templateArgs.size() != 2) {
        if (addTransformDiagnostic("on_error requires exactly two template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "compute") {
      if (sawCompute) {
        if (addTransformDiagnostic("duplicate compute transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawCompute = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("compute does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("compute does not accept arguments on " + def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "unsafe" || transform.name == "unsafe_api") {
      if (sawUnsafe) {
        if (addTransformDiagnostic("duplicate unsafe transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawUnsafe = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic(transform.name + " does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic(transform.name + " does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "require") {
      if (sawRequire) {
        if (addTransformDiagnostic(
                "duplicate require transform; combine predicates into one require(...)")) {
          return false;
        }
        break;
      }
      sawRequire = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("require transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (transform.arguments.empty() && !hasContractClause(def, false)) {
        if (addTransformDiagnostic("require transform requires at least one predicate on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "ensure") {
      if (sawEnsure) {
        if (addTransformDiagnostic(
                "duplicate ensure transform; combine predicates into one ensure(...)")) {
          return false;
        }
        break;
      }
      sawEnsure = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("ensure transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (transform.arguments.empty() && !hasContractClause(def, true)) {
        if (addTransformDiagnostic("ensure transform requires at least one predicate on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (const std::string ensureError = ensureTransformDefinitionError(def);
          !ensureError.empty()) {
        if (addTransformDiagnostic(ensureError)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "ast") {
      if (sawAst) {
        if (addTransformDiagnostic("duplicate ast transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawAst = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("ast transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("ast transform does not accept arguments on " + def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "workgroup_size") {
      if (sawWorkgroupSize) {
        if (addTransformDiagnostic("duplicate workgroup_size transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawWorkgroupSize = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("workgroup_size does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (transform.arguments.size() != 3) {
        if (addTransformDiagnostic("workgroup_size requires three arguments on " + def.fullPath)) {
          return false;
        }
        break;
      }
      int value = 0;
      for (const auto &arg : transform.arguments) {
        if (!parsePositiveIntArg(arg, value)) {
          if (addTransformDiagnostic("workgroup_size requires positive integer arguments on " +
                                     def.fullPath)) {
            return false;
          }
          break;
        }
      }
      if (definitionTransformError) {
        break;
      }
    } else if (transform.name == "stack" || transform.name == "heap" ||
               transform.name == "buffer") {
      if (addTransformDiagnostic("placement transforms are not supported: " + def.fullPath)) {
        return false;
      }
      break;
    } else if (transform.name == "effects") {
      if (!validateEffectsTransform(transform, def.fullPath, diagnostics_.error(), true)) {
        if (addTransformDiagnostic(diagnostics_.error())) {
          return false;
        }
        break;
      }
      if (!transform.templateArgs.empty()) {
        for (const auto &effect : transform.arguments) {
          if (!seenCompileTimeEffects.insert(effect).second) {
            if (addTransformDiagnostic("duplicate effects transform on " + def.fullPath)) {
              return false;
            }
            break;
          }
        }
        if (definitionTransformError) {
          break;
        }
        continue;
      }
      for (const auto &effect : transform.arguments) {
        if (!seenEffects.insert(effect).second) {
          if (addTransformDiagnostic("duplicate effects transform on " + def.fullPath)) {
            return false;
          }
          break;
        }
      }
      if (definitionTransformError) {
        break;
      }
    } else if (transform.name == "capabilities") {
      if (sawCapabilities) {
        if (addTransformDiagnostic("duplicate capabilities transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawCapabilities = true;
      if (!validateCapabilitiesTransform(transform, def.fullPath, diagnostics_.error())) {
        if (addTransformDiagnostic(diagnostics_.error())) {
          return false;
        }
        break;
      }
    } else if (transform.name == "align_bytes" || transform.name == "align_kbytes") {
      if (!validateAlignTransform(transform, def.fullPath, diagnostics_.error())) {
        if (addTransformDiagnostic(diagnostics_.error())) {
          return false;
        }
        break;
      }
    } else if (transform.name == "reflect") {
      if (sawReflect) {
        if (addTransformDiagnostic("duplicate reflect transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawReflect = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("reflect transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("reflect transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "generate") {
      if (sawGenerate) {
        if (addTransformDiagnostic("duplicate generate transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawGenerate = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("generate transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (transform.arguments.empty()) {
        if (addTransformDiagnostic("generate transform requires at least one generator on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      std::unordered_set<std::string> seenGenerators;
      for (const auto &generator : transform.arguments) {
        if (!isSupportedReflectionGeneratorName(generator)) {
          if (generator == "ToString") {
            if (addTransformDiagnostic("reflection generator ToString is deferred on " +
                                       def.fullPath +
                                       ": dynamic string construction/runtime support is not "
                                       "available; use DebugPrint")) {
              return false;
            }
            break;
          }
          if (addTransformDiagnostic("unsupported reflection generator on " + def.fullPath + ": " +
                                     generator)) {
            return false;
          }
          break;
        }
        if (!seenGenerators.insert(generator).second) {
          if (addTransformDiagnostic("duplicate reflection generator on " + def.fullPath + ": " +
                                     generator)) {
            return false;
          }
          break;
        }
      }
      if (definitionTransformError) {
        break;
      }
    } else if (transform.name == "summary") {
      const std::string summaryError = summaryTransformError(transform, firstSummary, def.fullPath);
      if (!summaryError.empty()) {
        if (addTransformDiagnostic(summaryError)) {
          return false;
        }
        break;
      }
      firstSummary = &transform;
    } else if (transform.name == "test") {
      const std::string testError = testTransformError(def);
      if (!testError.empty()) {
        if (addTransformDiagnostic(testError)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "pure") {
      const std::string pureError = pureTransformError(def);
      if (!pureError.empty()) {
        if (addTransformDiagnostic(pureError)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "sendable") {
      if (sawSendable) {
        if (addTransformDiagnostic("duplicate sendable transform on " + def.fullPath)) {
          return false;
        }
        break;
      }
      sawSendable = true;
      if (!transform.templateArgs.empty() || !transform.arguments.empty()) {
        if (addTransformDiagnostic("sendable transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (transform.name == "collection_type" || transform.name == "key_value_type") {
      bool &seenCategory =
          transform.name == "collection_type" ? sawCollectionType : sawKeyValueType;
      if (seenCategory) {
        if (addTransformDiagnostic("duplicate " + transform.name + " transform on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      seenCategory = true;
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic(transform.name +
                                   " transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic(transform.name + " transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    } else if (isStructTransformName(transform.name)) {
      if (!transform.templateArgs.empty()) {
        if (addTransformDiagnostic("struct transform does not accept template arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
      if (!transform.arguments.empty()) {
        if (addTransformDiagnostic("struct transform does not accept arguments on " +
                                   def.fullPath)) {
          return false;
        }
        break;
      }
    }
  }
  if (definitionTransformError) {
    return true;
  }
  if (sawSum) {
    if (hasReturnTransform) {
      if (addTransformDiagnostic("sum definitions cannot declare return transforms: " +
                                 def.fullPath)) {
        return false;
      }
      return true;
    }
    if (!def.templateArgs.empty()) {
      if (addTransformDiagnostic("sum definitions do not support template parameters yet: " +
                                 def.fullPath)) {
        return false;
      }
      return true;
    }
    if (!def.parameters.empty()) {
      if (addTransformDiagnostic("sum definitions cannot declare parameters: " + def.fullPath)) {
        return false;
      }
      return true;
    }
    if (def.hasReturnStatement || def.returnExpr.has_value()) {
      if (addTransformDiagnostic("sum definitions cannot declare return statements: " +
                                 def.fullPath)) {
        return false;
      }
      return true;
    }
    for (const auto &transform : def.transforms) {
      if (isSumLayoutTransformName(transform.name)) {
        if (addTransformDiagnostic(
                "sum definitions cannot combine with struct layout transforms: " + def.fullPath)) {
          return false;
        }
        return true;
      }
      if (transform.name == "effects" || transform.name == "capabilities" ||
          transform.name == "compute" || transform.name == "unsafe" ||
          transform.name == "unsafe_api" || transform.name == "on_error" ||
          transform.name == "workgroup_size" || transform.name == "require" ||
          transform.name == "ast" || transform.name == "reflect" || transform.name == "generate") {
        if (addTransformDiagnostic("sum definitions cannot combine with callable transforms: " +
                                   def.fullPath)) {
          return false;
        }
        return true;
      }
    }

    std::unordered_set<std::string> seenVariants;
    for (const auto &stmt : def.statements) {
      const std::string generatedUnitName = generatedUnitVariantName(stmt, def);
      const bool isUnitVariant =
          stmt.kind() == Expr::Kind::Name && !stmt.name().empty() && !stmt.isBinding &&
          stmt.args().empty() && stmt.argNames().empty() && stmt.bodyArguments().empty() &&
          !stmt.hasBodyArguments && stmt.transforms().empty() && stmt.templateArgs().empty();
      if (!stmt.isBinding && !isUnitVariant && generatedUnitName.empty()) {
        if (addTransformDiagnostic(
                "sum variants require one payload envelope or bare unit variant on " +
                def.fullPath)) {
          return false;
        }
        return true;
      }
      const std::string variantName = generatedUnitName.empty() ? stmt.name() : generatedUnitName;
      if (!isLowerCamelIdentifier(variantName)) {
        if (addTransformDiagnostic("sum variant name must be lowerCamelCase: " + def.fullPath +
                                   "/" + variantName)) {
          return false;
        }
        return true;
      }
      if (!seenVariants.insert(variantName).second) {
        if (addTransformDiagnostic("duplicate sum variant: " + variantName + " on " +
                                   def.fullPath)) {
          return false;
        }
        return true;
      }
      if (stmt.args().size() > 0 || stmt.hasBodyArguments || !stmt.argNames().empty()) {
        if (addTransformDiagnostic("sum variants cannot declare initializers yet: " + def.fullPath +
                                   "/" + stmt.name())) {
          return false;
        }
        return true;
      }
      if (isUnitVariant || !generatedUnitName.empty()) {
        continue;
      }
      if (stmt.transforms().size() != 1) {
        if (addTransformDiagnostic("sum variants require exactly one payload envelope on " +
                                   def.fullPath + "/" + stmt.name())) {
          return false;
        }
        return true;
      }
      const Transform &payload = stmt.transforms().front();
      if (!payload.arguments.empty() || isUnsupportedSumPayloadEnvelope(payload)) {
        if (addTransformDiagnostic("unsupported sum payload envelope on " + def.fullPath + "/" +
                                   stmt.name() + ": " + payload.name)) {
          return false;
        }
        return true;
      }
      const std::string payloadTypeText = sumPayloadTypeTextForBuildTransformValidation(payload);
      const Definition *payloadSum =
          isDirectRecursiveSumPayload(def, payload)
              ? &def
              : nameResolver_.resolveSumDefinitionForTypeText(payloadTypeText, def.namespacePrefix);
      if (payloadSum != nullptr && payloadSum->fullPath == def.fullPath) {
        if (addTransformDiagnostic("recursive sum payload is unsupported on " + def.fullPath + "/" +
                                   stmt.name())) {
          return false;
        }
        return true;
      }
    }
  }
  if (sawWorkgroupSize && !sawCompute) {
    bool hasCompute = false;
    for (const auto &transform : def.transforms) {
      if (transform.name == "compute") {
        hasCompute = true;
        break;
      }
    }
    if (!hasCompute) {
      if (addTransformDiagnostic("workgroup_size is only valid on compute definitions: " +
                                 def.fullPath)) {
        return false;
      }
      return true;
    }
  }
  if (sawNoPadding && sawPlatformPadding) {
    if (addTransformDiagnostic(
            "no_padding and platform_independent_padding are mutually exclusive on " +
            def.fullPath)) {
      return false;
    }
    return true;
  }

  bool isStruct = false;
  bool hasPod = false;
  bool hasHandle = false;
  bool hasGpuLane = false;
  for (const auto &transform : def.transforms) {
    if (transform.name == "return" || transform.name == "namespace") {
      hasReturnTransform = true;
    }
    if (transform.name == "pod") {
      hasPod = true;
    } else if (transform.name == "handle") {
      hasHandle = true;
    } else if (transform.name == "gpu_lane") {
      hasGpuLane = true;
    }
    if (isStructTransformName(transform.name)) {
      isStruct = true;
    }
  }
  if (hasPod && (hasHandle || hasGpuLane)) {
    if (addTransformDiagnostic("pod definitions cannot be tagged as handle or gpu_lane: " +
                               def.fullPath)) {
      return false;
    }
    return true;
  }
  if (hasHandle && hasGpuLane) {
    if (addTransformDiagnostic("handle definitions cannot be tagged as gpu_lane: " +
                               def.fullPath)) {
      return false;
    }
    return true;
  }
  bool isFieldOnlyStruct = false;
  if (!sawSum && !isStruct && !hasReturnTransform && def.parameters.empty() &&
      !def.hasReturnStatement && !def.returnExpr.has_value()) {
    isFieldOnlyStruct = true;
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding) {
        isFieldOnlyStruct = false;
        break;
      }
    }
  }
  if (isStruct || isFieldOnlyStruct) {
    state_.structNames.insert(def.fullPath);
  }
  if ((sawReflect || sawGenerate) && !isStruct && !isFieldOnlyStruct) {
    if (addTransformDiagnostic("reflection transforms are only valid on struct definitions: " +
                               def.fullPath)) {
      return false;
    }
    return true;
  }
  // `[sendable]` is an unchecked promise that a struct's pointers are owned (docs/architecture/MultithreadingPrototype.md, Sendable
  // Values): outside the stdlib it needs `unsafe` on the same definition.
  if (sawSendable && !isStruct && !isFieldOnlyStruct) {
    if (addTransformDiagnostic("sendable transform is only valid on struct definitions: " +
                               def.fullPath)) {
      return false;
    }
    return true;
  }
  if (sawSendable && !sawUnsafe && def.fullPath.rfind("/std/", 0) != 0) {
    if (addTransformDiagnostic("sendable transform outside the stdlib requires unsafe on " +
                               def.fullPath)) {
      return false;
    }
    return true;
  }
  if ((sawCollectionType || sawKeyValueType) && !isStruct && !isFieldOnlyStruct) {
    if (addTransformDiagnostic(
            "collection category transforms are only valid on struct definitions: " +
            def.fullPath)) {
      return false;
    }
    return true;
  }
  if (isStruct) {
    explicitStructs.insert(def.fullPath);
    if (hasReturnTransform) {
      if (addTransformDiagnostic("struct definitions cannot declare return types: " +
                                 def.fullPath)) {
        return false;
      }
      return true;
    }
    if (def.hasReturnStatement) {
      if (addTransformDiagnostic("struct definitions cannot contain return statements: " +
                                 def.fullPath)) {
        return false;
      }
      return true;
    }
    if (def.returnExpr.has_value()) {
      if (addTransformDiagnostic("struct definitions cannot return a value: " + def.fullPath)) {
        return false;
      }
      return true;
    }
    if (!def.parameters.empty()) {
      if (addTransformDiagnostic("struct definitions cannot declare parameters: " + def.fullPath)) {
        return false;
      }
      return true;
    }
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding) {
        if (addTransformDiagnostic("struct definitions may only contain field bindings: " +
                                   def.fullPath)) {
          return false;
        }
        return true;
      }
    }
  }
  if (isStruct || isFieldOnlyStruct) {
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding) {
        continue;
      }
      bool fieldHasHandle = false;
      bool fieldHasGpuLane = false;
      bool fieldHasPod = false;
      for (const auto &transform : stmt.transforms()) {
        if (transform.name == "handle") {
          fieldHasHandle = true;
        } else if (transform.name == "pod") {
          fieldHasPod = true;
        } else if (transform.name == "gpu_lane") {
          fieldHasGpuLane = true;
        }
      }
      if (hasPod && (fieldHasHandle || fieldHasGpuLane)) {
        if (addTransformDiagnostic("pod definitions cannot contain handle or gpu_lane fields: " +
                                   def.fullPath)) {
          return false;
        }
        return true;
      }
      if (fieldHasPod && fieldHasHandle) {
        if (addTransformDiagnostic("fields cannot be tagged as pod and handle: " + def.fullPath)) {
          return false;
        }
        return true;
      }
      if (fieldHasPod && fieldHasGpuLane) {
        if (addTransformDiagnostic("fields cannot be tagged as pod and gpu_lane: " +
                                   def.fullPath)) {
          return false;
        }
        return true;
      }
      if (fieldHasHandle && fieldHasGpuLane) {
        if (addTransformDiagnostic("fields cannot be tagged as handle and gpu_lane: " +
                                   def.fullPath)) {
          return false;
        }
        return true;
      }
    }
  }
  if (isPublic) {
    state_.publicDefinitions.insert(def.fullPath);
  }
  return true;
}

} // namespace primec::semantics
