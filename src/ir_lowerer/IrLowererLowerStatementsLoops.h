auto isLoopBlockEnvelope = [&](const Expr &candidate) -> bool {
  if (candidate.kind() != Expr::Kind::Call || candidate.isBinding || candidate.isMethodCall) {
    return false;
  }
  if (!candidate.args().empty() || !candidate.templateArgs().empty()) {
    return false;
  }
  if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
    return false;
  }
  return true;
};
if (isLoopCall(stmt)) {
  if (stmt.args().size() != 2) {
    error = "loop requires count and body";
    return false;
  }
  const Expr &countExpr = stmt.args()[0];
  if (!emitExpr(countExpr, localsIn)) {
    return false;
  }
  LocalInfo::ValueKind countKind = LocalInfo::ValueKind::Unknown;
  if (!ir_lowerer::resolveCountedLoopKind(inferExprKind(countExpr, localsIn),
                                          false,
                                          "loop count requires integer",
                                          countKind,
                                          error)) {
    return false;
  }

  ir_lowerer::CountedLoopControl loopControl;
  if (!ir_lowerer::emitCountedLoopPrologue(
          countKind,
          [&]() { return allocTempLocal(); },
          [&]() { return function.instructions.size(); },
          [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
          [&](size_t instructionIndex, int32_t imm) {
            function.instructions[instructionIndex].imm = imm;
          },
          [&]() { emitLoopCountNegative(); },
          loopControl,
          error)) {
    return false;
  }

  const Expr &body = stmt.args()[1];
  if (!isLoopBlockEnvelope(body)) {
    error = "loop body requires a block envelope";
    return false;
  }
  pushFileScope();
  LocalMap bodyLocals = localsIn;
  for (const auto &bodyStmt : body.bodyArguments()) {
    if (!emitStatement(bodyStmt, bodyLocals)) {
      return false;
    }
  }
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();

  ir_lowerer::emitCountedLoopIterationStep(
      loopControl, [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); });
  ir_lowerer::patchCountedLoopEnd(
      loopControl,
      [&]() { return function.instructions.size(); },
      [&](size_t instructionIndex, int32_t imm) {
        function.instructions[instructionIndex].imm = imm;
      });
  return true;
}
    if (isWhileCall(stmt)) {
      if (stmt.args().size() != 2) {
        error = "while requires condition and body";
        return false;
      }
      const Expr &cond = stmt.args()[0];
      const Expr &body = stmt.args()[1];
      if (!isLoopBlockEnvelope(body)) {
        error = "while body requires a block envelope";
        return false;
      }
      const size_t checkIndex = function.instructions.size();
      if (!emitScopedValueExpr(cond, localsIn)) {
        return false;
      }
      LocalInfo::ValueKind condKind = inferExprKind(cond, localsIn);
      if (condKind == LocalInfo::ValueKind::Unknown) {
        std::string builtinComparison;
        if (getBuiltinComparisonName(cond, builtinComparison)) {
          condKind = LocalInfo::ValueKind::Bool;
        }
      }
      if (condKind != LocalInfo::ValueKind::Bool) {
        error = "while condition requires bool";
        return false;
      }
      const size_t jumpEndIndex = function.instructions.size();
      function.instructions.push_back({IrOpcode::JumpIfZero, 0});

      // Each iteration's body is its own scope: its owning locals are destroyed before the
      // condition is checked again.
      pushFileScope();
      LocalMap bodyLocals = localsIn;
      if (!ir_lowerer::emitBodyStatements(body.bodyArguments(),
                                          bodyLocals,
                                          [&](const Expr &bodyStmt, LocalMap &statementLocals) {
                                            return emitStatement(bodyStmt, statementLocals);
                                          })) {
        return false;
      }
      emitFileScopeCleanup(fileScopeStack.back());
      popFileScope();

      function.instructions.push_back({IrOpcode::Jump, static_cast<uint64_t>(checkIndex)});
      const size_t endIndex = function.instructions.size();
      function.instructions[jumpEndIndex].imm = static_cast<int32_t>(endIndex);
      return true;
    }
    if (isForCall(stmt)) {
      if (stmt.args().size() != 4) {
        error = "for requires init, condition, step, and body";
        return false;
      }
      // Run `for`-init in its own cleanup frame so owning init locals are destroyed
      // immediately on loop exit rather than leaking until enclosing scope exit.
      pushFileScope();
      LocalMap loopLocals = localsIn;
      if (!emitStatement(stmt.args()[0], loopLocals)) {
        return false;
      }
      const Expr &cond = stmt.args()[1];
      const Expr &step = stmt.args()[2];
      const Expr &body = stmt.args()[3];
      if (!isLoopBlockEnvelope(body)) {
        error = "for body requires a block envelope";
        return false;
      }
      if (cond.isBinding) {
        auto isSemanticForConditionBindingCandidate = [&](const Expr &bindingExpr) {
          std::string explicitTypeName;
          std::vector<std::string> explicitTemplateArgs;
          if (!extractFirstBindingTypeTransform(
                  bindingExpr, explicitTypeName, explicitTemplateArgs)) {
            return true;
          }
          return trimTemplateTypeText(explicitTypeName) == "auto";
        };
        auto makeSemanticBindingTypeTransform = [&](const std::string &bindingTypeText) {
          Transform semanticTypeTransform;
          std::string semanticTypeBase;
          std::string semanticTypeArgList;
          if (splitTemplateTypeName(bindingTypeText, semanticTypeBase, semanticTypeArgList)) {
            semanticTypeTransform.name = trimTemplateTypeText(semanticTypeBase);
            if (!semanticTypeArgList.empty()) {
              if (!splitTemplateArgs(semanticTypeArgList, semanticTypeTransform.templateArgs)) {
                semanticTypeTransform.templateArgs.push_back(trimTemplateTypeText(semanticTypeArgList));
              }
            }
          } else {
            semanticTypeTransform.name = trimTemplateTypeText(bindingTypeText);
          }
          return semanticTypeTransform;
        };
        Expr semanticForConditionBindingExpr;
        const Expr *conditionBindingForDeclaration = &cond;
        if (callResolutionAdapters.semanticProgram != nullptr &&
            cond.semanticNodeId != 0 &&
            isSemanticForConditionBindingCandidate(cond)) {
          const SemanticProgramBindingFact *bindingFact =
              findSemanticProductBindingFact(
                  callResolutionAdapters.semanticProductTargets, cond);
          std::string bindingTypeText;
          if (bindingFact != nullptr) {
            if (bindingFact->bindingTypeTextId != InvalidSymbolId) {
              bindingTypeText = std::string(semanticProgramResolveCallTargetString(
                  *callResolutionAdapters.semanticProgram,
                  bindingFact->bindingTypeTextId));
            }
            if (bindingTypeText.empty()) {
              bindingTypeText = bindingFact->bindingTypeText;
            }
            bindingTypeText = trimTemplateTypeText(bindingTypeText);
          }
          if (bindingTypeText.empty()) {
            const std::string scopePath =
                activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
            error = "missing semantic-product for-condition binding fact: " + scopePath +
                    " -> local " + (cond.name().empty() ? std::string("<unnamed>") : cond.name());
            return false;
          }
          semanticForConditionBindingExpr = cond;
          semanticForConditionBindingExpr.semanticNodeId = 0;
          semanticForConditionBindingExpr.mutableTransforms().clear();
          semanticForConditionBindingExpr.mutableTransforms().push_back(
              makeSemanticBindingTypeTransform(bindingTypeText));
          conditionBindingForDeclaration = &semanticForConditionBindingExpr;
        }
        if (!ir_lowerer::declareForConditionBinding(
                *conditionBindingForDeclaration,
                loopLocals,
                nextLocal,
                [&](const Expr &bindingExpr) { return isBindingMutable(bindingExpr); },
                [&](const Expr &bindingExpr) { return bindingKind(bindingExpr); },
                [&](const Expr &bindingExpr) { return hasExplicitBindingTypeTransform(bindingExpr); },
                [&](const Expr &bindingExpr, LocalInfo::Kind kind) { return bindingValueKind(bindingExpr, kind); },
                [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                  return inferExprKind(valueExpr, valueLocals);
                },
                [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                  return inferStructExprPath(valueExpr, valueLocals);
                },
                [&](const Expr &bindingExpr, LocalInfo &info) { applyStructArrayInfo(bindingExpr, info); },
                [&](const Expr &bindingExpr, LocalInfo &info) { applyStructValueInfo(bindingExpr, info); },
                error)) {
          return false;
        }
      }

      const size_t checkIndex = function.instructions.size();
      LocalInfo::ValueKind condKind = LocalInfo::ValueKind::Unknown;
      if (cond.isBinding) {
        if (!ir_lowerer::emitForConditionBindingInit(
                cond,
                loopLocals,
                [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                  return emitScopedValueExpr(valueExpr, valueLocals);
                },
                [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
                error)) {
          return false;
        }
        Expr condName;
        condName.setKind(Expr::Kind::Name);
        condName.setName(cond.name());
        condName.setNamespacePrefix(cond.namespacePrefix());
        if (!emitExpr(condName, loopLocals)) {
          return false;
        }
        condKind = inferExprKind(condName, loopLocals);
      } else {
        if (!emitScopedValueExpr(cond, loopLocals)) {
          return false;
        }
        condKind = inferExprKind(cond, loopLocals);
      }
      if (condKind == LocalInfo::ValueKind::Unknown) {
        std::string builtinComparison;
        if (getBuiltinComparisonName(cond, builtinComparison)) {
          condKind = LocalInfo::ValueKind::Bool;
        }
      }
      if (condKind != LocalInfo::ValueKind::Bool) {
        error = "for condition requires bool";
        return false;
      }
      const size_t jumpEndIndex = function.instructions.size();
      function.instructions.push_back({IrOpcode::JumpIfZero, 0});

      if (!ir_lowerer::emitBodyStatementsWithFileScope(
              body.bodyArguments(),
              loopLocals,
              [&](const Expr &bodyStmt, LocalMap &bodyLocals) {
                return emitStatement(bodyStmt, bodyLocals);
              },
              [&]() { return emitStatement(step, loopLocals); },
              [&]() { pushFileScope(); },
              [&]() { emitFileScopeCleanup(fileScopeStack.back()); },
              [&]() { popFileScope(); })) {
        return false;
      }

      function.instructions.push_back({IrOpcode::Jump, static_cast<uint64_t>(checkIndex)});
      const size_t endIndex = function.instructions.size();
      function.instructions[jumpEndIndex].imm = static_cast<int32_t>(endIndex);
      emitFileScopeCleanup(fileScopeStack.back());
      popFileScope();
      return true;
    }
    if (isRepeatCall(stmt)) {
      if (stmt.args().size() != 1) {
        error = "repeat requires exactly one argument";
        return false;
      }
      if (!emitExpr(stmt.args().front(), localsIn)) {
        return false;
      }
      LocalInfo::ValueKind countKind = LocalInfo::ValueKind::Unknown;
      if (!ir_lowerer::resolveCountedLoopKind(inferExprKind(stmt.args().front(), localsIn),
                                              true,
                                              "repeat count requires integer or bool",
                                              countKind,
                                              error)) {
        return false;
      }

      ir_lowerer::CountedLoopControl loopControl;
      if (!ir_lowerer::emitCountedLoopPrologue(
              countKind,
              [&]() { return allocTempLocal(); },
              [&]() { return function.instructions.size(); },
              [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
              [&](size_t instructionIndex, int32_t imm) { function.instructions[instructionIndex].imm = imm; },
              std::function<void()>{},
              loopControl,
              error)) {
        return false;
      }

      pushFileScope();
      LocalMap bodyLocals = localsIn;
      for (const auto &bodyStmt : stmt.bodyArguments()) {
        if (!emitStatement(bodyStmt, bodyLocals)) {
          return false;
        }
      }
      emitFileScopeCleanup(fileScopeStack.back());
      popFileScope();

      ir_lowerer::emitCountedLoopIterationStep(
          loopControl,
          [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); });
      ir_lowerer::patchCountedLoopEnd(
          loopControl,
          [&]() { return function.instructions.size(); },
          [&](size_t instructionIndex, int32_t imm) { function.instructions[instructionIndex].imm = imm; });
      return true;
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
