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

bool inferCallTargetBinding(const Expr &bindingExpr,
                            bool allowMathBare,
                            Context &ctx,
                            semantics::BindingInfo &bindingOut);

bool resolveAssignmentTargetBinding(const Expr &target,
                                    const std::vector<semantics::ParameterInfo> &params,
                                    const LocalTypeMap &locals,
                                    bool allowMathBare,
                                    const std::string &namespacePrefix,
                                    Context &ctx,
                                    semantics::BindingInfo &bindingOut);

// The element type of an indexed `array<T>`, `vector<T>`, `args<T>` or `map<K, V>` access such as `items[i]`.
bool resolveIndexedElementBinding(const Expr &target,
                                  const std::vector<semantics::ParameterInfo> &params,
                                  const LocalTypeMap &locals,
                                  bool allowMathBare,
                                  const std::string &namespacePrefix,
                                  Context &ctx,
                                  semantics::BindingInfo &bindingOut);

bool resolveFieldBindingTarget(const Expr &target,
                               const std::vector<semantics::ParameterInfo> &params,
                               const LocalTypeMap &locals,
                               bool allowMathBare,
                               const std::string &namespacePrefix,
                               Context &ctx,
                               semantics::BindingInfo &bindingOut);

bool resolveDereferenceBindingTarget(const Expr &target,
                                     const std::vector<semantics::ParameterInfo> &params,
                                     const LocalTypeMap &locals,
                                     bool allowMathBare,
                                     const std::string &namespacePrefix,
                                     Context &ctx,
                                     semantics::BindingInfo &bindingOut);

bool resolveAssignmentTargetBinding(const Expr &target,
                                    const std::vector<semantics::ParameterInfo> &params,
                                    const LocalTypeMap &locals,
                                    bool allowMathBare,
                                    const std::string &namespacePrefix,
                                    Context &ctx,
                                    semantics::BindingInfo &bindingOut);

} // namespace primec
