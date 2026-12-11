#include "typecheck/NameResolver.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <string_view>

namespace primec::semantics {

namespace {

bool isSlashlessKeyValueHelperName(std::string_view name) {
  std::string normalizedName(name);
  if (!normalizedName.empty() && normalizedName.front() == '/') {
    normalizedName.erase(normalizedName.begin());
  }
  return metadataBackedKeyValueHelperMethodName(normalizedName) != normalizedName;
}

// Appends the program indices of every entry whose key starts with `prefix`.
void collectPrefixMatches(const std::vector<std::pair<std::string, size_t>> &sorted,
                          const std::string &prefix,
                          std::vector<size_t> &indices) {
  auto it = std::lower_bound(sorted.begin(),
                             sorted.end(),
                             prefix,
                             [](const std::pair<std::string, size_t> &entry, const std::string &value) {
                               return entry.first < value;
                             });
  for (; it != sorted.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it) {
    indices.push_back(it->second);
  }
}

} // namespace

std::vector<const Definition *>
NameResolver::definitionsMatchingPathOrSpecialization(const std::string &path) const {
  if (definitionPathIndexSize_ != state_.program.definitions.size()) {
    definitionPathIndex_.clear();
    definitionPathIndex_.reserve(state_.program.definitions.size());
    for (size_t i = 0; i < state_.program.definitions.size(); ++i) {
      definitionPathIndex_.emplace_back(state_.program.definitions[i].fullPath, i);
    }
    std::sort(definitionPathIndex_.begin(), definitionPathIndex_.end());
    definitionPathIndexSize_ = state_.program.definitions.size();
  }
  std::vector<size_t> exactAndSpecializations;
  auto exact = std::lower_bound(definitionPathIndex_.begin(),
                                definitionPathIndex_.end(),
                                path,
                                [](const std::pair<std::string, size_t> &entry, const std::string &value) {
                                  return entry.first < value;
                                });
  for (; exact != definitionPathIndex_.end() && exact->first == path; ++exact) {
    exactAndSpecializations.push_back(exact->second);
  }
  collectPrefixMatches(definitionPathIndex_, path + "__", exactAndSpecializations);
  collectPrefixMatches(definitionPathIndex_, path + "<", exactAndSpecializations);
  std::sort(exactAndSpecializations.begin(), exactAndSpecializations.end());
  std::vector<const Definition *> result;
  result.reserve(exactAndSpecializations.size());
  for (const size_t index : exactAndSpecializations) {
    result.push_back(&state_.program.definitions[index]);
  }
  return result;
}

bool NameResolver::isBuiltinBlockCall(const Expr &expr) const {
  if (!isBlockCall(expr)) {
    return false;
  }
  std::string resolvedPath = preferredCollectionHelperResolvedPath(expr);
  if (resolvedPath.empty()) {
    resolvedPath = resolveCalleePath(expr);
  }
  std::string canonicalResolvedPath = resolvedPath;
  if (const size_t suffix = canonicalResolvedPath.find("__t"); suffix != std::string::npos) {
    canonicalResolvedPath.erase(suffix);
  }
  canonicalResolvedPath = canonicalizeLegacySoaGetHelperPath(canonicalResolvedPath);
  canonicalResolvedPath = canonicalizeLegacySoaRefHelperPath(canonicalResolvedPath);
  canonicalResolvedPath = canonicalizeLegacySoaToAosHelperPath(canonicalResolvedPath);
  const std::string &resolvedLookupPath =
      !canonicalResolvedPath.empty() ? canonicalResolvedPath : resolvedPath;
  return state_.defMap.count(resolvedLookupPath) == 0;
}

bool NameResolver::isEnvelopeValueExpr(const Expr &expr, bool allowAnyName) const {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall) {
    return false;
  }
  if (!expr.args().empty() || !expr.templateArgs().empty() || hasNamedArguments(expr.argNames())) {
    return false;
  }
  if (!expr.hasBodyArguments && expr.bodyArguments().empty()) {
    return false;
  }
  return allowAnyName || isBuiltinBlockCall(expr);
}

const Expr *NameResolver::getEnvelopeValueExpr(const Expr &expr, bool allowAnyName) const {
  if (!isEnvelopeValueExpr(expr, allowAnyName)) {
    return nullptr;
  }

  const Expr *valueExpr = nullptr;
  for (const auto &bodyExpr : expr.bodyArguments()) {
    if (bodyExpr.isBinding) {
      if (isSyntheticBlockValueBinding(bodyExpr)) {
        valueExpr = &bodyExpr.args().front();
      }
      continue;
    }
    if (isReturnCall(bodyExpr) && bodyExpr.args().size() == 1) {
      valueExpr = &bodyExpr.args().front();
      break;
    }
    valueExpr = &bodyExpr;
  }
  return valueExpr;
}

std::string NameResolver::formatUnknownCallTarget(const Expr &expr) const {
  if (!isSlashlessKeyValueHelperName(expr.name())) {
    if (expr.sourceIsMethodCall && expr.name().find('/') != std::string::npos) {
      return expr.name().substr(expr.name().find_last_of('/') + 1);
    }
    return expr.name();
  }
  const std::string resolved = resolveCalleePath(expr);
  return resolved.empty() ? expr.name() : resolved;
}

std::string NameResolver::diagnosticCallTargetPath(const std::string &path) const {
  if (path.empty()) {
    return path;
  }
  const std::string keyValueHelperName = metadataBackedKeyValueHelperMethodName(path);
  const size_t keyValueTemplateSuffix = keyValueHelperName.find("__t");
  if (keyValueTemplateSuffix != std::string::npos &&
      keyValueHelperName.substr(0, keyValueTemplateSuffix) == "count") {
    const std::string canonicalKeyValueCount = metadataBackedCanonicalKeyValueHelperPath("count");
    if (!canonicalKeyValueCount.empty()) {
      return canonicalKeyValueCount;
    }
  }
  const size_t lastSlash = path.find_last_of('/');
  const size_t nameStart = lastSlash == std::string::npos ? 0 : lastSlash + 1;
  const size_t suffix = path.find("__t", nameStart);
  if (suffix == std::string::npos) {
    return path;
  }
  const std::string basePath = path.substr(0, suffix);
  auto it = state_.defMap.find(basePath);
  if (it == state_.defMap.end() || it->second == nullptr || it->second->templateArgs.empty()) {
    return path;
  }
  return basePath;
}

} // namespace primec::semantics
