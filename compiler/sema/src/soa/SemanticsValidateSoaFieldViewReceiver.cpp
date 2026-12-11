#include "soa/SemanticsValidateSoaFieldViewReceiver.h"

#include "helpers/SemanticsHelpers.h"
#include "soa/SemanticsValidateBuiltinSoaMetadata.h"
#include "soa/SemanticsValidateExperimentalSoaMethodRewrites.h"
#include "soa/SemanticsValidateSoaBindingExtraction.h"

#include <string>
#include <utility>
#include <vector>

namespace primec {

bool isStaticStructField(const Expr &stmt) {
  for (const auto &transform : stmt.transforms()) {
    if (transform.name == "static") {
      return true;
    }
  }
  return false;
}

std::unordered_map<std::string, std::vector<std::string>>
collectSoaStructFieldNames(const Program &program) {
  std::unordered_map<std::string, std::vector<std::string>> structFieldNames;
  for (const Definition &def : program.definitions) {
    if (!semantics::isStructLikeDefinition(def)) {
      continue;
    }
    std::vector<std::string> fieldNames;
    for (const Expr &stmt : def.statements) {
      if (stmt.isBinding && !isStaticStructField(stmt)) {
        fieldNames.push_back(stmt.name());
      }
    }
    if (!fieldNames.empty()) {
      structFieldNames.emplace(def.fullPath, std::move(fieldNames));
    }
  }
  return structFieldNames;
}

std::string resolveSoaFieldViewElementStruct(const SoaFieldViewReceiver &receiver,
                                             const std::string &definitionNamespace,
                                             const std::unordered_set<std::string> &structPaths) {
  const std::string normalizedElemType = semantics::normalizeBindingTypeName(receiver.elementType);
  if (normalizedElemType.empty()) {
    return std::string();
  }
  const Expr &valueExpr = receiver.valueExpr();
  const std::string &lookupNamespace =
      !valueExpr.namespacePrefix().empty() ? valueExpr.namespacePrefix() : definitionNamespace;
  return semantics::resolveStructTypePath(normalizedElemType, lookupNamespace, structPaths);
}

namespace {

// Records in `receiver` whether a type text, seen through any Reference or Pointer wrappers, is an
// internal or experimental SoA storage vector.
void markCanonicalSoaVector(std::string typeText, SoaFieldViewReceiver &receiver) {
  while (true) {
    std::string base;
    std::string argText;
    if (!semantics::splitTemplateTypeName(
            semantics::normalizeBindingTypeName(typeText), base, argText)) {
      base = semantics::normalizeBindingTypeName(typeText);
    } else {
      base = semantics::normalizeBindingTypeName(base);
    }
    if (base == "Reference" || base == "Pointer") {
      std::vector<std::string> args;
      if (!semantics::splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
        return;
      }
      typeText = args.front();
      continue;
    }
    receiver.usesCanonicalSoaVector = semantics::isInternalOrExperimentalSoaStorageTypePath(base);
    return;
  }
}

class FieldViewReceiverResolver {
public:
  FieldViewReceiverResolver(const SoaBindingMap &bindings, const ExperimentalSoaRewriteScope &scope)
      : bindings_(bindings), scope_(scope) {
  }

  std::optional<SoaFieldViewReceiver> resolve(const Expr &receiver) {
    result_.sourceExpr = &receiver;
    if (const auto normalized = normalizeExperimentalSoaBorrowedHelperReceiver(
            receiver,
            bindings_,
            scope_.program.soaCollectionReturnDefinitions,
            scope_.definitionNamespace,
            scope_.program.structPaths);
        normalized.has_value()) {
      resolveNormalizedReceiver(*normalized);
    } else if (receiver.kind() == Expr::Kind::Name) {
      resolveNameReceiver(receiver);
    } else if (receiver.kind() == Expr::Kind::Call && !receiver.isBinding) {
      resolveCallReceiver(receiver);
    }
    if (result_.elementType.empty()) {
      return std::nullopt;
    }
    return std::move(result_);
  }

private:
  void useCanonical(Expr expr) {
    result_.canonicalExpr = std::move(expr);
  }

  void useSource(const Expr &expr) {
    result_.canonicalExpr.reset();
    result_.sourceExpr = &expr;
  }

  bool tryBinding(const semantics::BindingInfo &binding) {
    result_.needsDereference =
        semantics::normalizeBindingTypeName(binding.typeName) == "Reference" ||
        semantics::normalizeBindingTypeName(binding.typeName) == "Pointer";
    markCanonicalSoaVector(binding.typeTemplateArg.empty()
                               ? binding.typeName
                               : binding.typeName + "<" + binding.typeTemplateArg + ">",
                           result_);
    return extractExperimentalSoaVectorElementTypeForFieldViewRewrite(
        binding, scope_.program.specializedSoaVectorElementTypes, result_.elementType);
  }

  std::vector<std::string> candidatePaths(const Expr &callExpr) const {
    return candidatePathsForExprCall(
        callExpr, scope_.definitionNamespace, &scope_.allBindings, &scope_.program.structPaths);
  }

  // The binding of the name in the statements visible at the use, else the one declared anywhere.
  bool tryNameBinding(const std::string &name) {
    auto bindingIt = bindings_.find(name);
    if (bindingIt != bindings_.end() && tryBinding(bindingIt->second)) {
      return true;
    }
    auto allBindingIt = scope_.allBindings.find(name);
    return allBindingIt != scope_.allBindings.end() && tryBinding(allBindingIt->second);
  }

  // The vector a call returns, when some candidate path of the call is a definition that returns one.
  // Returns the path that matched.
  bool tryReturnedCollection(const Expr &callExpr, bool canonicalizeCall) {
    for (const std::string &candidatePath : candidatePaths(callExpr)) {
      auto returnIt = scope_.program.soaCollectionReturnDefinitions.find(candidatePath);
      if (returnIt != scope_.program.soaCollectionReturnDefinitions.end() &&
          tryBinding(returnIt->second)) {
        if (canonicalizeCall) {
          useCanonical(canonicalizeResolvedCallPath(callExpr, candidatePath));
        }
        return true;
      }
    }
    return false;
  }

  bool tryLocationReceiver(const Expr &locationExpr) {
    if (!semantics::isSimpleCallName(locationExpr, "location") || locationExpr.args().size() != 1) {
      return false;
    }
    const Expr &locationTarget = locationExpr.args().front();
    if (locationTarget.kind() == Expr::Kind::Name) {
      if (tryNameBinding(locationTarget.name())) {
        useSource(locationTarget);
        return true;
      }
    } else if (locationTarget.kind() == Expr::Kind::Call && !locationTarget.isBinding) {
      return tryReturnedCollection(locationTarget, true);
    }
    return false;
  }

  // A receiver the borrowed-helper normalization already rewrote.
  void resolveNormalizedReceiver(const Expr &normalized) {
    useCanonical(normalized);
    const Expr *bindingSource = &result_.valueExpr();
    if (bindingSource->kind() == Expr::Kind::Call &&
        semantics::isSimpleCallName(*bindingSource, "dereference") &&
        bindingSource->args().size() == 1) {
      result_.needsDereference = true;
      bindingSource = &bindingSource->args().front();
    }
    if (bindingSource->kind() == Expr::Kind::Name) {
      tryNameBinding(bindingSource->name());
    } else if (bindingSource->kind() == Expr::Kind::Call && !bindingSource->isBinding) {
      tryReturnedCollection(*bindingSource, false);
    }
  }

  void resolveNameReceiver(const Expr &receiver) {
    tryNameBinding(receiver.name());
  }

  // The vector behind `dereference(source)`.
  void resolveDereferencedSource(const Expr &borrowedSource) {
    if (tryLocationReceiver(borrowedSource)) {
      return;
    }
    if (borrowedSource.kind() == Expr::Kind::Name) {
      const std::string &sourceName = borrowedSource.name();
      auto bindingIt = bindings_.find(sourceName);
      if (bindingIt != bindings_.end()) {
        tryBinding(bindingIt->second);
      }
      if (result_.elementType.empty()) {
        auto allBindingIt = scope_.allBindings.find(sourceName);
        if (allBindingIt != scope_.allBindings.end()) {
          tryBinding(allBindingIt->second);
        }
      }
    } else if (borrowedSource.kind() == Expr::Kind::Call && !borrowedSource.isBinding) {
      tryReturnedCollection(borrowedSource, true);
    }
  }

  void resolveCallReceiver(const Expr &receiver) {
    if (!tryLocationReceiver(receiver) && semantics::isSimpleCallName(receiver, "dereference") &&
        receiver.args().size() == 1) {
      resolveDereferencedSource(receiver.args().front());
    }
    if (result_.elementType.empty()) {
      tryReturnedCollection(receiver, true);
    }
  }

  const SoaBindingMap &bindings_;
  const ExperimentalSoaRewriteScope &scope_;
  SoaFieldViewReceiver result_;
};

} // namespace

std::optional<SoaFieldViewReceiver> resolveSoaFieldViewReceiver(
    const Expr &receiver, const SoaBindingMap &bindings, const ExperimentalSoaRewriteScope &scope) {
  return FieldViewReceiverResolver(bindings, scope).resolve(receiver);
}

} // namespace primec
