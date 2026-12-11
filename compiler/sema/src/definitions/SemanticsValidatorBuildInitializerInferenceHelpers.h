#pragma once

// Helpers shared by the SemanticsValidatorBuildInitializerInference*.cpp units (split out of
// SemanticsValidatorBuildInitializerInference.cpp without changes, TODO-5384).
#include "helpers/SemanticsHelpers.h"
#include "validator/SemanticsValidationTypes.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/CollectionHelperNames.h"
#include <algorithm>
#include <limits>

namespace primec::semantics {

namespace buildInitializerHelpers {
} // namespace buildInitializerHelpers
}  // namespace primec::semantics
