#pragma once

#include <string>
#include <unordered_map>

#include "primec/semantics/Semantics.h"

namespace primec::semantics {

// Lexical borrow checking for slices and text views (docs/spec/strings-and-views.md, Borrowing): a view bound from a
// local owner is a loan on that owner until the view's last use in its block.
bool validateSliceLoans(
    const Program &program,
    std::string &error,
    const std::unordered_map<std::string, std::string> *importAliases = nullptr);

} // namespace primec::semantics
