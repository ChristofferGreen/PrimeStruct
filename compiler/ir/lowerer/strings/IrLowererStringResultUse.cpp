#include "strings/IrLowererStringResultUse.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererRecursionAnalysis.h"
#include "strings/IrLowererStringParameterUse.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <string_view>

namespace primec::ir_lowerer {

namespace {

std::string_view callLeaf(std::string_view name) {
  const size_t separator = name.find_last_of("/.");
  return separator == std::string_view::npos ? name : name.substr(separator + 1);
}

bool isPrintCall(const HirExprView &call) {
  if (call.isMethodCall) {
    return false;
  }
  const std::string_view leaf = callLeaf(call.name());
  return leaf == "print" || leaf == "print_line" || leaf == "print_error" ||
         leaf == "print_line_error";
}

// Whether the argument at `index` of `call` is a `string` parameter that the real call of its callee reads only as a
// runtime index.
bool callTakesStringIndex(
    const std::unordered_map<std::string, HirDefinitionPtr> &definitionsByPath,
    const HirExprView &call,
    size_t index) {
  if (call.isMethodCall || call.resolvedCallPath().empty()) {
    return false;
  }
  const auto calleeIt = definitionsByPath.find(call.resolvedCallPath());
  if (calleeIt == definitionsByPath.end() || calleeIt->second == nullptr ||
      index >= calleeIt->second->parameters.size()) {
    return false;
  }
  const HirExprView param = calleeIt->second->parameters[index];
  return !paramHasMutTransform(param) &&
         stringParameterUsedOnlyAsIndexReads(*calleeIt->second, param.name());
}

bool isIndexRead(const std::unordered_map<std::string, HirDefinitionPtr> &definitionsByPath,
                 const HirExprView &call,
                 HirExprPtr parent) {
  if (parent == nullptr || parent->kind() != HirExprKind::Call) {
    return false;
  }
  if (isPrintCall(*parent) || isFileOpenWithPath(*parent)) {
    return true;
  }
  if (parent->args().size() == 1 && callLeaf(parent->name()) == "count") {
    return true;
  }
  for (size_t index = 0; index < parent->args().size(); ++index) {
    if (HirExprPtr(parent->args()[index]) == HirExprPtr(call)) {
      return callTakesStringIndex(definitionsByPath, *parent, index);
    }
  }
  return false;
}

struct StringResultSites {
  const std::unordered_map<std::string, HirDefinitionPtr> &definitionsByPath;
  const std::string &path;
  std::string_view leaf;
};

bool isCallSite(const StringResultSites &sites, const HirExprView &expr) {
  return expr.kind() == HirExprKind::Call &&
         (expr.resolvedCallPath() == sites.path || callLeaf(expr.name()) == sites.leaf);
}

bool sitesAreIndexReads(const StringResultSites &sites,
                        const HirExprView &expr,
                        HirExprPtr parent) {
  if (isCallSite(sites, expr) && !isIndexRead(sites.definitionsByPath, expr, parent)) {
    return false;
  }
  for (const HirExprView arg : expr.args()) {
    if (!sitesAreIndexReads(sites, arg, HirExprPtr(expr))) {
      return false;
    }
  }
  for (const HirExprView bodyArg : expr.bodyArguments()) {
    if (!sitesAreIndexReads(sites, bodyArg, HirExprPtr(expr))) {
      return false;
    }
  }
  return true;
}

} // namespace

bool hasStringResult(const HirDefinitionView &def) {
  for (const HirExprTransformView transform : def.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      return trimTemplateTypeText(transform.templateArgs.front()) == "string";
    }
  }
  return false;
}

bool stringResultUsedOnlyAsIndexReads(
    const std::unordered_map<std::string, HirDefinitionPtr> &definitionsByPath,
    const std::unordered_set<std::string> &reachable,
    const HirDefinitionView &def) {
  const StringResultSites sites{definitionsByPath, def.fullPath, callLeaf(def.fullPath)};
  for (const std::string &path : reachable) {
    const auto callerIt = definitionsByPath.find(path);
    if (callerIt == definitionsByPath.end() || callerIt->second == nullptr) {
      continue;
    }
    const HirDefinitionView &caller = *callerIt->second;
    for (const HirExprView stmt : caller.statements) {
      if (!sitesAreIndexReads(sites, stmt, nullptr)) {
        return false;
      }
    }
    if (caller.returnExpr.has_value() && !sitesAreIndexReads(sites, *caller.returnExpr, nullptr)) {
      return false;
    }
  }
  return true;
}

} // namespace primec::ir_lowerer
