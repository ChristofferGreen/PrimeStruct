#include "collections/IrLowererCollectionRecordShapes.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "results/IrLowererPackedErrorTypes.h"
#include "core/IrLowererRecursionAnalysis.h"

#include "primec/support/StdlibCollectionPaths.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <string_view>
#include <vector>

namespace primec::ir_lowerer {

std::string callLeafNameWithoutSuffix(const HirExprView &expr) {
  std::string path = expr.name();
  if (path.find('/') == std::string::npos && !expr.namespacePrefix().empty()) {
    path = expr.namespacePrefix() == "/" ? "/" + path : expr.namespacePrefix() + "/" + path;
  }
  const size_t leafStart = path.find_last_of('/');
  std::string leaf = leafStart == std::string::npos ? path : path.substr(leafStart + 1);
  const size_t generatedSuffix = leaf.find("__");
  if (generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  return leaf;
}

std::string resolveStructTypeName(const std::string &typeName,
                                  const std::string &namespacePrefix,
                                  const std::unordered_set<std::string> &structNames) {
  if (typeName.empty()) {
    return {};
  }
  if (typeName.front() == '/') {
    return structNames.count(typeName) != 0 ? typeName : std::string{};
  }
  std::string prefix = namespacePrefix;
  while (true) {
    const std::string candidate = prefix + "/" + typeName;
    if (structNames.count(candidate) != 0) {
      return candidate;
    }
    if (prefix.empty()) {
      return {};
    }
    const size_t cut = prefix.find_last_of('/');
    prefix = cut == std::string::npos ? std::string() : prefix.substr(0, cut);
  }
}

namespace {

bool isBuiltinCollectionBase(std::string_view name) {
  return name == "vector" || name == "map" || name == "array";
}

// `name<args...>` names a collection record, looking through `Reference` and `Pointer`.
bool isCollectionRecordType(const std::string &name,
                            const std::vector<std::string> &args,
                            const std::string &namespacePrefix,
                            const std::unordered_set<std::string> &structNames) {
  if ((name == "Reference" || name == "Pointer") && args.size() == 1) {
    std::string base;
    std::string argText;
    const std::string inner = trimTemplateTypeText(args.front());
    if (splitTemplateTypeName(inner, base, argText)) {
      return isCollectionRecordType(trimTemplateTypeText(base),
                                    {trimTemplateTypeText(argText)},
                                    namespacePrefix,
                                    structNames);
    }
    return isCollectionRecordType(inner, {}, namespacePrefix, structNames);
  }
  if (isBuiltinCollectionBase(name)) {
    return true;
  }
  // `ContainerError` lives under the collections root but is a one-field error struct, not a collection record.
  const std::string path = resolveStructTypeName(name, namespacePrefix, structNames);
  return path.rfind(collection_helpers::kCanonicalCollectionsRoot, 0) == 0 &&
         !isPackedErrorStructTypeName(path);
}

} // namespace

bool takesOrReturnsCollectionRecord(const HirDefinitionView &def,
                                    const std::unordered_set<std::string> &structNames) {
  for (const HirExprView param : def.parameters) {
    const std::optional<HirBuiltTransform> type = taskParameterTypeTransform(param);
    if (type &&
        isCollectionRecordType(type->name, type->templateArgs, def.namespacePrefix, structNames)) {
      return true;
    }
  }
  for (const HirExprTransformView transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string text = trimTemplateTypeText(transform.templateArgs.front());
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(text, base, argText)) {
      return isCollectionRecordType(
          trimTemplateTypeText(base), {trimTemplateTypeText(argText)}, def.namespacePrefix, structNames);
    }
    return isCollectionRecordType(text, {}, def.namespacePrefix, structNames);
  }
  return false;
}

std::string_view vectorFieldAccessorField(const HirDefinitionView &callee) {
  if (!callee.parameters.empty()) {
    return {};
  }
  const std::string_view path = callee.fullPath;
  const size_t leafStart = path.find_last_of('/');
  if (leafStart == std::string_view::npos || leafStart == 0) {
    return {};
  }
  const std::string_view leaf = path.substr(leafStart + 1);
  std::string_view field;
  if (leaf == "field_count") {
    field = "fieldCount";
  } else if (leaf == "field_capacity") {
    field = "fieldCapacity";
  } else {
    return {};
  }
  std::string_view parent = path.substr(0, leafStart);
  const size_t generated = parent.find("__");
  if (generated != std::string_view::npos) {
    parent = parent.substr(0, generated);
  }
  // A local, not a function-level static: a static string would be destroyed after the compile arena that
  // allocated it was reset.
  const std::string vectorType = collection_paths::memberPath(collection_paths::kVectorFolder,
                                                              collection_paths::kVectorTypeName);
  return parent == vectorType ? field : std::string_view{};
}

} // namespace primec::ir_lowerer
