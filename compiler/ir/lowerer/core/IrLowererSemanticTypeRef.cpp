#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSemanticTypeRef.h"

#include <string_view>
#include <vector>

#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

bool splitSemanticTypeRef(TypeId typeId,
                          const std::string &trimmedText,
                          std::string &base,
                          std::string &args) {
  if (hasHirPublishedFacts() && typeId != InvalidTypeId) {
    const CanonicalType *type = hirResolveType(typeId);
    std::string_view baseView;
    std::string_view argsView;
    if (type != nullptr && type->canonicalText == trimmedText) {
      if (splitCanonicalType(*type, baseView, argsView)) {
        base.assign(baseView);
        args.assign(argsView);
        return true;
      }
      if (type->typeArgs.empty() && type->valueArgs.empty() &&
          trimmedText.find('<') == std::string::npos) {
        // A type without arguments: `splitTemplateTypeName` fails and leaves the whole text as the base.
        base = trimmedText;
        args.clear();
        return false;
      }
    }
  }
  return splitTemplateTypeName(trimmedText, base, args);
}

TypeId semanticTypeRefArgId(TypeId typeId, const std::string &trimmedText, std::size_t index) {
  if (!hasHirPublishedFacts() || typeId == InvalidTypeId) {
    return InvalidTypeId;
  }
  const CanonicalType *type = hirResolveType(typeId);
  if (type == nullptr || type->canonicalText != trimmedText || index >= type->typeArgs.size()) {
    return InvalidTypeId;
  }
  return type->typeArgs[index];
}

HirBuiltTransform makeSemanticTypeTransform(TypeId typeId, const std::string &trimmedText) {
  HirBuiltTransform transform;
  std::string base;
  std::string argList;
  if (splitSemanticTypeRef(typeId, trimmedText, base, argList)) {
    transform.name = trimTemplateTypeText(base);
    if (!argList.empty()) {
      if (!splitTemplateArgs(argList, transform.templateArgs)) {
        transform.templateArgs.push_back(trimTemplateTypeText(argList));
      }
    }
  } else {
    transform.name = trimmedText;
  }
  return transform;
}

} // namespace primec::ir_lowerer
