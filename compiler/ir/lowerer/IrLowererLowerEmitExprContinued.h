if (const std::optional<bool> resultCombinatorResult =
        ir_lowerer::tryEmitResultCombinatorCall(resultCombinatorServices, expr, localsIn);
    resultCombinatorResult.has_value()) {
  return *resultCombinatorResult;
}
if (const std::optional<bool> resultFileResult =
        ir_lowerer::tryEmitResultFileCall(resultFileCallServices, expr, localsIn);
    resultFileResult.has_value()) {
  return *resultFileResult;
}
if (auto collectionHelpersResult =
        tryLowerEmitExprCollectionHelpers(defMap,
                                          function,
                                          nextLocal,
                                          emitExpr,
                                          allocTempLocal,
                                          emitStructCopySlots,
                                          resolveDefinitionCall,
                                          resolveExprPath,
                                          resolveStructSlotLayout,
                                          inferExprKind,
                                          inferStructExprPath,
                                          emitArrayIndexOutOfBounds,
                                          callResolutionAdapters,
                                          semanticProgram,
                                          expr,
                                          localsIn,
                                          error,
                                          stateOut.isTemporaryStructCopySource);
    collectionHelpersResult.has_value()) {
  return *collectionHelpersResult;
}
if (const std::optional<bool> tailDispatchResult =
        ir_lowerer::emitCallTailDispatch(expr, localsIn, tailCallServices);
    tailDispatchResult.has_value()) {
  return *tailDispatchResult;
}
if (const std::optional<bool> operatorResult =
        ir_lowerer::tryEmitOperatorExpr(operatorExprServices, expr, localsIn);
    operatorResult.has_value()) {
  return *operatorResult;
}
