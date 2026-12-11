#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"

namespace primec::semantics {

bool TypeCheckerExprs::validateExprLateMapSoaBuiltins(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::string &resolved,
    bool resolvedMethod,
    const ExprLateMapSoaBuiltinContext &context,
    bool &handledOut) {
  handledOut = false;
  if (context.dispatchResolvers == nullptr ||
      context.resolveVectorTarget == nullptr ||
      context.resolveSoaVectorTarget == nullptr) {
    return true;
  }

  ExprMapSoaBuiltinContext mapSoaBuiltinContext;
  mapSoaBuiltinContext.shouldBuiltinValidateBareKeyValueContainsCall =
      context.shouldBuiltinValidateBareKeyValueContainsCall;
  mapSoaBuiltinContext.resolveKeyValueKeyType = [&](const Expr &target,
                                                    std::string &keyValueKeyTypeOut) {
    return nameResolver_.resolveKeyValueKeyType(
        target, *context.dispatchResolvers, keyValueKeyTypeOut);
  };
  mapSoaBuiltinContext.resolveVectorTarget =
      [&](const Expr &target, std::string &elemTypeOut) {
        return context.resolveVectorTarget(target, elemTypeOut);
      };
  mapSoaBuiltinContext.resolveSoaVectorTarget =
      [&](const Expr &target, std::string &elemTypeOut) {
        return context.resolveSoaVectorTarget(target, elemTypeOut);
      };
  mapSoaBuiltinContext.resolveStringTarget = [&](const Expr &target) {
    return nameResolver_.isStringExprForArgumentValidation(target, *context.dispatchResolvers);
  };
  mapSoaBuiltinContext.bareKeyValueHelperOperandIndices =
      [&](const Expr &target, size_t &receiverIndexOut, size_t &keyIndexOut) {
        return nameResolver_.bareKeyValueHelperOperandIndices(
            target, *context.dispatchResolvers, receiverIndexOut, keyIndexOut);
      };
  mapSoaBuiltinContext.isNamedArgsPackMethodAccessCall = [&](const Expr &target) {
    return nameResolver_.isNamedArgsPackMethodAccessCall(target, *context.dispatchResolvers);
  };
  mapSoaBuiltinContext.isNamedArgsPackWrappedFileBuiltinAccessCall = [&](const Expr &target) {
    return nameResolver_.isNamedArgsPackWrappedFileBuiltinAccessCall(target,
                                                                     *context.dispatchResolvers);
  };
  return validateExprMapSoaBuiltins(params, locals, expr, resolved,
                                    resolvedMethod, mapSoaBuiltinContext,
                                    handledOut);
}

} // namespace primec::semantics
