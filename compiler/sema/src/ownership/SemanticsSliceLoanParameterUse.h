#pragma once

#include "ownership/SemanticsSliceLoanCallHelpers.h"

#include <string>
#include <unordered_map>

namespace primec::semantics {

// What the slice-loan checker knows about the program, for following a view into a callee's body.
struct SliceLoanProgramView {
  const SliceLoanStructSet &allStructs;
  const SliceLoanCarrierSet &carriers;
  const SliceLoanDefinitionMap &definitions;
  const std::unordered_map<std::string, std::string> *importAliases = nullptr;
};

// Whether `call` (made in `scope`) hands `arg` to a parameter the callee only reads during the call: the callee
// resolves, the parameter is declared with a view type of its own (not a template argument of the callee or of its
// struct, such as the element type of a container's `push`), and the callee's body uses the parameter only as a
// receiver (`key.data`, `key.hashSeeded(seed)`) or passes it on to calls that, in turn, only read it. Any other use
// (a binding, an assignment, a return, an unresolved call) counts as keeping the view.
bool sliceLoanCallOnlyReadsViewArgument(const Expr &call,
                                        const Expr &arg,
                                        const Definition &scope,
                                        const SliceLoanProgramView &program);

} // namespace primec::semantics
