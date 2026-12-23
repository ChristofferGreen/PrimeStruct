#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <string_view>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

// Which expressions a struct copy reads from a temporary, and how a copied temporary is disarmed so its scope does
// not destroy what the copy took over.

namespace primec::ir_lowerer {

bool emitDisarmTemporaryStructAfterCopy(
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    int32_t srcPtrLocal,
    const std::string &structPath) {
  auto emitStoreFalseAtOffset = [&](uint64_t offsetBytes) {
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
    if (offsetBytes != 0) {
      emitInstruction(IrOpcode::PushI64, offsetBytes);
      emitInstruction(IrOpcode::AddI64, 0);
    }
    emitInstruction(IrOpcode::PushI32, 0);
    emitInstruction(IrOpcode::StoreIndirect, 0);
    emitInstruction(IrOpcode::Pop, 0);
  };

  auto generatedStructLeaf = [](const std::string &path) {
    const size_t leafStart = path.find_last_of('/');
    std::string leaf = path.substr(leafStart == std::string::npos ? 0 : leafStart + 1);
    const size_t suffixStart = leaf.find("__");
    if (suffixStart != std::string::npos) {
      leaf.erase(suffixStart);
    }
    return leaf;
  };

  if (structPath.rfind(collection_helpers::kCanonicalVectorVectorType, 0) == 0) {
    emitStoreFalseAtOffset(4ull * IrSlotBytes);
    return true;
  }

  if (isExperimentalCollectionTypeName(structPath, "vector", "Vector")) {
    emitStoreFalseAtOffset(3ull * IrSlotBytes);
    return true;
  }

  const std::string leaf = generatedStructLeaf(structPath);
  if (structPath.rfind(
          collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, "SoaColumns"),
          0) == 0 ||
      leaf.rfind("SoaColumns", 0) == 0) {
    constexpr std::string_view Prefix = "SoaColumns";
    size_t cursor = Prefix.size();
    int columnCount = 0;
    while (cursor < leaf.size() && leaf[cursor] >= '0' && leaf[cursor] <= '9') {
      columnCount = columnCount * 10 + static_cast<int>(leaf[cursor] - '0');
      ++cursor;
    }
    if (columnCount >= 2 && columnCount <= 16) {
      for (int column = 0; column < columnCount; ++column) {
        emitStoreFalseAtOffset(static_cast<uint64_t>(1 + column * 5 + 4) * IrSlotBytes);
      }
    }
    return true;
  }

  if (structPath.rfind(collection_paths::memberPath(collection_paths::kSoaFolder,
                                                    collection_paths::kSoaVectorTypeName),
                       0) == 0 ||
      leaf == collection_paths::kSoaVectorTypeName) {
    emitStoreFalseAtOffset(5ull * IrSlotBytes);
    return true;
  }

  if (structPath.rfind(collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                                    collection_paths::kSoaColumnTypeName),
                       0) == 0 ||
      leaf == "SoaColumn") {
    emitStoreFalseAtOffset(4ull * IrSlotBytes);
    return true;
  }

  if (structPath.rfind(collection_helpers::kCanonicalMapMapValueType, 0) == 0) {
    emitStoreFalseAtOffset(5ull * IrSlotBytes);
    emitStoreFalseAtOffset(10ull * IrSlotBytes);
    return true;
  }

  if (isKeyValueStorageStructPath(structPath)) {
    emitStoreFalseAtOffset(3ull * IrSlotBytes);
    emitStoreFalseAtOffset(7ull * IrSlotBytes);
    return true;
  }
  return false;
}

bool shouldDisarmStructCopySourceExpr(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call) {
    return false;
  }
  if (expr.isFieldAccess) {
    return false;
  }
  // `Type{place}` parses its one positional argument as `block() { place }`; the block yields what its one
  // expression yields, so a place inside is copied exactly as the labeled `Type{[field] place}` copies it.
  if (isSimpleCallName(expr, "block") && expr.args().empty() && expr.bodyArguments().size() == 1 &&
      !expr.bodyArguments().front().isBinding) {
    return shouldDisarmStructCopySourceExpr(expr.bodyArguments().front());
  }
  // `block() { [String] e{...} e }` hands over the local the block declared; a value that is a local of an outer
  // scope, a field or an element is a place the outer scope keeps owning, which a copy duplicates.
  if (isSimpleCallName(expr, "block") && expr.args().empty() && expr.bodyArguments().size() > 1 &&
      !expr.bodyArguments().back().isBinding) {
    const HirExprView value = expr.bodyArguments().back();
    if (value.kind() != HirExprKind::Name) {
      return shouldDisarmStructCopySourceExpr(value);
    }
    for (size_t i = 0; i + 1 < expr.bodyArguments().size(); ++i) {
      if (expr.bodyArguments()[i].isBinding && expr.bodyArguments()[i].name() == value.name()) {
        return true;
      }
    }
    return false;
  }
  if (isSimpleCallName(expr, "dereference") || isSimpleCallName(expr, "location")) {
    return false;
  }
  // `try(result)` on a named Result reads the payload out of the Result's own storage, which keeps owning it: the
  // value is a copy of a place, not a temporary.
  if (isSimpleCallName(expr, "try") && expr.args().size() == 1 &&
      expr.args().front().kind() == HirExprKind::Name) {
    return false;
  }
  // `wait(task)` reads the result out of the task binding, which owns it (docs/spec/vm-design.md, Tasks).
  if (isSimpleCallName(expr, "wait") && expr.args().size() == 1 && !expr.isMethodCall &&
      expr.args().front().kind() == HirExprKind::Name) {
    return false;
  }
  // An element access (`v[i]`, `at(v, i)`, `v.at(i)`) reads a place: the slots it yields are
  // the element's own, which the container keeps owning, so a copy of them runs the Copy
  // helpers instead of disarming the element (docs/spec/value-lifecycle.md, Copies).
  if (isElementAccessCopySourceExpr(expr)) {
    return false;
  }
  return true;
}

namespace {

// Whether `callee` declares a `Reference` or `Pointer` result: the value it yields is a place that another binding
// owns (a session's data, a container's element), never a temporary to take over.
bool returnsPlace(const HirDefinitionView &callee) {
  for (const auto &transform : callee.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(
            trimTemplateTypeText(transform.templateArgs.front()), base, argText)) {
      const std::string normalizedBase = trimTemplateTypeText(base);
      return normalizedBase == "Reference" || normalizedBase == "Pointer";
    }
  }
  return false;
}

} // namespace

bool isTemporaryStructCopySourceExpr(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveCallee) {
  HirDefinitionPtr callee = nullptr;
  if (isElementAccessCopySourceExpr(expr)) {
    callee = resolveCallee ? resolveCallee(expr) : nullptr;
    return callee != nullptr && !returnsPlace(*callee);
  }
  if (!shouldDisarmStructCopySourceExpr(expr)) {
    return false;
  }
  // A call whose result is a `Reference` (`sessions.read(slot)`) yields its callee's place: a binding copies it.
  callee = expr.kind() == HirExprKind::Call && resolveCallee ? resolveCallee(expr) : nullptr;
  return callee == nullptr || !returnsPlace(*callee);
}

bool isElementAccessCopySourceExpr(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || expr.isFieldAccess || expr.args().size() != 2) {
    return false;
  }
  std::string accessName;
  return getBuiltinArrayAccessName(expr, accessName) || isSimpleCallName(expr, "at") ||
         isSimpleCallName(expr, "at_unsafe");
}

// An argument that produces a value nobody else owns (a constructor, or a call returning a value
// rather than a reference or pointer), which the callee takes over instead of borrowing: not a
// field, `dereference`/`location`, `move(x)` of a binding, a builtin element access or a method
// call result.
bool shouldDisarmStructCopySourceExpr(
    const HirExprView &expr, const std::function<bool(const HirExprView &)> &isElementPlace) {
  return !(isElementPlace && isElementPlace(expr)) && shouldDisarmStructCopySourceExpr(expr);
}

bool isOwnedTemporaryArgumentExpr(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &)> &isElementPlace) {
  if (isElementPlace && isElementPlace(expr)) {
    return false;
  }
  // `block() { temporary }` yields that temporary: a lambda converted to a `Function` boxes
  // `block() { /closure_make(captures) }` (docs/spec/value-lifecycle.md, Lambdas).
  if (isSimpleCallName(expr, "block") && expr.args().empty() && expr.bodyArguments().size() == 1) {
    return isOwnedTemporaryArgumentExpr(
        expr.bodyArguments().front(), resolveDefinitionCall, isElementPlace);
  }
  // `block() { [String] e{...} e }` yields `e`, which the block hands over: nobody else owns it.
  if (isSimpleCallName(expr, "block") && expr.args().empty() && expr.bodyArguments().size() > 1) {
    const HirExprView value = expr.bodyArguments().back();
    if (value.kind() == HirExprKind::Name) {
      for (size_t i = 0; i + 1 < expr.bodyArguments().size(); ++i) {
        if (expr.bodyArguments()[i].isBinding && expr.bodyArguments()[i].name() == value.name()) {
          return true;
        }
      }
    }
  }
  // A call shaped like an element access is a place unless it resolves to a definition (a user `at`).
  if (!isTemporaryStructCopySourceExpr(expr, resolveDefinitionCall) ||
      isSimpleCallName(expr, "move") || isSimpleCallName(expr, "borrow") ||
      (isElementAccessCopySourceExpr(expr) &&
       (!resolveDefinitionCall || resolveDefinitionCall(expr) == nullptr))) {
    return false;
  }
  if (expr.isBraceConstructor) {
    return true;
  }
  // A `pick` expression builds a result of its own, which owns what its arm yielded (`tryEmitPickExpr`).
  if (isSimpleCallName(expr, "pick") && expr.args().size() == 1 && !expr.bodyArguments().empty()) {
    return true;
  }
  // The builtin vector constructor `vector<T>(...)` has no definition and makes a vector nobody else owns.
  if (std::string collectionName; !expr.isMethodCall &&
                                  getBuiltinCollectionName(expr, collectionName) &&
                                  collectionName == "vector") {
    return true;
  }
  HirDefinitionPtr callee = resolveDefinitionCall ? resolveDefinitionCall(expr) : nullptr;
  if (callee == nullptr) {
    return false;
  }
  return !returnsPlace(*callee);
}

std::function<HirDefinitionPtr(const HirExprView &)> makeCallOrMethodResolver(
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const LocalMap &locals) {
  return [&](const HirExprView &candidate) -> HirDefinitionPtr {
    if (candidate.isMethodCall) {
      return resolveMethodCallDefinition ? resolveMethodCallDefinition(candidate, locals) : nullptr;
    }
    return resolveDefinitionCall ? resolveDefinitionCall(candidate) : nullptr;
  };
}

} // namespace primec::ir_lowerer
