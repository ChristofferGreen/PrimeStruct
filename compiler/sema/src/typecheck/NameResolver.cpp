#include "typecheck/NameResolver.h"

namespace primec::semantics {

NameResolver::NameResolver(SemanticValidatorState &state,
                           SemanticDiagnostics &diagnostics,
                           NameResolverHost host)
    : state_(state), diagnostics_(diagnostics), host_(std::move(host)) {
  if (state_.validationPlan != nullptr) {
    for (const auto &importPath : state_.validationPlan->imports.sourceImportPaths) {
      registerMathImport(importPath);
    }
    for (const auto &importPath : state_.validationPlan->imports.programImportPaths) {
      registerMathImport(importPath);
    }
  }
}

void NameResolver::registerMathImport(const std::string &importPath) {
  if (importPath == "/std/math/*") {
    mathImportAll_ = true;
    return;
  }
  if (importPath.rfind("/std/math/", 0) == 0 && importPath.size() > 10) {
    std::string name = importPath.substr(10);
    if (name.find('/') == std::string::npos && name != "*") {
      mathImports_.insert(std::move(name));
    }
  }
}

void NameResolver::invalidateDefinitionIndexes() {
  definitionPathIndex_.clear();
  definitionPathIndexSize_ = static_cast<size_t>(-1);
  definitionFamilyPathIndex_.clear();
  definitionFamilyPathIndexValid_ = false;
  declaredDefinitionPathIndex_.clear();
  declaredDefinitionPathIndexValid_ = false;
  definitionFamilyPathAnswerCache_.clear();
  caseInsensitiveRootStructCache_.clear();
  importedPathCache_.clear();
  caseInsensitiveRootStructCacheSize_ = static_cast<size_t>(-1);
  containerErrorHelperTargetCache_.clear();
}

void NameResolver::resetCallTargetResolutionScratch() {
  callTargetResolutionScratch_.resetArena();
}

} // namespace primec::semantics
