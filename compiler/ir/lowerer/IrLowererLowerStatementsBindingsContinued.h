for (const auto &rule : {&ir_lowerer::tryLowerUninitializedInitDropStatement,
                         &ir_lowerer::tryLowerUninitializedTakeStatement,
                         &ir_lowerer::tryLowerPrintPathSpaceStatement,
                         &ir_lowerer::tryLowerPickStatement,
                         &ir_lowerer::tryLowerReturnStatement,
                         &ir_lowerer::tryLowerMatchIfStatement}) {
  if (const std::optional<bool> ruleResult = rule(statementServices, stmt, localsIn);
      ruleResult.has_value()) {
    return *ruleResult;
  }
}
