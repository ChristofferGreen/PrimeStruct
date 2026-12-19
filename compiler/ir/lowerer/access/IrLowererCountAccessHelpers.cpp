#include "access/IrLowererCountAccessHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "access/IrLowererCountAccessInternal.h"

namespace primec::ir_lowerer {
using namespace count_access_internal;

bool resolveEntryArgsParameter(const Definition &entryDef,
                               bool &hasEntryArgsOut,
                               std::string &entryArgsNameOut,
                               std::string &error) {
  if (hasHirPublishedFacts()) {
    return resolveEntryArgsParameterFromSemanticProduct(
        entryDef, hasEntryArgsOut, entryArgsNameOut, error);
  }

  hasEntryArgsOut = false;
  entryArgsNameOut.clear();
  if (entryDef.parameters.empty()) {
    return true;
  }
  if (entryDef.parameters.size() != 1) {
    error = "native backend only supports a single array<string> entry parameter";
    return false;
  }
  const Expr &param = entryDef.parameters.front();
  if (!isEntryArgsParam(param)) {
    error = "native backend entry parameter must be array<string>";
    return false;
  }
  if (!param.args().empty()) {
    error = "native backend does not allow entry parameter defaults";
    return false;
  }
  hasEntryArgsOut = true;
  entryArgsNameOut = param.name();
  return true;
}

bool buildEntryCountAccessSetup(const Definition &entryDef,
                                EntryCountAccessSetup &out,
                                std::string &error) {
  out = {};
  if (!resolveEntryArgsParameter(entryDef, out.hasEntryArgs, out.entryArgsName, error)) {
    return false;
  }
  out.classifiers = makeCountAccessClassifiers(out.hasEntryArgs, out.entryArgsName);
  return true;
}

CountAccessClassifiers makeCountAccessClassifiers(bool hasEntryArgs,
                                                  const std::string &entryArgsName) {
  CountAccessClassifiers classifiers{};
  classifiers.isEntryArgsName = makeIsEntryArgsName(hasEntryArgs, entryArgsName);
  classifiers.isArrayCountCall = makeIsArrayCountCall(hasEntryArgs, entryArgsName);
  classifiers.isVectorCapacityCall = makeIsVectorCapacityCall();
  classifiers.isStringCountCall = makeIsStringCountCall();
  return classifiers;
}

ExprLocalsPredicateFn makeIsEntryArgsName(bool hasEntryArgs, const std::string &entryArgsName) {
  return [=](const Expr &expr, const LocalMap &localsIn) {
    return isEntryArgsName(expr, localsIn, hasEntryArgs, entryArgsName);
  };
}

ExprLocalsPredicateFn makeIsArrayCountCall(bool hasEntryArgs, const std::string &entryArgsName) {
  return [=](const Expr &expr, const LocalMap &localsIn) {
    return isArrayCountCall(expr, localsIn, hasEntryArgs, entryArgsName);
  };
}

ExprLocalsPredicateFn makeIsVectorCapacityCall() {
  return [=](const Expr &expr, const LocalMap &localsIn) {
    return isVectorCapacityCall(expr, localsIn);
  };
}

ExprLocalsPredicateFn makeIsStringCountCall() {
  return
      [=](const Expr &expr, const LocalMap &localsIn) { return isStringCountCall(expr, localsIn); };
}

CountAccessClassifiers makeCountAccessClassifiersWithoutProduct(bool hasEntryArgs,
                                                                const std::string &entryArgsName) {
  CountAccessClassifiers classifiers = makeCountAccessClassifiers(hasEntryArgs, entryArgsName);
  const auto withoutProduct = [](ExprLocalsPredicateFn classify) -> ExprLocalsPredicateFn {
    return [classify = std::move(classify)](const Expr &expr, const LocalMap &localsIn) {
      return withoutHirProduct([&]() { return classify(expr, localsIn); });
    };
  };
  classifiers.isArrayCountCall = withoutProduct(std::move(classifiers.isArrayCountCall));
  classifiers.isVectorCapacityCall = withoutProduct(std::move(classifiers.isVectorCapacityCall));
  classifiers.isStringCountCall = withoutProduct(std::move(classifiers.isStringCountCall));
  return classifiers;
}

} // namespace primec::ir_lowerer
