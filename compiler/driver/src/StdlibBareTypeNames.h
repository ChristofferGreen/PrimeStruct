#pragma once

#include "primec/ast/Ast.h"
#include "primec/frontend/ExpandedSource.h"

namespace primec {

// A stdlib definition sees the names its own file imports. When a program loads several stdlib modules that export
// the same bare type name (`/std/html/Writer` and `/std/json/Writer`), the merged imports cannot tell which one a
// stdlib file means, so each bare type name in a stdlib definition that more than one loaded module exports gets the
// full path of the one its file imports. User definitions are left alone.
void qualifyStdlibBareTypeNames(Program &program, const ExpandedSource &expandedSource);

} // namespace primec
