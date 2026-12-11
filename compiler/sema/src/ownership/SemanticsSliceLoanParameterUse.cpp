#include "ownership/SemanticsSliceLoanParameterUse.h"

namespace primec::semantics {
namespace {

// How far the checker follows a view through calls that pass it on before it assumes the view is kept.
constexpr int MaxForwardingDepth = 6;

const Definition *ownerOf(const Definition &member, const SliceLoanProgramView &program) {
  const size_t ownerEnd = member.fullPath.rfind('/');
  if (ownerEnd == std::string::npos || ownerEnd == 0) {
    return nullptr;
  }
  const auto found = program.definitions.find(member.fullPath.substr(0, ownerEnd));
  return found == program.definitions.end() ? nullptr : found->second;
}

// The callee of `call`; `this.helper(...)` inside a struct method names a sibling of `scope`.
const Definition *
resolveCallee(const Expr &call, const Definition &scope, const SliceLoanProgramView &program) {
  if (const Definition *callee =
          resolveSliceLoanCallDefinition(call, scope.namespacePrefix, program.definitions)) {
    return callee;
  }
  if (!call.isMethodCall || !call.resolvedCallPath().empty() || call.args().empty() ||
      call.args().front().kind() != Expr::Kind::Name || call.args().front().name() != "this") {
    return nullptr;
  }
  const size_t ownerEnd = scope.fullPath.rfind('/');
  if (ownerEnd == std::string::npos || ownerEnd == 0) {
    return nullptr;
  }
  const auto found =
      program.definitions.find(scope.fullPath.substr(0, ownerEnd) + "/" + call.name());
  return found == program.definitions.end() ? nullptr : found->second;
}

bool namesTemplateArgument(const Definition *owner, const std::string &typeLeaf) {
  if (owner == nullptr) {
    return false;
  }
  for (const std::string &templateArg : owner->instanceTemplateArgs) {
    if (sliceLoanTypeLeafName(templateArg) == typeLeaf) {
      return true;
    }
  }
  return false;
}

// The parameter of `callee` that receives `arg`, when it is declared with a view type of its own.
const Expr *ownViewParameterFor(const Expr &call,
                                const Expr &arg,
                                const Definition &callee,
                                const SliceLoanProgramView &program) {
  SliceLoanMappedCallArgs mapped;
  mapSliceLoanCallArguments(call, callee, program.allStructs, mapped);
  const Expr *param = nullptr;
  for (size_t p = 0; p < mapped.ordered.size() && p < callee.parameters.size(); ++p) {
    if (mapped.ordered[p] == &arg) {
      param = &callee.parameters[p];
    }
  }
  if (param == nullptr || param->transforms().empty() ||
      !isSliceLoanViewBinding(*param,
                              callee.namespacePrefix,
                              program.carriers,
                              program.allStructs,
                              program.importAliases)) {
    return nullptr;
  }
  const std::string typeLeaf = sliceLoanTypeLeafName(param->transforms().front().name);
  if (namesTemplateArgument(&callee, typeLeaf) ||
      namesTemplateArgument(ownerOf(callee, program), typeLeaf)) {
    return nullptr;
  }
  return param;
}

bool definitionOnlyReads(const Definition &callee,
                         const std::string &param,
                         const SliceLoanProgramView &program,
                         int depth);

bool isParameterName(const Expr &expr, const std::string &param) {
  return expr.kind() == Expr::Kind::Name && expr.name() == param;
}

bool expressionOnlyReads(const Expr &expr,
                         const std::string &param,
                         const Definition &scope,
                         const SliceLoanProgramView &program,
                         int depth) {
  if (expr.kind() != Expr::Kind::Call) {
    return true;
  }
  const std::vector<Expr> &args = expr.args();
  for (size_t i = 0; i < args.size(); ++i) {
    const Expr &arg = args[i];
    if (!isParameterName(arg, param)) {
      if (!expressionOnlyReads(arg, param, scope, program, depth)) {
        return false;
      }
      continue;
    }
    const bool isReceiver = i == 0 && (expr.isMethodCall || expr.isFieldAccess) && !expr.isBinding;
    if (isReceiver) {
      continue;
    }
    if (expr.isBinding || depth >= MaxForwardingDepth) {
      return false;
    }
    const Definition *next = resolveCallee(expr, scope, program);
    const Expr *nextParam =
        next == nullptr ? nullptr : ownViewParameterFor(expr, arg, *next, program);
    if (nextParam == nullptr ||
        !definitionOnlyReads(*next, nextParam->name(), program, depth + 1)) {
      return false;
    }
  }
  for (const Expr &statement : expr.bodyArguments()) {
    if (isParameterName(statement, param) ||
        !expressionOnlyReads(statement, param, scope, program, depth)) {
      return false;
    }
  }
  return true;
}

bool definitionOnlyReads(const Definition &callee,
                         const std::string &param,
                         const SliceLoanProgramView &program,
                         int depth) {
  for (const Expr &statement : callee.statements) {
    if (isParameterName(statement, param) ||
        !expressionOnlyReads(statement, param, callee, program, depth)) {
      return false;
    }
  }
  if (callee.returnExpr.has_value() &&
      (isParameterName(*callee.returnExpr, param) ||
       !expressionOnlyReads(*callee.returnExpr, param, callee, program, depth))) {
    return false;
  }
  return true;
}

} // namespace

bool sliceLoanCallOnlyReadsViewArgument(const Expr &call,
                                        const Expr &arg,
                                        const Definition &scope,
                                        const SliceLoanProgramView &program) {
  const Definition *callee = resolveCallee(call, scope, program);
  const Expr *param =
      callee == nullptr ? nullptr : ownViewParameterFor(call, arg, *callee, program);
  return param != nullptr && definitionOnlyReads(*callee, param->name(), program, 1);
}

} // namespace primec::semantics
