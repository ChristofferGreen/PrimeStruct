#include "primec/ir_lowerer/IrLowererPointeeRecordPaths.h"

#include "primec/ir_lowerer/IrLowererBindingTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"

#include <vector>

namespace primec::ir_lowerer {

namespace {

// The struct path of the whole value a `map<K, V>` or `soa<T>` pointee holds, or an empty path for any other type.
std::string mapOrSoaRecordPathOfPointee(const std::string &pointeeTypeText) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(pointeeTypeText), base, argText)) {
    return "";
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  std::vector<std::string> args;
  if (!splitTemplateArgs(argText, args)) {
    return "";
  }
  if (base == "map" && args.size() == 2) {
    const std::string storageRoot = keyValueStorageStructRootPath();
    return storageRoot.empty() ? std::string() : storageRoot + mangleTemplateTypeArgsSuffix(args);
  }
  if (base == "soa" && args.size() == 1) {
    return specializedExperimentalSoaVectorStructPathForElementType(args.front());
  }
  return "";
}

} // namespace

std::string builtinVectorRecordPathOfPointee(const std::string &pointeeTypeText) {
  std::string vectorBase;
  std::string vectorArg;
  if (!splitTemplateTypeName(trimTemplateTypeText(pointeeTypeText), vectorBase, vectorArg) ||
      normalizeCollectionBindingTypeName(trimTemplateTypeText(vectorBase)) != "vector") {
    return "";
  }
  std::string elementType = trimTemplateTypeText(vectorArg);
  if (!elementType.empty() && elementType.front() == '/') {
    elementType.erase(elementType.begin());
  }
  if (elementType.empty()) {
    return "";
  }
  return specializedCollectionVectorRecordPathForElementType(elementType);
}

std::string builtinCollectionRecordPathOfPointee(const std::string &pointeeTypeText) {
  const std::string vectorPath = builtinVectorRecordPathOfPointee(pointeeTypeText);
  return vectorPath.empty() ? mapOrSoaRecordPathOfPointee(pointeeTypeText) : vectorPath;
}

} // namespace primec::ir_lowerer
