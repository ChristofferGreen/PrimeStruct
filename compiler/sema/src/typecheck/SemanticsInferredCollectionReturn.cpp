#include "typecheck/SemanticsInferredCollectionReturn.h"

#include "typecheck/TypeCheckerInference.h"

namespace primec::semantics {

namespace {

bool isCollectionTypeText(const std::string &typeText) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalizeBindingTypeName(typeText), base, argText) ||
      argText.empty()) {
    return false;
  }
  const std::string name = normalizeBindingTypeName(base);
  return name == "array" || name == "vector" || name == "soa" || isKeyValueSurfaceTypeName(name);
}

} // namespace

bool isInferredCollectionReturnValue(TypeCheckerInference &inference,
                                     const Expr &value,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals) {
  std::string typeText;
  return inference.inferQueryExprTypeText(value, params, locals, typeText) &&
         isCollectionTypeText(typeText);
}

} // namespace primec::semantics
