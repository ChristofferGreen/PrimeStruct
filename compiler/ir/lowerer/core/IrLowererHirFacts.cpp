#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

const HirResolvedCallTargets *findHirCallTargets(const HirExprView &expr) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || expr.semanticNodeId == 0) {
    return nullptr;
  }
  return index->findCallTargets(expr.semanticNodeId);
}

std::string hirCallTargetPath(SymbolId pathId) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || pathId == InvalidSymbolId) {
    return {};
  }
  return std::string(index->module().resolveSymbol(pathId));
}

} // namespace

std::string resolveHirTypeText(const std::string &text, SymbolId textId) {
  if (textId != InvalidSymbolId) {
    std::string resolved(hirString(textId));
    if (!resolved.empty()) {
      return trimTemplateTypeText(resolved);
    }
  }
  return trimTemplateTypeText(text);
}

std::string findHirDirectCallTarget(const HirExprView &expr) {
  const HirResolvedCallTargets *targets = findHirCallTargets(expr);
  return targets == nullptr ? std::string{} : hirCallTargetPath(targets->directPathId);
}

std::optional<StdlibSurfaceId> findHirDirectCallStdlibSurfaceId(const HirExprView &expr) {
  const HirResolvedCallTargets *targets = findHirCallTargets(expr);
  return targets == nullptr ? std::nullopt : targets->directSurfaceId;
}

std::string findHirMethodCallTarget(const HirExprView &expr) {
  const HirResolvedCallTargets *targets = findHirCallTargets(expr);
  return targets == nullptr ? std::string{} : hirCallTargetPath(targets->methodPathId);
}

std::optional<StdlibSurfaceId> findHirMethodCallStdlibSurfaceId(const HirExprView &expr) {
  const HirResolvedCallTargets *targets = findHirCallTargets(expr);
  return targets == nullptr ? std::nullopt : targets->methodSurfaceId;
}

std::string findHirBridgePathChoice(const HirExprView &expr) {
  const HirResolvedCallTargets *targets = findHirCallTargets(expr);
  return targets == nullptr ? std::string{} : hirCallTargetPath(targets->bridgeChoicePathId);
}

std::optional<StdlibSurfaceId> findHirBridgePathChoiceStdlibSurfaceId(const HirExprView &expr) {
  const HirResolvedCallTargets *targets = findHirCallTargets(expr);
  return targets == nullptr ? std::nullopt : targets->bridgeChoiceSurfaceId;
}

std::string hirModuleEntryPath() {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr) {
    return {};
  }
  return std::string(index->module().resolveSymbol(index->module().entryPathId));
}

bool lookupHirCallTarget(const HirExprView &expr,
                         HirCallTargetKind kind,
                         HirCallTarget &targetOut) {
  targetOut = {};
  switch (kind) {
  case HirCallTargetKind::DirectCall:
    targetOut.resolvedPath = findHirDirectCallTarget(expr);
    targetOut.stdlibSurfaceId = findHirDirectCallStdlibSurfaceId(expr);
    break;
  case HirCallTargetKind::MethodCall:
    targetOut.resolvedPath = findHirMethodCallTarget(expr);
    targetOut.stdlibSurfaceId = findHirMethodCallStdlibSurfaceId(expr);
    break;
  case HirCallTargetKind::BridgePathChoice:
    targetOut.resolvedPath = findHirBridgePathChoice(expr);
    targetOut.stdlibSurfaceId = findHirBridgePathChoiceStdlibSurfaceId(expr);
    break;
  }
  return !targetOut.resolvedPath.empty();
}

bool resolveHirPreflightSoftwareNumericType(std::string_view &found, std::string &error) {
  found = {};
  const HirIndex *index = currentHirIndex();
  if (index == nullptr) {
    return true;
  }
  const HirModule &module = index->module();
  if (!module.hasSoftwareNumericType && module.firstSoftwareNumericTypeId == InvalidSymbolId) {
    return true;
  }
  if (module.firstSoftwareNumericTypeId == InvalidSymbolId) {
    error = "missing semantic-product lowerer preflight software numeric type id";
    return false;
  }
  found = module.resolveSymbol(module.firstSoftwareNumericTypeId);
  if (found.empty()) {
    error = "stale semantic-product lowerer preflight software numeric type id";
    return false;
  }
  return true;
}

bool resolveHirPreflightRuntimeReflectionPath(std::string_view &found, std::string &error) {
  found = {};
  const HirIndex *index = currentHirIndex();
  if (index == nullptr) {
    return true;
  }
  const HirModule &module = index->module();
  if (!module.hasRuntimeReflectionPath && module.firstRuntimeReflectionPathId == InvalidSymbolId &&
      !module.runtimeReflectionUsesObjectTable) {
    return true;
  }
  if (module.firstRuntimeReflectionPathId == InvalidSymbolId) {
    error = "missing semantic-product lowerer preflight runtime reflection path id";
    return false;
  }
  found = module.resolveSymbol(module.firstRuntimeReflectionPathId);
  if (found.empty()) {
    error = "stale semantic-product lowerer preflight runtime reflection path id";
    return false;
  }
  return true;
}

bool hirRuntimeReflectionUsesObjectTable() {
  const HirIndex *index = currentHirIndex();
  return index != nullptr && index->module().firstRuntimeReflectionPathId != InvalidSymbolId &&
         index->module().runtimeReflectionUsesObjectTable;
}

bool hirKeyValueAccessHelperKeepsBuiltinReturn(std::string_view helperPath) {
  if (!hasHirPublishedFacts() || helperPath.empty()) {
    return true;
  }
  const SemanticProgramReturnFact *returnFact = findHirReturnFactByPath(helperPath);
  if (returnFact == nullptr) {
    return true;
  }
  std::string structPath = returnFact->structPathId != InvalidSymbolId
                               ? std::string(hirString(returnFact->structPathId))
                               : returnFact->structPath;
  structPath = trimTemplateTypeText(structPath);
  if (!structPath.empty() && structPath.front() == '/') {
    structPath.erase(structPath.begin());
  }
  if (structPath.empty()) {
    return true;
  }
  return structPath == "map" || structPath == "vector" || structPath == "array";
}

} // namespace primec::ir_lowerer
