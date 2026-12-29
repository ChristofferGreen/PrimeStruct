#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <optional>
#include <string_view>

namespace primec::ir_lowerer {
namespace {

// Writes each check: the predicate, and on failure a message naming the definition and the predicate and exit code 3.
bool emitContractChecks(const HirDefinitionView &definition,
                        std::string_view messagePrefix,
                        const std::vector<RequirementContractCheck> &checks,
                        IrFunction &function,
                        const std::function<bool(const HirExprView &)> &emitPredicateExpr,
                        const InternRuntimeErrorStringFn &internString,
                        std::string &error) {
  for (const RequirementContractCheck &check : checks) {
    if (!emitPredicateExpr(check.predicate)) {
      if (error.empty()) {
        error = "failed to lower runtime contract predicate on " +
                definition.fullPath + ": " + check.sourceText;
      }
      return false;
    }
    IrLowererFunctionEmitter emitter(function);
    const std::size_t jumpToFailIndex = emitter.emitJumpPlaceholder(IrOpcode::JumpIfZero);
    const std::size_t jumpOverFailIndex = emitter.emitJumpPlaceholder(IrOpcode::Jump);
    emitter.patchJumpToHere(jumpToFailIndex);
    const std::string message =
        std::string(messagePrefix) + definition.fullPath + ": " + check.sourceText;
    const uint64_t flags = encodePrintFlags(true, true);
    const int32_t messageIndex = internString(message);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::PrintString,
              encodePrintStringImm(static_cast<uint64_t>(messageIndex), flags));
    RuntimeErrorsTrapScope::emitExitWithCodeThree(function);
    patchJumpToHere(function, jumpOverFailIndex);
  }
  return true;
}

} // namespace

bool emitRequirementContractChecks(
    const HirDefinitionView &definition,
    IrFunction &function,
    const std::function<bool(const HirExprView &)> &emitPredicateExpr,
    const InternRuntimeErrorStringFn &internString,
    std::string &error) {
  std::vector<RequirementContractCheck> checks;
  if (!collectRequirementContractChecks(definition, checks, error)) {
    return false;
  }
  return emitContractChecks(definition,
                            "requirement contract failed on ",
                            checks,
                            function,
                            emitPredicateExpr,
                            internString,
                            error);
}

bool emitEnsureContractChecks(const HirDefinitionView &definition,
                              IrFunction &function,
                              const std::function<bool(const HirExprView &)> &emitPredicateExpr,
                              const InternRuntimeErrorStringFn &internString,
                              std::string &error) {
  std::vector<RequirementContractCheck> checks;
  if (!collectEnsureContractChecks(definition, checks, error)) {
    return false;
  }
  return emitContractChecks(definition,
                            "ensure contract failed on ",
                            checks,
                            function,
                            emitPredicateExpr,
                            internString,
                            error);
}

bool lowerEnsureContracts(const HirDefinitionView &callee,
                          LocalMap &calleeLocals,
                          int32_t returnLocal,
                          LocalInfo::ValueKind returnKind,
                          IrFunction &function,
                          const std::function<bool(const HirExprView &)> &emitPredicateExpr,
                          const InternRuntimeErrorStringFn &internString,
                          std::string &error) {
  bool hasEnsure = false;
  for (const HirExprTransformView transform : callee.transforms) {
    hasEnsure = hasEnsure || transform.name == "ensure";
  }
  if (!hasEnsure) {
    return true;
  }
  const bool scalarResult =
      returnKind == LocalInfo::ValueKind::Int32 || returnKind == LocalInfo::ValueKind::Int64 ||
      returnKind == LocalInfo::ValueKind::UInt64 || returnKind == LocalInfo::ValueKind::UInt8 ||
      returnKind == LocalInfo::ValueKind::Bool;
  if (returnLocal < 0 || !scalarResult) {
    error = "ensure(...) on " + callee.fullPath + " needs an integer or bool result";
    return false;
  }
  // A local of the body that is called `result` is out of scope here; put it back afterwards.
  std::optional<LocalInfo> shadowed;
  if (const auto existing = calleeLocals.find("result"); existing != calleeLocals.end()) {
    shadowed = existing->second;
  }
  LocalInfo resultInfo;
  resultInfo.index = returnLocal;
  resultInfo.valueKind = returnKind;
  calleeLocals["result"] = resultInfo;
  const bool ok =
      emitEnsureContractChecks(callee, function, emitPredicateExpr, internString, error);
  if (shadowed.has_value()) {
    calleeLocals["result"] = *shadowed;
  } else {
    calleeLocals.erase("result");
  }
  return ok;
}

bool lowerRealCallEnsureContracts(const HirDefinitionView &callee,
                                  LocalMap &calleeLocals,
                                  size_t bodyStart,
                                  int32_t resultLocal,
                                  LocalInfo::ValueKind returnKind,
                                  IrFunction &function,
                                  const std::function<bool(const HirExprView &)> &emitPredicateExpr,
                                  const InternRuntimeErrorStringFn &internString,
                                  std::string &error) {
  bool hasEnsure = false;
  for (const HirExprTransformView transform : callee.transforms) {
    hasEnsure = hasEnsure || transform.name == "ensure";
  }
  if (!hasEnsure) {
    return true;
  }
  const bool wide =
      returnKind == LocalInfo::ValueKind::Int64 || returnKind == LocalInfo::ValueKind::UInt64;
  const bool narrow = returnKind == LocalInfo::ValueKind::Int32 ||
                      returnKind == LocalInfo::ValueKind::UInt8 ||
                      returnKind == LocalInfo::ValueKind::Bool;
  if (!wide && !narrow) {
    error = "ensure(...) on " + callee.fullPath + " needs an integer or bool result";
    return false;
  }
  IrLowererFunctionEmitter emitter(function);
  const uint64_t epilogue = emitter.currentPosition();
  emitter.rewriteReturnExitsToJump(bodyStart, epilogue);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
  if (!lowerEnsureContracts(callee,
                            calleeLocals,
                            resultLocal,
                            returnKind,
                            function,
                            emitPredicateExpr,
                            internString,
                            error)) {
    return false;
  }
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
  IrLowererFunctionEmitter(function.instructions)
      .emit(wide ? IrOpcode::ReturnI64 : IrOpcode::ReturnI32, 0);
  return true;
}

} // namespace primec::ir_lowerer
