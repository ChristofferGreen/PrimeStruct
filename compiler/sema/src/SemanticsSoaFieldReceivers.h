#pragma once

// A SoA vector held in a struct field (`cloud.items`, `scene.cloud.items`) as the receiver of a soa
// method. The method rewrite that turns `values.push(x)` on a soa binding into a call of the stdlib
// soa `push` helper asks this component whether a field access reads a SoA field, so
// `cloud.items.push(x)` takes the same helper.

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "helpers/SemanticsHelpers.h"
#include "primec/semantics/Semantics.h"

namespace primec {

class SoaFieldReceivers {
public:
  using BindingMap = std::unordered_map<std::string, semantics::BindingInfo>;

  // Collects the fields of the structs in `structPaths` that hold a SoA vector, directly or through
  // a struct field.
  SoaFieldReceivers(const Program &program, const std::unordered_set<std::string> &structPaths);

  // Records `binding` (a parameter or binding statement) in `holders` when it holds, or is a
  // Reference or Pointer to, a struct with a SoA field; forgets the name otherwise, so an inner
  // binding of another type shadows an outer holder.
  void trackHolder(const Expr &binding,
                   const std::string &definitionNamespace,
                   BindingMap &holders) const;

  // Records `this` in `holders` when the definition is a method of a holder struct, whose path is
  // the definition's namespace.
  void trackThis(const std::string &definitionNamespace, BindingMap &holders) const;

  // The SoA binding of the field `receiver` reads, when it is a field access on a holder binding
  // (or on a struct field of one).
  std::optional<semantics::BindingInfo> findSoaField(const Expr &receiver,
                                                     const BindingMap &holders) const;

private:
  // The struct path of the field `receiver` reads, or of the holder binding it names.
  std::string holderStructPath(const Expr &receiver, const BindingMap &holders) const;

  const std::unordered_set<std::string> &structPaths_;
  // Holder struct path -> field name -> field binding; a struct field names its struct by full path.
  std::unordered_map<std::string, BindingMap> holderFields_;
};

} // namespace primec
