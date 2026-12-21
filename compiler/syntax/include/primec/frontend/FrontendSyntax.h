#pragma once

#include "primec/ast/Ast.h"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec {

bool isSyntaxWildcardImportPath(const std::string &path, std::string &prefixOut);

std::string normalizeSyntaxImportAliasTargetPath(const std::string &path);

// The rule over paths alone: a wildcard import names the definitions directly under its prefix, a plain import names a
// definition that exists. `buildSyntaxImportAliases` and the lowerer (which reads the HIR) both call it.
std::unordered_map<std::string, std::string>
buildImportAliasesFromPaths(const std::vector<std::string> &imports,
                            const std::vector<std::string> &definitionPaths,
                            const std::function<bool(const std::string &)> &definitionExists);

std::unordered_map<std::string, std::string> buildSyntaxImportAliases(
    const std::vector<std::string> &imports,
    const std::vector<Definition> &definitions,
    const std::unordered_map<std::string, const Definition *> &definitionByPath);

} // namespace primec
