#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "monomorph/TemplateMonomorphContext.h"
#include "primec/ast/Ast.h"
#include "helpers/SemanticsHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"

namespace primec {

bool inferCallBindingTypeForMonomorph(const Expr &initializer,
                                      const std::vector<semantics::ParameterInfo> &params,
                                      const LocalTypeMap &locals,
                                      bool allowMathBare,
                                      Context &ctx,
                                      semantics::BindingInfo &infoOut,
                                      bool &handledOut);

} // namespace primec
