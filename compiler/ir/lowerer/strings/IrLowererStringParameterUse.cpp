#include "strings/IrLowererStringParameterUse.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <string_view>

namespace primec::ir_lowerer {

bool isFileOpenWithPath(const HirExprView &call) {
  if (call.kind() != HirExprKind::Call || call.isMethodCall || call.args().size() != 1) {
    return false;
  }
  if (call.templateArgs().size() == 1 &&
      (call.name() == "File" || call.name() == "/std/file/File")) {
    return true;
  }
  static constexpr std::string_view OpenHelpers[] = {"/File/openRead",
                                                     "/File/openWrite",
                                                     "/File/openAppend",
                                                     "/File/open_read",
                                                     "/File/open_write",
                                                     "/File/open_append"};
  for (const std::string_view helper : OpenHelpers) {
    if (call.name() == helper) {
      return true;
    }
  }
  return false;
}

namespace {

// Whether every use of the `string` parameter `name` in `expr` reads its runtime index: see
// stringParameterUsedOnlyAsIndexReads.
bool stringParameterUseIsIndexRead(const HirExprView &expr,
                                   const std::string &name,
                                   HirExprPtr parent) {
  if (expr.kind() == HirExprKind::Name && expr.name() == name) {
    if (parent == nullptr || parent->kind() != HirExprKind::Call || parent->args().empty() ||
        HirExprPtr(parent->args().front()) != HirExprPtr(expr)) {
      return false;
    }
    if (isFileOpenWithPath(*parent)) {
      return true;
    }
    if (parent->args().size() != 1) {
      return false;
    }
    const size_t slash = parent->name().rfind('/');
    const std::string_view leaf = slash == std::string::npos
                                      ? std::string_view(parent->name())
                                      : std::string_view(parent->name()).substr(slash + 1);
    return leaf == "count" || leaf == "__pstext_literal";
  }
  for (const HirExprView arg : expr.args()) {
    if (!stringParameterUseIsIndexRead(arg, name, HirExprPtr(expr))) {
      return false;
    }
  }
  for (const HirExprView bodyArg : expr.bodyArguments()) {
    if (!stringParameterUseIsIndexRead(bodyArg, name, HirExprPtr(expr))) {
      return false;
    }
  }
  return true;
}

} // namespace

bool stringParameterUsedOnlyAsIndexReads(const HirDefinitionView &def, const std::string &name) {
  for (const HirExprView stmt : def.statements) {
    if (!stringParameterUseIsIndexRead(stmt, name, nullptr)) {
      return false;
    }
  }
  return !def.returnExpr.has_value() ||
         stringParameterUseIsIndexRead(*def.returnExpr, name, nullptr);
}

} // namespace primec::ir_lowerer
