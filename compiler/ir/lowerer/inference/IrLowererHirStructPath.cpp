#include "inference/IrLowererHirStructPath.h"

#include <string_view>
#include <vector>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

namespace {

std::string rooted(std::string path) {
  if (!path.empty() && path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  return path;
}

bool isSpecializedMapValuePath(const std::string &path) {
  static const std::string prefix =
      collection_paths::memberPath(collection_paths::kMapFolder, collection_paths::kMapValueTypeName) + "__";
  return path.rfind(prefix, 0) == 0;
}

bool isSpecializedVectorPath(const std::string &path) {
  static const std::string prefix =
      collection_paths::memberPath(collection_paths::kVectorFolder, collection_paths::kVectorTypeName) + "__";
  return path.rfind(prefix, 0) == 0;
}

} // namespace

std::string structPathOfHirTypeText(const std::string &typeText,
                                    const std::string &namespacePrefix,
                                    const ResolveStructTypeNameFn &resolveStructTypeName,
                                    bool readsTaskResult) {
  std::string text = trimTemplateTypeText(typeText);
  std::string base;
  std::string argList;
  std::vector<std::string> args;
  if (readsTaskResult && splitTemplateTypeName(text, base, argList) && base == "Task" &&
      splitTemplateArgs(argList, args) && args.size() == 1) {
    text = trimTemplateTypeText(args.front());
  }
  // A reference or pointer to a value, which may be uninitialized storage, is read as the value; uninitialized storage
  // that is no referent is no struct value.
  while (splitTemplateTypeName(text, base, argList) && (base == "Reference" || base == "Pointer") &&
         splitTemplateArgs(argList, args) && args.size() == 1) {
    text = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(args.front()));
  }
  if (text.empty()) {
    return "";
  }
  const std::string path = rooted(text);
  if (isSpecializedMapValuePath(path) || isSpecializedVectorPath(path) ||
      soa_paths::isExperimentalColumnarVectorSpecializedTypePath(path)) {
    return path;
  }
  std::string resolved;
  if (resolveStructTypeName(text, namespacePrefix, resolved)) {
    return resolved;
  }
  if (!splitTemplateTypeName(text, base, argList) || !splitTemplateArgs(argList, args)) {
    return "";
  }
  base = normalizeCollectionBindingTypeName(base);
  if (base == "map" && args.size() == 2) {
    return collection_paths::memberPath(collection_paths::kMapFolder, collection_paths::kMapValueTypeName) +
           mangleTemplateTypeArgsSuffix({trimTemplateTypeText(args[0]), trimTemplateTypeText(args[1])});
  }
  if (base == "soa" && args.size() == 1) {
    std::string element = trimTemplateTypeText(args.front());
    if (!element.empty() && element.front() == '/') {
      element.erase(element.begin());
    }
    return specializedExperimentalSoaVectorStructPathForElementType(element);
  }
  if (base == "vector" && args.size() == 1) {
    std::string element = trimTemplateTypeText(args.front());
    if (!element.empty() && element.front() == '/') {
      element.erase(element.begin());
    }
    return specializedCollectionVectorRecordPathForElementType(element);
  }
  return "";
}

} // namespace primec::ir_lowerer
