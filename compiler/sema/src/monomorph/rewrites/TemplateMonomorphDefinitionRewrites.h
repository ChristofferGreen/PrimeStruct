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

bool isSumDefinitionForMonomorphRefresh(const Definition &def);

std::string sumPayloadTypeTextForMonomorphRefresh(const Transform &transform);

std::string stripGeneratedSumUnitVariantSuffix(std::string name);

std::string generatedSumUnitVariantName(const Expr &stmt, const Definition &def);

void refreshMonomorphizedSumVariants(Definition &def);

bool isTupleDestructuringIdentifier(std::string_view name);

bool isPrimitiveTupleDestructuringTypeName(const std::string &name);

bool isKnownTupleDestructuringBracketEntry(const Transform &transform,
                                           const std::string &namespacePrefix,
                                           const Context &ctx);

bool isStdlibTupleMonomorphPath(std::string_view path);

std::string resolveTupleMonomorphBasePath(const std::string &base,
                                          const std::string &namespacePrefix,
                                          const Context &ctx);

bool extractTupleDestructuringArgsFromTypeText(std::string typeText,
                                               const std::string &namespacePrefix,
                                               const Context &ctx,
                                               bool &borrowedOut,
                                               std::vector<std::string> &tupleArgsOut);

const semantics::BindingInfo *findTupleDestructuringOperandBinding(
    std::string_view name,
    const std::vector<semantics::ParameterInfo> &params,
    const LocalTypeMap &locals);

bool isTupleDestructuringStatementCandidate(const Expr &stmt,
                                            const std::vector<semantics::ParameterInfo> &params,
                                            const LocalTypeMap &locals);

Expr makeTupleDestructuringNameExpr(const std::string &name,
                                    const Expr &source);

Expr makeTupleDestructuringGetExpr(const std::string &receiverName,
                                   size_t index,
                                   const std::vector<std::string> &tupleArgs,
                                   const Expr &source);

Expr makeTupleDestructuringBindingExpr(const std::string &bindingName,
                                       const std::string &receiverName,
                                       size_t index,
                                       const std::vector<std::string> &tupleArgs,
                                       const Expr &source);

bool tryExpandTupleDestructuringStatement(const Expr &stmt,
                                          const std::vector<semantics::ParameterInfo> &params,
                                          const LocalTypeMap &locals,
                                          const std::string &namespacePrefix,
                                          Context &ctx,
                                          std::string &error,
                                          std::vector<Expr> &expandedOut);

bool trySplitWaitDestructuringStatement(const Expr &stmt,
                                        const std::string &namespacePrefix,
                                        const Context &ctx,
                                        size_t ordinal,
                                        std::vector<Expr> &splitOut);

// Expands the tuple destructuring `[a b] pair` or the destructured multi-wait `[a b] wait(x, y)` that is the statement
// at `index` of `statements` (the statements of a definition's body, of a block, of a loop or of a lambda) into the
// bindings it stands for. `expandedOut` tells whether the statement was replaced; the replacement starts at `index`.
bool expandDestructuringStatementAt(std::vector<Expr> &statements,
                                    size_t index,
                                    const std::vector<semantics::ParameterInfo> &params,
                                    const LocalTypeMap &locals,
                                    const std::string &namespacePrefix,
                                    Context &ctx,
                                    std::string &error,
                                    bool &expandedOut);

bool hasTypePackExpansionTransform(const Expr &expr);

std::string generatedPackFieldName(const std::string &sourceName,
                                   size_t index);

std::string templateSpecializationBasePath(std::string path);

enum class TypePackBindingExpansionKind;

const char *typePackBindingExpansionLabel(TypePackBindingExpansionKind kind);

std::string typePackBindingExpansionPath(const Definition &def,
                                         const Expr &binding,
                                         TypePackBindingExpansionKind kind);

bool expandTypePackBindingList(Definition &def,
                               std::vector<Expr> &bindings,
                               TypePackBindingExpansionKind kind,
                               std::string &error);

bool expandTypePackHelperBindings(Definition &def, std::string &error);

bool rejectUnsupportedTypePackStatementExpansions(const Definition &def, std::string &error);

std::string substituteIdentifierToken(const std::string &input,
                                      const std::string &target,
                                      const std::string &replacement);

void substituteTypeTokenInExpr(Expr &expr,
                               const std::string &target,
                               const std::string &replacement);

const TemplatePackBinding *
findMappedPackBindingInTemplateArgs(const Definition &def,
                                    const std::vector<std::string> &templateArgs,
                                    std::string &error,
                                    const std::string &contextLabel);

bool expandCtForInStatements(std::vector<Expr> &statements,
                             const Definition &def,
                             const SubstMap &mapping,
                             std::string &error);

// A bare type name that reaches an imported struct (`StringView`) as its full path; any other text unchanged.
std::string qualifiedImportedStructTypeText(const std::string &typeText,
                                            const std::string &namespacePrefix,
                                            Context &ctx);

bool rewriteDefinition(Definition &def,
                       const SubstMap &mapping,
                       const std::unordered_set<std::string> &allowedParams,
                       Context &ctx,
                       std::string &error);

} // namespace primec
