#pragma once

// The receiver lookup the experimental SoA field-view passes share. A field view such as `x(points)`
// or `x(points)[i]` names an SoA vector by a binding, a call that returns one, `location(...)` of
// either, or a dereference of one; this finds the vector, its element type and how to spell it again.

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "soa/SemanticsValidateSoaRewriteSupport.h"
#include "primec/semantics/Semantics.h"

namespace primec {

struct SoaFieldViewReceiver {
  std::string elementType;
  // The receiver is a Reference or Pointer to the SoA vector.
  bool needsDereference = false;
  // The receiver is a vector of the internal or experimental SoA storage type.
  bool usesCanonicalSoaVector = false;

  // The expression that names the vector: the original receiver, a part of it, or a canonicalized copy.
  const Expr &valueExpr() const {
    return canonicalExpr.has_value() ? *canonicalExpr : *sourceExpr;
  }

  std::optional<Expr> canonicalExpr;
  const Expr *sourceExpr = nullptr;
};

// The SoA vector that `receiver` evaluates to, or nullopt when it is not one with a known element type.
std::optional<SoaFieldViewReceiver> resolveSoaFieldViewReceiver(
    const Expr &receiver, const SoaBindingMap &bindings, const ExperimentalSoaRewriteScope &scope);

// Whether a struct body statement is a `[static]` binding, which is not a per-element field.
bool isStaticStructField(const Expr &stmt);

// The names of the non-static fields of each struct, in declaration order, by struct path.
std::unordered_map<std::string, std::vector<std::string>>
collectSoaStructFieldNames(const Program &program);

// The path of the struct that `elementType` names from `receiver`'s namespace, or empty.
std::string resolveSoaFieldViewElementStruct(const SoaFieldViewReceiver &receiver,
                                             const std::string &definitionNamespace,
                                             const std::unordered_set<std::string> &structPaths);

} // namespace primec
