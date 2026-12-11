#pragma once

#include "helpers/SemanticsHelpers.h"
#include "primec/ast/Ast.h"

#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::semantics {

using SliceLoanStructSet = std::unordered_set<std::string>;
using SliceLoanCarrierSet = std::unordered_set<std::string>;
using SliceLoanDefinitionMap = std::unordered_map<std::string, const Definition *>;

std::string sliceLoanLeafName(const std::string &name);
std::string sliceLoanTypeLeafName(const std::string &name);

bool isSliceLoanStructDef(const Definition &def);
bool sliceLoanDefHasTransform(const Definition &def, std::string_view name);
bool sliceLoanParamHasTransform(const Expr &param, std::string_view name);
std::string stripSliceLoanTemplateArgs(const std::string &typeName);

std::string
resolveSliceLoanStructPath(const std::string &typeName,
                           const std::string &namespacePrefix,
                           const SliceLoanStructSet &allStructs,
                           const std::unordered_map<std::string, std::string> *importAliases);

bool isSliceLoanViewTypeName(const std::string &typeName,
                             const std::string &namespacePrefix,
                             const SliceLoanCarrierSet &carriers,
                             const SliceLoanStructSet &allStructs,
                             const std::unordered_map<std::string, std::string> *importAliases);

bool isSliceLoanViewBinding(const Expr &expr,
                            const std::string &namespacePrefix,
                            const SliceLoanCarrierSet &carriers,
                            const SliceLoanStructSet &allStructs,
                            const std::unordered_map<std::string, std::string> *importAliases);

bool isSliceLoanViewReturnType(const std::vector<Transform> &transforms,
                               const std::string &namespacePrefix,
                               const SliceLoanCarrierSet &carriers,
                               const SliceLoanStructSet &allStructs,
                               const std::unordered_map<std::string, std::string> *importAliases);

void collectSliceLoanCarriers(const Program &program,
                              const std::unordered_map<std::string, std::string> *importAliases,
                              SliceLoanStructSet &allStructsOut,
                              SliceLoanCarrierSet &carriersOut);

bool isSliceLoanMutatingName(const std::string &name);
bool isSliceLoanElementRead(const Expr &expr);
const Expr *sliceLoanPlaceBase(const Expr &expr);
const Expr *sliceLoanDirectPlaceBase(const Expr &expr);

bool sliceLoanMutatesRoot(const Expr &expr, const std::string &root);

struct SliceLoanMappedCallArgs {
  const Expr *implicitThisArg = nullptr;
  std::vector<const Expr *> ordered;
  std::vector<const Expr *> packed;
  size_t packedParamIndex = 0;
};

bool sliceLoanCalleeHasImplicitThis(const Definition &callee, const SliceLoanStructSet &allStructs);
bool mapSliceLoanCallArguments(const Expr &expr,
                               const Definition &callee,
                               const SliceLoanStructSet &allStructs,
                               SliceLoanMappedCallArgs &out);
const Definition *resolveSliceLoanCallDefinition(const Expr &expr,
                                                 const std::string &scopeNamespace,
                                                 const SliceLoanDefinitionMap &definitions);

bool sliceLoanPassesToMutableParameter(const Expr &expr,
                                       const std::string &root,
                                       const std::string &scopeNamespace,
                                       const SliceLoanStructSet &allStructs,
                                       const SliceLoanDefinitionMap &definitions);

} // namespace primec::semantics
