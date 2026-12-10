for (const auto &loopRule : {&ir_lowerer::tryEmitLoopStatement,
                             &ir_lowerer::tryEmitWhileStatement,
                             &ir_lowerer::tryEmitForStatement,
                             &ir_lowerer::tryEmitRepeatStatement}) {
  if (const std::optional<bool> loopResult = loopRule(stmt, localsIn, loopStatementServices);
      loopResult.has_value()) {
    return *loopResult;
  }
}
    if (stmt.kind() == Expr::Kind::Call && isBlockCall(stmt) && stmt.hasBodyArguments &&
        resolveDefinitionCall(stmt) == nullptr) {
      if (!stmt.args().empty() || !stmt.templateArgs().empty() ||
          hasNamedArguments(stmt.argNames())) {
        error = "block does not accept arguments";
        return false;
      }
      std::optional<OnErrorHandler> blockOnError;
      auto definitionExists = [&](const std::string &path) {
        return defMap.find(path) != defMap.end();
      };
      if (!ir_lowerer::parseOnErrorTransform(stmt.transforms(),
                                             stmt.namespacePrefix(),
                                             "block",
                                             resolveExprPath,
                                             definitionExists,
                                             blockOnError,
                                             error)) {
        return false;
      }
      // A block inherits the handler in force; its own `on_error` overrides it for the block and what is nested in it.
      OnErrorScope onErrorScope(currentOnError,
                                blockOnError.has_value() ? blockOnError : currentOnError);
      pushFileScope();
      LocalMap blockLocals = localsIn;
      for (const auto &bodyStmt : stmt.bodyArguments()) {
        if (!emitStatement(bodyStmt, blockLocals)) {
          return false;
        }
      }
      emitFileScopeCleanup(fileScopeStack.back());
      popFileScope();
      return true;
    }
    if (stmt.kind() == Expr::Kind::Call) {
      if ((stmt.hasBodyArguments || !stmt.bodyArguments().empty()) && !isBlockCall(stmt)) {
        Expr callExpr = stmt;
        callExpr.mutableBodyArguments().clear();
        callExpr.hasBodyArguments = false;
        const Definition *callee = nullptr;
        if (callExpr.isMethodCall && !isArrayCountCall(callExpr, localsIn) && !isStringCountCall(callExpr, localsIn) &&
            !isVectorCapacityCall(callExpr, localsIn)) {
          callee = resolveMethodCallDefinition(callExpr, localsIn);
          if (!callee) {
            return false;
          }
        } else {
          callee = resolveDefinitionCall(callExpr);
          if (!callee) {
            error = "block arguments require a definition target: " + resolveExprPath(callExpr);
            return false;
          }
        }
        ReturnInfo info;
        if (!getReturnInfo(callee->fullPath, info)) {
          return false;
        }
        if (!emitInlineDefinitionCall(callExpr, *callee, localsIn, false)) {
          return false;
        }
        ir_lowerer::dropInlinedStatementResult(function.instructions, info.returnsVoid);
        pushFileScope();
        LocalMap blockLocals = localsIn;
        for (const auto &bodyExpr : stmt.bodyArguments()) {
          if (!emitStatement(bodyExpr, blockLocals)) {
            return false;
          }
        }
        emitFileScopeCleanup(fileScopeStack.back());
        popFileScope();
        return true;
      }
      if (!stmt.isMethodCall && stmt.name().rfind(vectorBackingMemberRoot(), 0) == 0) {
        if (const Definition *callee = resolveDefinitionCall(stmt)) {
          ReturnInfo info;
          if (!getReturnInfo(callee->fullPath, info)) {
            return false;
          }
          if (!emitInlineDefinitionCall(stmt, *callee, localsIn, false)) {
            return false;
          }
          ir_lowerer::dropInlinedStatementResult(function.instructions, info.returnsVoid);
          return true;
        }
      }
      // A discarded returned array is freed at the end of its statement (IrLowererReturnedArrayHoist.h).
      if (bool lowered = false; !stmt.isMethodCall && !stmt.isFieldAccess &&
                                ir_lowerer::bindDiscardedReturnedArray(
                                    returnedArrayHoistInput, localsIn, stmt, lowered)) {
        return lowered;
      }
      // A discarded owning struct result (a call whose value nobody binds) is destroyed at the
      // end of its statement (docs/spec/value-lifecycle.md).
      if (const std::string discardedStruct = discardedTemporaryStructPath(stmt, localsIn);
          !discardedStruct.empty()) {
        if (!emitExpr(stmt, localsIn)) {
          return false;
        }
        const int32_t resultPtrLocal = allocTempLocal();
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(resultPtrLocal)});
        return ir_lowerer::emitStructDestroyHelpersFromPtr(
            resultPtrLocal,
            discardedStruct,
            [&](const std::string &path) {
              return ir_lowerer::findStackDestroyHelper(defMap, path);
            },
            [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
              return resolveStructSlotLayout(path, layoutOut);
            },
            [&]() { return allocTempLocal(); },
            function.instructions,
            localsIn,
            emitInlineDefinitionCall,
            error);
      }
      // A discarded sum result destroys its active payload at the end of its statement.
      if (const std::string discardedSum = discardedTemporarySumPath(stmt, localsIn);
          !discardedSum.empty()) {
        const Definition *sumDef = sumHelpers.resolveSumDefinitionByPath(discardedSum);
        if (sumDef == nullptr || !emitExpr(stmt, localsIn)) {
          return false;
        }
        const int32_t resultPtrLocal = allocTempLocal();
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(resultPtrLocal)});
        return sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(*sumDef, resultPtrLocal, localsIn);
      }
      // A discarded fresh builtin vector (`vector<T>(...)`, or a user definition or method
      // returning one) frees its buffer and destroys its elements at the end of its statement.
      const auto resolveDiscardedCallee = ir_lowerer::makeCallOrMethodResolver(
          resolveDefinitionCall, resolveMethodCallDefinition, localsIn);
      const Definition *discardedVectorMethod = nullptr;
      if (stmt.isMethodCall &&
          ir_lowerer::isFreshBuiltinVectorExpr(
              stmt, resolveDiscardedCallee, &setupStage.inferredVectorResults)) {
        discardedVectorMethod = resolveDiscardedCallee(stmt);
      }
      if (discardedVectorMethod != nullptr ||
          ir_lowerer::isFreshBuiltinVectorExpr(
              stmt, resolveDiscardedCallee, &setupStage.inferredVectorResults)) {
        std::string elementText;
        std::string elementNamespace = stmt.namespacePrefix();
        std::string collectionName;
        if (discardedVectorMethod == nullptr && getBuiltinCollectionName(stmt, collectionName) &&
            !ir_lowerer::isUserShadowedCollectionCall(stmt, resolveDiscardedCallee)) {
          if (stmt.templateArgs().size() == 1) {
            elementText = trimTemplateTypeText(stmt.templateArgs().front());
          }
        } else if (const Definition *callee = discardedVectorMethod != nullptr
                                                  ? discardedVectorMethod
                                                  : resolveDefinitionCall(stmt);
                   callee != nullptr) {
          elementNamespace = callee->namespacePrefix;
          for (const auto &transform : callee->transforms) {
            std::string base;
            if (transform.name == "return" && transform.templateArgs.size() == 1 &&
                splitTemplateTypeName(
                    trimTemplateTypeText(transform.templateArgs.front()), base, elementText)) {
              elementText = trimTemplateTypeText(elementText);
              break;
            }
          }
          if (elementText.empty()) {
            elementText = ir_lowerer::builtinVectorResultElementText(
                *callee, &setupStage.inferredVectorResults);
          }
        }
        std::string elementStructPath;
        int32_t elementSlots = 1;
        if (!elementText.empty() &&
            ir_lowerer::resolveBuiltinVectorElementStructPath(
                elementText,
                elementNamespace,
                [&](const std::string &typeName,
                    const std::string &namespacePrefix,
                    std::string &pathOut) {
                  return resolveStructTypeName(typeName, namespacePrefix, pathOut);
                },
                elementStructPath) &&
            !elementStructPath.empty()) {
          StructSlotLayoutInfo elementLayout;
          if (resolveStructSlotLayout(elementStructPath, elementLayout) &&
              elementLayout.totalSlots > 0) {
            elementSlots = elementLayout.totalSlots;
          }
          if (!ir_lowerer::structNeedsDestroyHelpers(
                  elementStructPath,
                  [&](const std::string &path) {
                    return ir_lowerer::findStackDestroyHelper(defMap, path);
                  },
                  [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                    return resolveStructSlotLayout(path, layoutOut);
                  })) {
            elementStructPath.clear();
          }
        }
        if (!emitExpr(stmt, localsIn)) {
          return false;
        }
        const int32_t recordPtrLocal = allocTempLocal();
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(recordPtrLocal)});
        LowerSetupStageState::DropEntry entry{recordPtrLocal, -1, elementStructPath};
        entry.builtinVectorElementSlots = elementSlots;
        return emitBuiltinVectorDrop(entry);
      }
    }
