#include "primec/frontend/FrontendSyntax.h"

namespace primec {

bool isSyntaxWildcardImportPath(const std::string &path, std::string &prefixOut) {
  if (path.size() >= 2 && path.compare(path.size() - 2, 2, "/*") == 0) {
    prefixOut = path.substr(0, path.size() - 2);
    return true;
  }
  if (path.find('/', 1) == std::string::npos) {
    prefixOut = path;
    return true;
  }
  return false;
}

std::string normalizeSyntaxImportAliasTargetPath(const std::string &path) {
  return path;
}

std::unordered_map<std::string, std::string>
buildImportAliasesFromPaths(const std::vector<std::string> &imports,
                            const std::vector<std::string> &definitionPaths,
                            const std::function<bool(const std::string &)> &definitionExists) {
  std::unordered_map<std::string, std::string> importAliases;
  for (const auto &importPath : imports) {
    if (importPath.empty() || importPath[0] != '/') {
      continue;
    }
    std::string wildcardPrefix;
    if (isSyntaxWildcardImportPath(importPath, wildcardPrefix) && wildcardPrefix != importPath) {
      const std::string scopedPrefix = wildcardPrefix + "/";
      for (const std::string &path : definitionPaths) {
        if (path.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        const std::string remainder = path.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        importAliases.emplace(remainder, path);
      }
      continue;
    }
    if (!definitionExists(importPath)) {
      continue;
    }
    const std::string remainder = importPath.substr(importPath.find_last_of('/') + 1);
    if (remainder.empty()) {
      continue;
    }
    importAliases.emplace(remainder, importPath);
  }
  return importAliases;
}

std::unordered_map<std::string, std::string> buildSyntaxImportAliases(
    const std::vector<std::string> &imports,
    const std::vector<Definition> &definitions,
    const std::unordered_map<std::string, const Definition *> &definitionByPath) {
  std::vector<std::string> paths;
  paths.reserve(definitions.size());
  for (const auto &def : definitions) {
    paths.push_back(def.fullPath);
  }
  return buildImportAliasesFromPaths(imports, paths, [&](const std::string &path) {
    return definitionByPath.find(path) != definitionByPath.end();
  });
}

} // namespace primec
