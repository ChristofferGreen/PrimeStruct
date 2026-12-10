for (const auto &loopRule : {&ir_lowerer::tryEmitLoopStatement,
                             &ir_lowerer::tryEmitWhileStatement,
                             &ir_lowerer::tryEmitForStatement,
                             &ir_lowerer::tryEmitRepeatStatement}) {
  if (const std::optional<bool> loopResult = loopRule(stmt, localsIn, loopStatementServices);
      loopResult.has_value()) {
    return *loopResult;
  }
}
if (const std::optional<bool> exprStatementResult =
        ir_lowerer::tryEmitExprStatement(exprStatementServices, stmt, localsIn);
    exprStatementResult.has_value()) {
  return *exprStatementResult;
}
