#pragma once

// Precompiled header for the semantics translation units (TODO-5352). It only
// bundles stable STL and helper headers rather than the mutable component
// headers so editing a single semantic component header does not trigger a full
// PCH rebuild.
#include "helpers/SemanticsHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/semantics/Semantics.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <algorithm>
#include <cctype>
#include <sstream>
