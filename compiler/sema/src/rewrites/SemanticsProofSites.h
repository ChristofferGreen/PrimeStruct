#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>

#include "primec/ast/Ast.h"

namespace primec::semantics {

// What the validator learns that proof erasure cannot work out from the AST alone: which definition a call reaches
// (a method call names no path until the validator has typed its receiver) and which field access reads a ghost
// field. The validator notes a site while it validates the call or access; `eraseProofConstructs` reads the sites
// after validation. A site is keyed by the definition it is in, the source position and the name, as the vector
// element places are (`SemanticsVectorElementPlaces.h`).
class ProofSites {
public:
  struct Callee {
    std::string path;
    // The callee is a method with an implicit `this`: the first argument of the call is its receiver.
    bool implicitThis = false;
  };
  // `call` reaches `callee` (a function, a method or a struct whose construction the call is).
  void noteCall(const std::string &definitionPath, const Expr &call, Callee callee);
  // `access` reads the ghost field of a struct.
  void noteGhostFieldAccess(const std::string &definitionPath, const Expr &access);
  // The definition `call` reaches, or null for a call that was not noted.
  const Callee *calleeOf(const std::string &definitionPath, const Expr &call) const;
  bool isGhostFieldAccess(const std::string &definitionPath, const Expr &access) const;
  bool empty() const {
    return callees_.empty() && ghostFieldAccesses_.empty();
  }
  void merge(const ProofSites &other);

private:
  std::unordered_map<std::string, Callee> callees_;
  std::unordered_set<std::string> ghostFieldAccesses_;
};

// Whether a struct field statement carries `[ghost]`.
bool isGhostField(const Expr &field);

// Whether `def` has a ghost parameter or, for a struct, a ghost field: what makes a call of it a site worth noting.
bool definitionHasGhost(const Definition &def);

} // namespace primec::semantics
