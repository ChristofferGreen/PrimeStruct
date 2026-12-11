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
#include "helpers/StdlibCollectionSurfaceHelpers.h"

namespace primec {

ResolvedType resolveTypeStringImpl(std::string input,
                                   const SubstMap &mapping,
                                   const std::unordered_set<std::string> &allowedParams,
                                   const std::string &namespacePrefix,
                                   Context &ctx,
                                   std::string &error,
                                   std::unordered_set<std::string> &substitutionStack);

bool splitTypePackExpansionText(const std::string &input, std::string &packNameOut);

bool splitTypePackIndexText(const std::string &input,
                            std::string &packNameOut,
                            std::string &indexTextOut);

bool parseUnsignedTemplateIndex(std::string_view text, uint64_t &valueOut);

bool resolveTemplateIndexText(const std::string &indexText,
                              const SubstMap &mapping,
                              uint64_t &indexOut);

const TemplatePackBinding *findTemplatePackBinding(const Definition &def,
                                                   const std::string &name);

const TemplatePackBinding *findTemplatePackBindingForCurrentDefinition(const Context &ctx,
                                                                       const std::string &name);

bool appendResolvedTemplateArg(const std::string &arg,
                               const SubstMap &mapping,
                               const std::unordered_set<std::string> &allowedParams,
                               const std::string &namespacePrefix,
                               Context &ctx,
                               std::string &error,
                               std::unordered_set<std::string> &substitutionStack,
                               std::vector<std::string> &resolvedArgs,
                               bool &allConcrete);

bool resolveTemplateArgumentList(std::vector<std::string> &args,
                                 const SubstMap &mapping,
                                 const std::unordered_set<std::string> &allowedParams,
                                 const std::string &namespacePrefix,
                                 Context &ctx,
                                 std::string &error,
                                 bool &allConcreteOut);

// The arguments of a `Function` type with every struct written with its path, so the instance does not depend on how a
// struct was spelled (bare through an import, or with its path).
void writeFunctionTypeArgumentPathsOut(std::vector<std::string> &args,
                                       const std::string &namespacePrefix,
                                       const Context &ctx);

bool isRequirementSubstitutionIdentChar(char ch);

std::string rewriteRequirementArgumentText(const std::string &text,
                                           const SubstMap &mapping);

ResolvedType resolveTypeStringImpl(std::string input,
                                   const SubstMap &mapping,
                                   const std::unordered_set<std::string> &allowedParams,
                                   const std::string &namespacePrefix,
                                   Context &ctx,
                                   std::string &error,
                                   std::unordered_set<std::string> &substitutionStack);

// The path of a struct a template argument names without its namespace, when only its own namespace sees it.
bool isUnqualifiedStructArgument(const std::string &text,
                                 const std::string &arg,
                                 const SubstMap &mapping,
                                 const std::unordered_set<std::string> &allowedParams);
std::string qualifyStructArgument(const std::string &text,
                                  const std::string &namespacePrefix,
                                  const Context &ctx);

ResolvedType resolveTypeString(std::string input,
                               const SubstMap &mapping,
                               const std::unordered_set<std::string> &allowedParams,
                               const std::string &namespacePrefix,
                               Context &ctx,
                               std::string &error);

bool rewriteTransforms(std::vector<Transform> &transforms,
                       const SubstMap &mapping,
                       const std::unordered_set<std::string> &allowedParams,
                       const std::string &namespacePrefix,
                       Context &ctx,
                       std::string &error);

std::string resolveCalleePath(const Expr &expr,
                              const std::string &namespacePrefix,
                              const Context &ctx,
                              const LocalTypeMap *locals = nullptr,
                              const std::vector<semantics::ParameterInfo> *params = nullptr);

} // namespace primec
