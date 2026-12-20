#include "core/IrLowererHirProgramView.h"
#include "bindings/IrLowererStorageResolution.h"
#include "core/IrLowererHirDefinitionView.h"

#include <memory>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "inference/IrLowererStructExprPath.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

bool buildProgramEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
    std::vector<std::string> &stringTable,
    IrFunction &function,
    const HirProgramView &program,
    const HirDefinitionView &entryDef,
    const std::string &entryPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_set<std::string> &structNames,
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields,
    EntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup &out,
    std::string &error) {
  const bool hasMathImport = hasProgramMathImport(program.imports);
  return buildEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
      stringTable,
      function,
      program,
      entryDef,
      entryPath,
      defMap,
      importAliases,
      hasMathImport,
      structNames,
      structReserveHint,
      enumerateStructLayoutFields,
      out,
      error);
}

bool buildEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
    std::vector<std::string> &stringTable,
    IrFunction &function,
    const HirProgramView &program,
    const HirDefinitionView &entryDef,
    const std::string &entryPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    bool hasMathImport,
    const std::unordered_set<std::string> &structNames,
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields,
    EntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup &out,
    std::string &error) {
  if (!analyzeEntryReturnTransforms(entryDef, entryPath, out.entryReturnConfig, error)) {
    return false;
  }
  if (!buildRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
          stringTable,
          function,
          program,
          entryDef,
          out.entryReturnConfig.returnsVoid,
          defMap,
          importAliases,
          hasMathImport,
          structNames,
          structReserveHint,
          enumerateStructLayoutFields,
          out.runtimeEntrySetupMathTypeStructAndUninitializedResolutionSetup,
          error)) {
    return false;
  }
  return true;
}

bool buildRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
    std::vector<std::string> &stringTable,
    IrFunction &function,
    const HirProgramView &program,
    const HirDefinitionView &entryDef,
    bool definitionReturnsVoid,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    bool hasMathImport,
    const std::unordered_set<std::string> &structNames,
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields,
    RuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup &out,
    std::string &error) {
  out.runtimeErrorAndStringLiteralSetup =
      makeRuntimeErrorAndStringLiteralSetup(stringTable, function, error);
  if (!buildEntrySetupMathTypeStructAndUninitializedResolutionSetup(
          program,
          entryDef,
          definitionReturnsVoid,
          defMap,
          importAliases,
          hasMathImport,
          structNames,
          structReserveHint,
          enumerateStructLayoutFields,
          out.entrySetupMathTypeStructAndUninitializedResolutionSetup,
          error)) {
    return false;
  }
  return true;
}

bool buildEntrySetupMathTypeStructAndUninitializedResolutionSetup(
    const HirProgramView &program,
    const HirDefinitionView &entryDef,
    bool definitionReturnsVoid,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    bool hasMathImport,
    const std::unordered_set<std::string> &structNames,
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields,
    EntrySetupMathTypeStructAndUninitializedResolutionSetup &out,
    std::string &error) {
  if (!buildEntryCountCallOnErrorSetup(program,
                                        entryDef,
                                        definitionReturnsVoid,
                                        defMap,
                                        importAliases,
                                        out.entryCountCallOnErrorSetup,
                                        error)) {
    return false;
  }
  if (!buildSetupMathTypeStructAndUninitializedResolutionSetup(
          hasMathImport,
          structNames,
          importAliases,
          structReserveHint,
          enumerateStructLayoutFields,
          defMap,
          out.setupMathTypeStructAndUninitializedResolutionSetup,
          error)) {
    return false;
  }
  return true;
}

bool buildSetupMathTypeStructAndUninitializedResolutionSetup(
    bool hasMathImport,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    SetupMathTypeStructAndUninitializedResolutionSetup &out,
    std::string &error) {
  out.setupMathAndBindingAdapters = makeSetupMathAndBindingAdapters(hasMathImport);
  if (!buildSetupTypeStructAndUninitializedResolutionSetup(
          structNames,
          importAliases,
          structReserveHint,
          enumerateStructLayoutFields,
          defMap,
          out.setupTypeStructAndUninitializedResolutionSetup,
          error)) {
    return false;
  }
  return true;
}

bool buildSetupTypeStructAndUninitializedResolutionSetup(
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    SetupTypeStructAndUninitializedResolutionSetup &out,
    std::string &error) {
  out.setupTypeAndStructTypeAdapters =
      makeSetupTypeAndStructTypeAdapters(structNames, importAliases);
  const auto &structTypeResolutionAdapters =
      out.setupTypeAndStructTypeAdapters.structTypeResolutionAdapters;
  if (!buildStructAndUninitializedResolutionSetup(
          structReserveHint,
          enumerateStructLayoutFields,
          defMap,
          structTypeResolutionAdapters.resolveStructTypeName,
          out.setupTypeAndStructTypeAdapters.valueKindFromTypeName,
          out.structAndUninitializedResolutionSetup,
          error)) {
    return false;
  }
  return true;
}

bool buildStructAndUninitializedResolutionSetup(
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructAndUninitializedResolutionSetup &out,
    std::string &error) {
  out.fieldIndexes =
      buildStructAndUninitializedFieldIndexes(structReserveHint, enumerateStructLayoutFields);
  out.structLayoutResolutionAdapters = makeStructLayoutResolutionAdaptersWithOwnedSlotState(
      out.fieldIndexes.structLayoutFieldIndex,
      defMap,
      resolveStructTypeName,
      valueKindFromTypeName,
      error);
  out.uninitializedResolutionAdapters = makeUninitializedResolutionAdapters(
      resolveStructTypeName,
      out.fieldIndexes.uninitializedFieldBindingIndex,
      defMap,
      out.structLayoutResolutionAdapters.structSlotResolution.resolveStructFieldSlot,
      error);
  return true;
}

UninitializedResolutionAdapters
makeUninitializedResolutionAdapters(const ResolveStructTypeNameFn &resolveStructTypePath,
                                    const UninitializedFieldBindingIndex &fieldIndex,
                                    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                                    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
                                    std::string &error) {
  UninitializedResolutionAdapters adapters{};
  adapters.resolveUninitializedTypeInfo = makeResolveUninitializedTypeInfo(resolveStructTypePath, error);
  adapters.resolveUninitializedStorage = makeResolveUninitializedStorageAccessFromDefinitionFieldIndex(
      fieldIndex, defMap, adapters.resolveUninitializedTypeInfo, resolveStructFieldSlot, error);
  adapters.inferStructExprPath = makeInferStructExprPath(resolveStructTypePath);
  return adapters;
}

ResolveUninitializedFieldTypeInfoFn makeResolveUninitializedTypeInfo(
    const ResolveStructTypeNameFn &resolveStructTypePath,
    std::string &error) {
  return [resolveStructTypePath, &error](
             const std::string &typeText, const std::string &namespacePrefix, UninitializedTypeInfo &out) {
    return resolveUninitializedTypeInfo(typeText, namespacePrefix, resolveStructTypePath, out, error);
  };
}

} // namespace primec::ir_lowerer
