#pragma once

#include <optional>
#include <string>

#include "helpers/SemanticsHelpers.h"

namespace primec::semantics {

// Returns the display name for a scalar, string, void, or non-scalar ReturnKind,
// or nullptr when the kind is Unknown.
const char *assignKindDisplayName(ReturnKind kind);

// Returns true when `expected` is a software numeric kind (`integer`, `decimal`,
// `complex`) that accepts `actual` without loss.
bool isSoftwareNumericAssignCompatible(ReturnKind expected, ReturnKind actual);

// The diagnostic for `assign(target, value)` when `target` and `value` have known
// incompatible `ReturnKind`s (e.g., mismatched scalars, `string` vs scalar,
// scalar vs `non-scalar`, or `void`). Returns nothing when either kind is `Unknown`,
// when both are `Array` (composite/struct types checked structurally elsewhere),
// or when the kinds are compatible. `targetKind` is what the validator infers for
// the target; when that is unknown (`*this.kept` through a `Reference<T>` field),
// `referenceFieldKind` stands in for it.
std::optional<std::string> assignScalarTypeMismatchMessage(ReturnKind targetKind,
                                                          ReturnKind referenceFieldKind,
                                                          ReturnKind actual);

} // namespace primec::semantics
