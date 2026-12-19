#include "bindings/IrLowererBindingAdapters.h"
#include "core/IrLowererHirExprView.h"

#include <atomic>
#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "bindings/IrLowererHirBindingFacts.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHirScope.h"

namespace primec::ir_lowerer {

bool isStructHelperThisParam(const HirExprView &expr) {
  return expr.isBinding && expr.name() == "this" && expr.semanticNodeId == 0 &&
         expr.rewrittenFromNodeId == 0 && !expr.transforms().empty() &&
         expr.transforms().front().name == "Reference" &&
         expr.transforms().front().templateArgs.size() == 1;
}

namespace {
std::atomic<uint64_t> BindingFallbackReads{0};
} // namespace

uint64_t bindingFallbackReadCount() {
  return BindingFallbackReads.load();
}

bool bindingSpellsTypeInHir(const HirExprView &expr) {
  if (isStructHelperThisParam(expr)) {
    return true;
  }
  if (const HirLocalDecl *local = hirLocalOfBinding(expr)) {
    return local->hasExplicitType;
  }
  const HirIndex *index = currentHirIndex();
  if (index != nullptr && expr.semanticNodeId == 0 && expr.rewrittenFromNodeId != 0) {
    if (index->findLocal(expr.rewrittenFromNodeId) != nullptr) {
      return true;
    }
    // A binding the lowerer builds around an expression has no local of its own: its creator attaches the type it
    // spells as its first transform (a `vector<T>` or `array<T>`, then `mut`) and attaches none otherwise.
    return !expr.transforms().empty();
  }
  BindingFallbackReads.fetch_add(1);
  return false;
}

BindingTypeAdapters makeBindingTypeAdapters() {
  BindingTypeAdapters adapters;
  adapters.isBindingMutable = [](const HirExprView &expr) {
    return ir_lowerer::isBindingMutable(expr);
  };
  // A binding is classified by the HIR type of its local, or of the expression a lowerer-built binding names. A binding the
  // HIR has no type for (a lowering with no HIR) is answered as a plain value of no known type and counted.
  adapters.bindingKind = [](const HirExprView &expr) {
    // The `this` of a struct helper is a reference to the struct whose path it names.
    if (isStructHelperThisParam(expr)) {
      return LocalInfo::Kind::Reference;
    }
    if (const std::optional<TypeId> hirType = hirTypeIdOfBinding(expr)) {
      return bindingKindOfHirType(*currentHirModule(), *hirType);
    }
    BindingFallbackReads.fetch_add(1);
    return LocalInfo::Kind::Value;
  };
  adapters.isStringBinding = [](const HirExprView &expr) {
    if (isStructHelperThisParam(expr)) {
      return false;
    }
    if (const std::optional<TypeId> hirType = hirTypeIdOfBinding(expr)) {
      return isStringHirType(*currentHirModule(), *hirType);
    }
    BindingFallbackReads.fetch_add(1);
    return false;
  };
  adapters.isFileErrorBinding = [](const HirExprView &expr) {
    if (isStructHelperThisParam(expr)) {
      return false;
    }
    if (const std::optional<TypeId> hirType = hirTypeIdOfBinding(expr)) {
      return isFileErrorHirType(*currentHirModule(), *hirType);
    }
    BindingFallbackReads.fetch_add(1);
    return false;
  };
  adapters.bindingValueKind = [](const HirExprView &expr, LocalInfo::Kind kind) {
    if (isStructHelperThisParam(expr)) {
      return LocalInfo::ValueKind::Unknown;
    }
    if (const std::optional<TypeId> hirType = hirTypeIdOfBinding(expr)) {
      return bindingValueKindOfHirType(*currentHirModule(), *hirType, kind);
    }
    BindingFallbackReads.fetch_add(1);
    return LocalInfo::ValueKind::Unknown;
  };
  adapters.setReferenceArrayInfo = [](const HirExprView &expr, LocalInfo &info) {
    if (isStructHelperThisParam(expr)) {
      return;
    }
    if (const std::optional<TypeId> hirType = hirTypeIdOfBinding(expr)) {
      setReferenceTargetInfoOfHirType(*currentHirModule(), *hirType, info);
      return;
    }
    BindingFallbackReads.fetch_add(1);
  };
  return adapters;
}

} // namespace primec::ir_lowerer
