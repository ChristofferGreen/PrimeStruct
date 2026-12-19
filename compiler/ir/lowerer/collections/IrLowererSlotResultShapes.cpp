#include "collections/IrLowererSlotResultShapes.h"
#include "core/IrLowererHirDefinitionView.h"

#include "results/IrLowererPackedErrorTypes.h"
#include "core/IrLowererRecursionAnalysis.h"

#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/TypeText.h"

#include <string>
#include <vector>

namespace primec::ir_lowerer {

// A `string` result is an index into the module's string table and a `Pointer<T>` result an address, each one slot
// like a scalar: the callee returns it and the caller reads it as it reads the result of an inlined call (for the
// functions of a library; a `Reference<T>` result has its own rule below).
bool hasSlotResultReturn(const HirDefinitionView &def) {
  for (const HirExprTransformView transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string returnType = trimTemplateTypeText(transform.templateArgs.front());
    if (returnType == "string" || isPackedErrorStructTypeName(returnType)) {
      return true;
    }
    std::string base;
    std::string argText;
    return splitTemplateTypeName(returnType, base, argText) &&
           (trimTemplateTypeText(base) == "Pointer" || trimTemplateTypeText(base) == "Result");
  }
  return false;
}

// A `Reference<T>` result: the address of a place of the caller's (semantic validation rejects a reference to a local
// of the callee), one slot that the callee returns and the caller reads as it reads the result of an inlined call.
bool hasReferenceResultReturn(const HirDefinitionView &def) {
  for (const HirExprTransformView transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string base;
    std::string argText;
    return splitTemplateTypeName(trimTemplateTypeText(transform.templateArgs.front()), base, argText) &&
           trimTemplateTypeText(base) == "Reference";
  }
  return false;
}

// A `Result<E>`, or a `Result<T, E>` whose value is a scalar or a `File`, is one packed slot (the value, or the error
// code in the high half), which the callee returns and the caller reads as it reads the result of an inlined call. A
// value that is a struct, a collection or a string stays inline: it does not fit the slot.
bool hasPackedResultReturn(const HirDefinitionView &def) {
  for (const HirExprTransformView transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(
            trimTemplateTypeText(transform.templateArgs.front()), base, argText) ||
        trimTemplateTypeText(base) != "Result") {
      return false;
    }
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(argText, args) || args.empty() || args.size() > 2) {
      return false;
    }
    if (args.size() == 1) {
      return true;
    }
    const std::string value = trimTemplateTypeText(args.front());
    std::string valueBase;
    std::string valueArgs;
    if (splitTemplateTypeName(value, valueBase, valueArgs)) {
      return trimTemplateTypeText(valueBase) == "File";
    }
    return isSupportedScalarTypeName(value);
  }
  return false;
}

} // namespace primec::ir_lowerer
