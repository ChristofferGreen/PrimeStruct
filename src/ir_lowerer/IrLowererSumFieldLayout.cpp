#include "primec/ir_lowerer/IrLowererStructTypeHelpers.h"

#include <algorithm>

#include "primec/ir_lowerer/IrLowererBindingTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererSumFieldLayout.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

// A sum a struct holds in a field takes its tag slots and payload slots inline. The field layout resolver reads
// a nested type through the cache, so the sums the fields of `structPath` (and of the structs inside it) name are
// laid out first.
bool layoutSumFieldsOf(const std::string &structPath,
                       const StructLayoutFieldIndex &fieldIndex,
                       const std::unordered_map<std::string, const Definition *> &defMap,
                       const ResolveStructTypeNameFn &resolveStructTypeName,
                       const ValueKindFromTypeNameFn &valueKindFromTypeName,
                       StructSlotLayoutCache &layoutCache,
                       std::unordered_set<std::string> &layoutStack,
                       std::unordered_set<std::string> &visited,
                       std::string &error) {
  if (!visited.insert(structPath).second) {
    return true;
  }
  std::vector<StructLayoutFieldInfo> fields;
  const auto structDefIt = defMap.find(structPath);
  if (structDefIt == defMap.end() || structDefIt->second == nullptr ||
      !collectStructLayoutFieldsFromIndex(fieldIndex, structPath, fields)) {
    return true;
  }
  for (const StructLayoutFieldInfo &field : fields) {
    if (field.isStatic) {
      continue;
    }
    const std::string fieldType = buildTemplatedTypeName(field.typeName, field.typeTemplateArg);
    std::string fieldPath;
    if (valueKindFromTypeName(fieldType) != LocalInfo::ValueKind::Unknown ||
        !resolveStructTypeName(fieldType, structDefIt->second->namespacePrefix, fieldPath)) {
      continue;
    }
    const auto fieldDefIt = defMap.find(fieldPath);
    if (fieldDefIt == defMap.end() || fieldDefIt->second == nullptr) {
      continue;
    }
    const bool isSum =
        std::any_of(fieldDefIt->second->transforms.begin(),
                    fieldDefIt->second->transforms.end(),
                    [](const Transform &transform) { return transform.name == "sum"; });
    if (isSum) {
      StructSlotLayoutInfo sumLayout;
      if (layoutCache.count(fieldPath) == 0 &&
          !resolveStructSlotLayoutFromDefinitionFieldIndex(fieldPath,
                                                           fieldIndex,
                                                           defMap,
                                                           resolveStructTypeName,
                                                           valueKindFromTypeName,
                                                           layoutCache,
                                                           layoutStack,
                                                           sumLayout,
                                                           error)) {
        return false;
      }
    } else if (!layoutSumFieldsOf(fieldPath,
                                  fieldIndex,
                                  defMap,
                                  resolveStructTypeName,
                                  valueKindFromTypeName,
                                  layoutCache,
                                  layoutStack,
                                  visited,
                                  error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec::ir_lowerer
