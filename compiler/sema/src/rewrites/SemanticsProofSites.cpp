#include "rewrites/SemanticsProofSites.h"

#include "primec/semantics/StructLikeDefinition.h"

#include <algorithm>
#include <utility>

namespace primec::semantics {

namespace {

bool hasGhostTransform(const Expr &expr) {
  return std::any_of(expr.transforms().begin(),
                     expr.transforms().end(),
                     [](const Transform &transform) { return transform.name == "ghost"; });
}

std::string siteKey(const std::string &definitionPath, const Expr &expr) {
  return definitionPath + "@" + std::to_string(expr.sourceLine) + ":" +
         std::to_string(expr.sourceColumn) + ":" + expr.name();
}

} // namespace

void ProofSites::noteCall(const std::string &definitionPath, const Expr &call, Callee callee) {
  callees_[siteKey(definitionPath, call)] = std::move(callee);
}

void ProofSites::noteGhostFieldAccess(const std::string &definitionPath, const Expr &access) {
  ghostFieldAccesses_.insert(siteKey(definitionPath, access));
}

const ProofSites::Callee *ProofSites::calleeOf(const std::string &definitionPath,
                                               const Expr &call) const {
  const auto found = callees_.find(siteKey(definitionPath, call));
  return found == callees_.end() ? nullptr : &found->second;
}

bool ProofSites::isGhostFieldAccess(const std::string &definitionPath, const Expr &access) const {
  return ghostFieldAccesses_.count(siteKey(definitionPath, access)) > 0;
}

void ProofSites::merge(const ProofSites &other) {
  callees_.insert(other.callees_.begin(), other.callees_.end());
  ghostFieldAccesses_.insert(other.ghostFieldAccesses_.begin(), other.ghostFieldAccesses_.end());
}

bool isGhostField(const Expr &field) {
  return field.isBinding && hasGhostTransform(field);
}

bool definitionHasGhost(const Definition &def) {
  if (std::any_of(def.parameters.begin(), def.parameters.end(), hasGhostTransform)) {
    return true;
  }
  return isStructLikeDefinition(def) &&
         std::any_of(def.statements.begin(), def.statements.end(), isGhostField);
}

} // namespace primec::semantics
