#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHirExprView.h"

#include <atomic>
#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

std::string normalizeCollectionBindingTypeName(const std::string &name) {
  if (isBuiltinCollectionTypeName(name, "vector") ||
      isExperimentalCollectionTypeName(name, "vector", "Vector")) {
    return "vector";
  }
  if (isBuiltinCollectionTypeName(name, "map") ||
      isExperimentalCollectionTypeName(name, "map", "Map")) {
    return "map";
  }
  if (name == "soa" ||
      collection_helpers::isCollectionFamilyRoot(name, collection_helpers::CollectionFamily::Soa) ||
      name.rfind("soa<", 0) == 0 || name.rfind("/soa<", 0) == 0 ||
      name == collection_helpers::kCanonicalSoaBare || name == collection_helpers::kCanonicalSoa ||
      name.rfind(std::string(collection_helpers::kCanonicalSoaBare) + "<", 0) == 0 ||
      name.rfind(std::string(collection_helpers::kCanonicalSoa) + "<", 0) == 0 ||
      name == collection_paths::kSoaVectorTypeName ||
      name == collection_helpers::kRootedSoaVectorType ||
      name == collection_paths::memberPathBare(collection_paths::kSoaFolder,
                                               collection_paths::kSoaVectorTypeName) ||
      name == collection_paths::memberPath(collection_paths::kSoaFolder,
                                           collection_paths::kSoaVectorTypeName) ||
      soa_paths::isExperimentalColumnarVectorTypePath(name)) {
    return "soa";
  }
  if (name == "Buffer" || name == "std/gfx/Buffer" || name == "/std/gfx/Buffer" ||
      name == "std/gfx/experimental/Buffer" || name == "/std/gfx/experimental/Buffer") {
    return "Buffer";
  }
  if (name == "/File" || name == "std/file/File" || name == "/std/file/File") {
    return "File";
  }
  if (name == "args") {
    return "array";
  }
  return name;
}

bool typeTextUsesRawBuiltinSoaVectorLayout(const std::string &typeText) {
  const std::string normalized = trimTemplateTypeText(typeText);
  // Every spelling that qualifies (the `soa` base and the collection roots) contains `soa`.
  if (normalized.find("soa") == std::string::npos) {
    return false;
  }
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(normalized, base, arg)) {
    const std::string trimmedBase = trimTemplateTypeText(base);
    if (trimmedBase == "soa" ||
        collection_helpers::isCollectionFamilyRoot(trimmedBase,
                                                   collection_helpers::CollectionFamily::Soa) ||
        trimmedBase == collection_helpers::kCanonicalSoaBare ||
        trimmedBase == collection_helpers::kCanonicalSoa) {
      return true;
    }
    std::vector<std::string> templateArgs;
    if (splitTemplateArgs(arg, templateArgs)) {
      for (const std::string &nested : templateArgs) {
        if (typeTextUsesRawBuiltinSoaVectorLayout(nested)) {
          return true;
        }
      }
    } else if (!arg.empty() && typeTextUsesRawBuiltinSoaVectorLayout(arg)) {
      return true;
    }
    return false;
  }
  return normalized == "soa" ||
         collection_helpers::isCollectionFamilyRoot(normalized,
                                                    collection_helpers::CollectionFamily::Soa) ||
         normalized == collection_helpers::kCanonicalSoaBare ||
         normalized == collection_helpers::kCanonicalSoa;
}

bool exprUsesRawBuiltinSoaVectorLayout(const HirExprView &expr) {
  for (const auto &transform : expr.transforms()) {
    if (transform.name == "effects" || transform.name == "capabilities" ||
        isBindingQualifierName(transform.name)) {
      continue;
    }
    if (typeTextUsesRawBuiltinSoaVectorLayout(transform.name)) {
      return true;
    }
    for (const std::string &templateArg : transform.templateArgs) {
      if (typeTextUsesRawBuiltinSoaVectorLayout(templateArg)) {
        return true;
      }
    }
  }
  return false;
}

bool isStringTypeName(const std::string &name) {
  return name == "string";
}

} // namespace primec::ir_lowerer
