#include "bindings/IrLowererStorageResolution.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "bindings/IrLowererBindingTypeHelpers.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"

namespace primec::ir_lowerer {

StructAndUninitializedFieldIndexes buildStructAndUninitializedFieldIndexes(
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields) {
  StructAndUninitializedFieldIndexes indexes;
  indexes.structLayoutFieldIndex =
      buildStructLayoutFieldIndex(structReserveHint, enumerateStructLayoutFields);
  indexes.uninitializedFieldBindingIndex =
      buildUninitializedFieldBindingIndexFromStructLayoutFieldIndex(indexes.structLayoutFieldIndex);
  return indexes;
}

UninitializedFieldBindingIndex buildUninitializedFieldBindingIndex(
    std::size_t structReserveHint,
    const EnumerateUninitializedFieldBindingsFn &enumerateFieldBindings) {
  UninitializedFieldBindingIndex fieldIndex;
  fieldIndex.reserve(structReserveHint);
  if (!enumerateFieldBindings) {
    return fieldIndex;
  }
  enumerateFieldBindings(
      [&](const std::string &structPath, const UninitializedFieldBindingInfo &fieldBinding) {
        fieldIndex[structPath].push_back(fieldBinding);
      });
  return fieldIndex;
}

UninitializedFieldBindingIndex buildUninitializedFieldBindingIndexFromStructLayoutFieldIndex(
    const StructLayoutFieldIndex &fieldIndex) {
  return buildUninitializedFieldBindingIndex(
      fieldIndex.size(), [&](const AppendUninitializedFieldBindingFn &appendFieldBinding) {
        for (const auto &entry : fieldIndex) {
          for (const auto &field : entry.second) {
            UninitializedFieldBindingInfo info;
            info.name = field.name;
            info.typeName = field.typeName;
            info.typeTemplateArg = field.typeTemplateArg;
            info.isStatic = field.isStatic;
            appendFieldBinding(entry.first, info);
          }
        }
      });
}

bool collectUninitializedFieldBindingsFromIndex(
    const UninitializedFieldBindingIndex &fieldIndex,
    const std::string &structPath,
    std::vector<UninitializedFieldBindingInfo> &fieldsOut) {
  auto fieldIt = fieldIndex.find(structPath);
  if (fieldIt == fieldIndex.end()) {
    return false;
  }
  fieldsOut = fieldIt->second;
  return true;
}

bool resolveUninitializedFieldTemplateArg(
    const std::string &structPath,
    const std::string &fieldName,
    const CollectUninitializedFieldBindingsFn &collectFieldBindings,
    std::string &typeTemplateArgOut) {
  std::vector<UninitializedFieldBindingInfo> fields;
  if (!collectFieldBindings(structPath, fields)) {
    return false;
  }
  return findUninitializedFieldTemplateArg(fields, fieldName, typeTemplateArgOut);
}

bool findUninitializedFieldTemplateArg(const std::vector<UninitializedFieldBindingInfo> &fields,
                                       const std::string &fieldName,
                                       std::string &typeTemplateArgOut) {
  for (const auto &field : fields) {
    if (field.isStatic) {
      continue;
    }
    if (field.name != fieldName) {
      continue;
    }
    if (field.typeName != "uninitialized" || field.typeTemplateArg.empty()) {
      return false;
    }
    typeTemplateArgOut = field.typeTemplateArg;
    return true;
  }
  return false;
}
} // namespace primec::ir_lowerer
