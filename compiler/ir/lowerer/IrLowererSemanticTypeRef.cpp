#include "IrLowererSemanticTypeRef.h"

#include <string_view>
#include <vector>

#include "IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

bool splitSemanticTypeRef(const SemanticProgram *semanticProgram,
                          TypeId typeId,
                          const std::string &trimmedText,
                          std::string &base,
                          std::string &args) {
  if (semanticProgram != nullptr && typeId != InvalidTypeId) {
    const CanonicalType *type = semanticProgramResolveType(*semanticProgram, typeId);
    std::string_view baseView;
    std::string_view argsView;
    if (type != nullptr && type->canonicalText == trimmedText &&
        splitCanonicalType(*type, baseView, argsView)) {
      base.assign(baseView);
      args.assign(argsView);
      return true;
    }
  }
  return splitTemplateTypeName(trimmedText, base, args);
}

Transform makeSemanticTypeTransform(const SemanticProgram *semanticProgram,
                                    TypeId typeId,
                                    const std::string &trimmedText) {
  Transform transform;
  std::string base;
  std::string argList;
  if (splitSemanticTypeRef(semanticProgram, typeId, trimmedText, base, argList)) {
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
