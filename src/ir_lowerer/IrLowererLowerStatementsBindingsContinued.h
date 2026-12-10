if (!ir_lowerer::resolveStructInitializerSurface(
        stmt,
        init,
        std::move(initStruct),
        ir_lowerer::StructInitializerServices{
            structNames, defMap, resolveStructTypeName, resolveExprPath},
        initCallee,
        info,
        error)) {
  return false;
}
        // An owning struct local is destroyed when its scope ends unless it was moved out
        // (docs/spec/value-lifecycle.md): set its drop flag and register it with the scope.
        const auto registerOwnedStructLocal = [&](LocalInfo &ownedInfo) {
          ir_lowerer::registerOwnedStructLocal(
              setupStage,
              defMap,
              [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                return resolveStructSlotLayout(path, layoutOut);
              },
              [&]() { return allocTempLocal(); },
              ownedInfo);
        };
        const std::function<void(LocalInfo &)> registerOwnedStruct = registerOwnedStructLocal;
        const ir_lowerer::BindingInitContext bindingInit{stmt,
                                                         init,
                                                         initCallee,
                                                         info,
                                                         localsIn,
                                                         nextLocal,
                                                         function.instructions,
                                                         emitExpr,
                                                         registerOwnedStruct};
        const ir_lowerer::BindingInitOutcome mapLikeOutcome =
            ir_lowerer::lowerMapLikeBindingInit(bindingInit);
        if (mapLikeOutcome == ir_lowerer::BindingInitOutcome::Failed) {
          return false;
        }
        if (mapLikeOutcome == ir_lowerer::BindingInitOutcome::Lowered) {
          return true;
        }
        StructSlotLayout layout;
        if (!resolveStructSlotLayout(info.structTypeName, layout)) {
          return false;
        }
        const int32_t baseLocal = nextLocal;
        nextLocal += layout.totalSlots;
        info.index = nextLocal++;
        function.instructions.push_back(
            {IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1))});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
        if (ir_lowerer::isOwnStructBraceConstructorInit(bindingInit)) {
          const ir_lowerer::BraceConstructorServices
              braceServices{
                  structNames,
                  [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
                    return resolveStructSlotLayout(structPath, layoutOut);
                  },
                  [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
                    return inferExprKind(candidateExpr, candidateLocals);
                  },
                  [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
                    return inferStructExprPath(candidateExpr, candidateLocals);
                  },
                  [&](const Expr &fieldParam,
                      const LocalMap &fieldLocals,
                      LocalInfo &infoOut,
                      std::string &errorOut) {
                    return ir_lowerer::inferCallParameterLocalInfo(fieldParam,
                                                                   fieldLocals,
                                                                   isBindingMutable,
                                                                   hasExplicitBindingTypeTransform,
                                                                   bindingKind,
                                                                   bindingValueKind,
                                                                   inferExprKind,
                                                                   isFileErrorBinding,
                                                                   setReferenceArrayInfo,
                                                                   applyStructArrayInfo,
                                                                   applyStructValueInfo,
                                                                   isStringBinding,
                                                                   infoOut,
                                                                   errorOut,
                                                                   [&](const Expr &callExpr,
                                                                       const LocalMap &callLocals) {
                                                                     return resolveMethodCallDefinition(callExpr,
                                                                                                        callLocals);
                                                                   },
                                                                   [&](const Expr &callExpr) {
                                                                     return resolveDefinitionCall(callExpr);
                                                                   },
                                                                   [&](const std::string &definitionPath,
                                                                       ReturnInfo &returnInfo) {
                                                                     return getReturnInfo(definitionPath, returnInfo);
                                                                   },
                                                                   callResolutionAdapters.semanticProgram,
                                                                   &callResolutionAdapters.semanticProductTargets.semanticIndex);
                  },
                  [&](int32_t destBase, int32_t srcPtrLocal, int32_t slotCount) {
                    return emitStructCopySlots(destBase, srcPtrLocal, slotCount);
                  },
                  [&]() { return allocTempLocal(); },
                  [&](const std::string &path) -> const Definition * {
                    auto copyIt = defMap.find(path + "/Copy");
                    return copyIt == defMap.end() ? nullptr : copyIt->second;
                  },
                  emitInlineDefinitionCall,
                  [&](const Expr &argExpr, const LocalMap &argLocals) {
                    return isTemporaryStructCopySource(argExpr, argLocals);
                  },
                  ir_lowerer::makeReturnedArrayFieldInit(function.instructions,
                                                         allocTempLocal,
                                                         setupStage.returnedArrayResult,
                                                         resolveDefinitionCall)};
          return ir_lowerer::lowerBraceConstructorBindingInit(
              bindingInit, braceServices, baseLocal, error);
        }
        const ir_lowerer::StructCopyServices copyServices{
            [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
              return resolveStructSlotLayout(structPath, layoutOut);
            },
            [&](const Expr &valueExpr, const LocalMap &valueLocals) {
              return inferExprKind(valueExpr, valueLocals);
            },
            [&]() { return allocTempLocal(); },
            [&](int32_t destBase, int32_t srcPtrLocal, int32_t slotCount) {
              return emitStructCopySlots(destBase, srcPtrLocal, slotCount);
            },
            [&]() { emitArrayIndexOutOfBounds(); },
            [&](const std::string &path) -> const Definition * {
              auto copyIt = defMap.find(path + "/Copy");
              return copyIt == defMap.end() ? nullptr : copyIt->second;
            },
            emitInlineDefinitionCall,
            [&](const Expr &argExpr, const LocalMap &argLocals) {
              return isTemporaryStructCopySource(argExpr, argLocals);
            },
            [&](const Expr &callExpr, const LocalMap &callLocals) {
              return resolveMethodCallDefinition(callExpr, callLocals);
            },
            [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
            [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
              return getReturnInfo(definitionPath, returnInfo);
            },
            callResolutionAdapters.semanticProgram,
            &callResolutionAdapters.semanticProductTargets.semanticIndex};
        return ir_lowerer::lowerStructCopyBindingInit(
            bindingInit, copyServices, layout.totalSlots, baseLocal, error);
        }

      if (valueKind == LocalInfo::ValueKind::String && kind == LocalInfo::Kind::Value) {
        if (!ir_lowerer::emitStringStatementBindingInitializer(
                stmt,
                init,
                localsIn,
                nextLocal,
                function.instructions,
                [&](const Expr &bindingExpr) { return isBindingMutable(bindingExpr); },
                [&](const std::string &decoded) { return internString(decoded); },
                [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                  return emitExpr(valueExpr, valueLocals);
                },
                [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                  return inferExprKind(valueExpr, valueLocals);
                },
                [&]() { return allocTempLocal(); },
                [&](const Expr &entryArgsExpr, const LocalMap &valueLocals) {
                  return isEntryArgsName(entryArgsExpr, valueLocals);
                },
                [&]() { emitArrayIndexOutOfBounds(); },
                error)) {
          return false;
        }
        return true;
      }
      if (valueKind == LocalInfo::ValueKind::Unknown &&
          !hasKeyValueKinds(info) &&
          kind != LocalInfo::Kind::Array &&
          kind != LocalInfo::Kind::Vector &&
          info.structTypeName.empty() &&
          !info.isSoaVector &&
          info.kind != LocalInfo::Kind::Pointer &&
          info.kind != LocalInfo::Kind::Reference) {
        error = "native backend requires typed bindings";
        return false;
      }
      // A struct whose fields are all one scalar kind lives as an array local, a pointer to its
      // slots. Initialized from another such binding or from an element it gets slots of its own,
      // so a write to either leaves the other intact (docs/spec/value-lifecycle.md, Copies); a
      // temporary is taken over as is. (A static field such as `ColorFormat.Bgra8Unorm` lowers
      // to its scalar value, not to an address, so other places keep the plain store.)
      if (info.kind == LocalInfo::Kind::Array && info.structFieldCount > 0 &&
          !info.structTypeName.empty() &&
          ir_lowerer::isScalarStructPlaceSource(
              init, localsIn, info.structTypeName, isTemporaryStructCopySource(init, localsIn))) {
        StructSlotLayout layout;
        if (!resolveStructSlotLayout(info.structTypeName, layout)) {
          return false;
        }
        if (!emitExpr(init, localsIn)) {
          return false;
        }
        const int32_t srcPtrLocal = allocTempLocal();
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal)});
        const int32_t baseLocal = nextLocal;
        nextLocal += layout.totalSlots;
        if (!emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
          return false;
        }
        info.index = nextLocal++;
        function.instructions.push_back(
            {IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
        localsIn.emplace(stmt.name(), info);
        return true;
      }
      return ir_lowerer::lowerValueBindingInit(
          stmt,
          init,
          bindingTypeExprRef,
          info,
          localsIn,
          setupStage,
          ir_lowerer::ValueBindingServices{
              [&](const Expr &e, const LocalMap &m) { return emitExpr(e, m); },
              [&](const Expr &e) { return resolveDefinitionCall(e); },
              [&](const Expr &e, const LocalMap &m) { return resolveMethodCallDefinition(e, m); },
              [&](const Expr &e, const LocalMap &m) { return isTemporaryStructCopySource(e, m); },
              [&]() { return allocTempLocal(); },
              initializerMakesFreshSoa,
              initializerMakesFreshBuiltinVector,
              ir_lowerer::BuiltinVectorBindingServices{defMap,
                                                       resolveStructTypeName,
                                                       resolveStructSlotLayout,
                                                       emitStructCopySlots,
                                                       [&]() { return allocTempLocal(); },
                                                       emitInlineDefinitionCall,
                                                       [&](const Expr &e, const LocalMap &m) {
                                                         return isTemporaryStructCopySource(e, m);
                                                       },
                                                       [&](const Expr &e, const LocalMap &m) {
                                                         return isPlaceInStatementVectorTemporary(
                                                             e, m);
                                                       }}},
          error);
      }
    if (isSimpleCallName(stmt, "init") && stmt.args().size() == 2 &&
        stmt.args()[1].kind() == Expr::Kind::Name) {
      // The initialized storage (a container slot, for example) owns the value now.
      ir_lowerer::emitReleaseDropFlag(
          localsIn, stmt.args()[1].name(), [&](IrOpcode op, uint64_t imm) {
            function.instructions.push_back({op, imm});
          });
    }
    const auto uninitializedInitDropResult =
        ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            stmt,
            localsIn,
            function.instructions,
            [&](const Expr &storageExpr,
                const LocalMap &valueLocals,
                ir_lowerer::UninitializedStorageAccessInfo &accessOut,
                bool &resolvedOut) {
              return resolveUninitializedStorage(storageExpr, valueLocals, accessOut, resolvedOut);
            },
            [&](const Expr &valueExpr, const LocalMap &valueLocals) {
              return emitExpr(valueExpr, valueLocals);
            },
            [&](const std::string &structPath, ir_lowerer::StructSlotLayoutInfo &layoutOut) {
              if (const Definition *sumDef = sumHelpers.resolveSumDefinitionByPath(structPath)) {
                int32_t totalSlots = 0;
                if (!sumHelpers.loweredSumSlotCount(*sumDef, totalSlots)) {
                  return false;
                }
                layoutOut = {};
                layoutOut.structPath = sumDef->fullPath;
                layoutOut.totalSlots = totalSlots;
                return true;
              }
              return resolveStructSlotLayout(structPath, layoutOut);
            },
            [&]() { return allocTempLocal(); },
            [&](int32_t destPtrLocal, int32_t srcPtrLocal, int32_t slotCount) {
              return emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
            },
            [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
            error,
            [&](const ir_lowerer::UninitializedStorageAccessInfo &access,
                int32_t valuePtrLocal,
                bool &handledOut) {
              handledOut = false;
              const Definition *sumDef =
                  sumHelpers.resolveSumDefinitionByPath(access.typeInfo.structPath);
              if (sumDef == nullptr) {
                // A struct value dropped from storage (a container slot) runs its destroy helpers.
                const std::string &structPath = access.typeInfo.structPath;
                const auto findDestroyHelper = [&](const std::string &path) {
                  return ir_lowerer::findStackDestroyHelper(defMap, path);
                };
                const auto resolveLayout = [&](const std::string &path,
                                               StructSlotLayoutInfo &layoutOut) {
                  return resolveStructSlotLayout(path, layoutOut);
                };
                if (structPath.empty() || !ir_lowerer::structNeedsDestroyHelpers(
                                              structPath, findDestroyHelper, resolveLayout)) {
                  return true;
                }
                handledOut = true;
                if (valuePtrLocal < 0) {
                  return true;
                }
                return ir_lowerer::emitStructDestroyHelpersFromPtr(
                    valuePtrLocal,
                    structPath,
                    findDestroyHelper,
                    resolveLayout,
                    [&]() { return allocTempLocal(); },
                    function.instructions,
                    localsIn,
                    emitInlineDefinitionCall,
                    error);
              }
              handledOut = true;
              if (valuePtrLocal < 0) {
                return true;
              }
              return sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(
                  *sumDef, valuePtrLocal, localsIn);
            },
            emitBuiltinVectorSlotInit);
    if (uninitializedInitDropResult == ir_lowerer::UninitializedStorageInitDropEmitResult::Error) {
      return false;
    }
    if (uninitializedInitDropResult == ir_lowerer::UninitializedStorageInitDropEmitResult::Emitted) {
      return true;
    }
    const auto uninitializedTakeResult = ir_lowerer::tryEmitUninitializedStorageTakeStatement(
        stmt,
        localsIn,
        function.instructions,
        [&](const Expr &storageExpr,
            const LocalMap &valueLocals,
            ir_lowerer::UninitializedStorageAccessInfo &accessOut,
            bool &resolvedOut) { return resolveUninitializedStorage(storageExpr, valueLocals, accessOut, resolvedOut); },
        [&](const Expr &valueExpr, const LocalMap &valueLocals) { return emitExpr(valueExpr, valueLocals); });
    if (uninitializedTakeResult == ir_lowerer::UninitializedStorageTakeEmitResult::Error) {
      return false;
    }
    if (uninitializedTakeResult == ir_lowerer::UninitializedStorageTakeEmitResult::Emitted) {
      return true;
    }
    const auto printPathSpaceResult = ir_lowerer::tryEmitPrintPathSpaceStatementBuiltin(
        stmt,
        localsIn,
        [&](const Expr &argExpr, const LocalMap &valueLocals, const ir_lowerer::PrintBuiltin &builtin) {
          return emitPrintArg(argExpr, valueLocals, builtin);
        },
        [&](const Expr &callExpr) -> const Definition * {
          if (callExpr.isMethodCall) {
            // A user struct method sharing a path-space builtin name
            // (`values.insert(key, value)`) is a definition call, not the
            // builtin; probe without leaking a resolution error.
            const std::string priorError = error;
            const Definition *methodDefinition =
                resolveMethodCallDefinition(callExpr, localsIn);
            error = priorError;
            return methodDefinition;
          }
          return resolveDefinitionCall(callExpr);
        },
        [&](const Expr &argExpr, const LocalMap &valueLocals) { return emitExpr(argExpr, valueLocals); },
        function.instructions,
        error);
    if (printPathSpaceResult == ir_lowerer::StatementPrintPathSpaceEmitResult::Error) {
      return false;
    }
    if (printPathSpaceResult == ir_lowerer::StatementPrintPathSpaceEmitResult::Emitted) {
      return true;
    }
    const auto pickStatementResult = sumHelpers.tryEmitPickStatement(stmt, localsIn);
    if (pickStatementResult == LoweredSumPickEmitResult::Error) {
      return false;
    }
    if (pickStatementResult == LoweredSumPickEmitResult::Emitted) {
      return true;
    }
    if (isReturnCall(stmt) && stmt.args().size() == 1 &&
        (activeInlineContext ? activeInlineContext->returnsVoid : returnsVoid)) {
      // An inferred-void definition forwarding a void call: run the call, then return.
      if (!emitStatement(stmt.args().front(), localsIn)) {
        return false;
      }
      Expr bareReturn = stmt;
      bareReturn.mutableArgs().clear();
      bareReturn.mutableArgNames().clear();
      return emitStatement(bareReturn, localsIn);
    }
    if (isReturnCall(stmt) && stmt.args().size() == 1) {
      ir_lowerer::releaseReturnedLocals(
          stmt.args().front(), localsIn, function.instructions, sumHelpers);
    }
    const std::optional<ir_lowerer::ReturnStatementInlineContext> returnInlineContext = [&]()
        -> std::optional<ir_lowerer::ReturnStatementInlineContext> {
      if (!activeInlineContext) {
        return std::nullopt;
      }
      return ir_lowerer::ReturnStatementInlineContext{
          activeInlineContext->returnsVoid,
          activeInlineContext->returnsArray,
          activeInlineContext->returnKind,
          activeInlineContext->returnLocal,
          &activeInlineContext->returnJumps,
      };
    }();
    ir_lowerer::ReturnRewrite returnRewrite;
    const Expr *emittedReturnStmt = &stmt;
    const LocalMap *emittedReturnLocals = &localsIn;
    const ir_lowerer::ReturnPrepServices returnPrepServices{
        sumHelpers,
        defMap,
        resolveStructTypeName,
        resolveStructSlotLayout,
        emitStructCopySlots,
        emitStructCopyFromPtrs,
        [&]() { return allocTempLocal(); },
        emitInlineDefinitionCall,
        [&](const Expr &e, const LocalMap &m) { return emitExpr(e, m); },
        [&](const Expr &e, const LocalMap &m) { return isTemporaryStructCopySource(e, m); },
        [&](const Expr &e, const LocalMap &m) { return inferStructExprPath(e, m); }};
    // `return(holder.values)` or `return(holders[i].values)` of a builtin vector that a place owns hands the caller a
    // vector of its own: the elements are copied into a new buffer, like a `mut` binding of the same place, and the
    // place keeps its vector (docs/spec/value-lifecycle.md, Copies). `return(local)` moves the local instead.
    if (isReturnCall(stmt) && stmt.args().size() == 1 && !fileScopeStack.empty() &&
        stmt.args().front().kind() == Expr::Kind::Call && !stmt.args().front().isBinding &&
        (stmt.args().front().isFieldAccess ||
         ir_lowerer::isElementAccessCopySourceExpr(stmt.args().front())) &&
        !isTemporaryStructCopySource(stmt.args().front(), localsIn)) {
      bool rewrittenVectorPlace = false;
      if (!ir_lowerer::rewriteReturnedVectorPlace(
              stmt,
              localsIn,
              activeInlineContext != nullptr ? activeInlineContext->defPath : function.name,
              setupStage,
              returnPrepServices,
              returnRewrite,
              rewrittenVectorPlace,
              error)) {
        return false;
      }
      if (rewrittenVectorPlace) {
        emittedReturnStmt = &returnRewrite.stmt;
        emittedReturnLocals = &returnRewrite.locals;
      }
    }
    // Stdlib Result sums are returned as sum storage pointers and never packed.
    const bool returnsStdlibResultSum = [&]() {
      const Definition *returnSumDef = extractDeclaredSumReturnDefinition();
      return returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef);
    }();
    // A function returning the stdlib Result sum always returns a pointer to its sum storage,
    // whatever the payload types, so every caller reads one representation.
    const auto emitReturnSumStorage = [&](int32_t ptrLocal, int32_t totalSlots) -> bool {
      return ir_lowerer::emitSumStorageReturn(
          ptrLocal,
          totalSlots,
          realCallStructReturnLocal,
          returnInlineContext,
          function.instructions,
          [&](int32_t destPtrLocal, int32_t srcPtrLocal, int32_t slots) {
            return emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slots);
          },
          stateOut.emitSharedReturn,
          [&]() { emitFileScopeCleanupAll(); },
          sawReturn,
          error);
    };
    const int32_t packedResultBlockSlots =
        declaredReturnDef != nullptr && realCallStructReturnLocal >= 0 && !returnsStdlibResultSum &&
                !returnInlineContext.has_value()
            ? ir_lowerer::realCallPackedResultSlots(
                  *declaredReturnDef, structNames, resolveStructSlotLayout)
            : 0;
    // An integer value that is not sum storage is a packed Result.
    const auto returnValueIsPackedResult = [&](const Expr &valueExpr) {
      return ir_lowerer::isPackedResultReturnValue(
          valueExpr,
          localsIn,
          [&](const Expr &e) { return resolveDefinitionCall(e); },
          [&](const Definition &d) {
            return sumHelpers.declaredStdlibResultSumReturn(d) != nullptr;
          },
          inferStructExprPath,
          inferExprKind);
    };
    if (isReturnCall(stmt) && stmt.args().size() == 1) {
      const Definition *returnSumDef = extractDeclaredSumReturnDefinition();
      const ir_lowerer::SumReturnResult sumReturn =
          ir_lowerer::tryEmitResultSumReturn(emittedReturnStmt->args().front(),
                                             localsIn,
                                             returnSumDef,
                                             returnsStdlibResultSum,
                                             returnValueIsPackedResult,
                                             emitReturnSumStorage,
                                             setupStage,
                                             returnPrepServices,
                                             error);
      if (sumReturn == ir_lowerer::SumReturnResult::Failed) {
        return false;
      }
      if (sumReturn == ir_lowerer::SumReturnResult::Emitted) {
        return true;
      }
      if (!ir_lowerer::stabilizeAggregateReturn(
              localsIn,
              ir_lowerer::AggregateReturnInputs{function.name,
                                                realCallStructReturnLocal,
                                                returnInlineContext.has_value(),
                                                declaredReturnIsPointerLikeHandle,
                                                packedResultBlockSlots,
                                                extractDeclaredStructReturnPath},
              setupStage,
              returnPrepServices,
              returnRewrite,
              emittedReturnStmt,
              emittedReturnLocals,
              error)) {
        return false;
      }
    }
    const auto returnResult = ir_lowerer::tryEmitReturnStatement(
        *emittedReturnStmt,
        *emittedReturnLocals,
        function.instructions,
        returnInlineContext,
        declaredReturnIsReferenceHandle,
        returnsStdlibResultSum ? std::optional<ResultReturnInfo>{} : currentReturnResult,
        returnsVoid,
        sawReturn,
        [&](const Expr &valueExpr, const LocalMap &valueLocals) {
          // `return(borrow_of(slot))` in a definition that returns a `Reference<T>` hands the reference on: the
          // address the callee yields stays an address (ReferenceCallAddressScope).
          std::optional<ir_lowerer::ReferenceCallAddressScope> addressScope;
          if (declaredReturnIsReferenceHandle && valueExpr.kind() == Expr::Kind::Call &&
              !valueExpr.isMethodCall && !valueExpr.isBinding) {
            const Definition *returnedCallee = resolveDefinitionCall(valueExpr);
            std::string referentType;
            if (returnedCallee != nullptr &&
                ir_lowerer::definitionReturnsReference(*returnedCallee, referentType)) {
              addressScope.emplace();
            }
          }
          return emitExpr(valueExpr, valueLocals);
        },
        [&](const Expr &valueExpr, const LocalMap &valueLocals) {
          return inferExprKind(valueExpr, valueLocals);
        },
        ir_lowerer::makeResolveResultExprInfoFromLocals(
            [&](const Expr &callExpr, const LocalMap &callLocals) {
              return resolveMethodCallDefinition(callExpr, callLocals);
            },
            [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
            [&](const std::string &definitionPath, ReturnInfo &returnInfoOut) {
              return getReturnInfo && getReturnInfo(definitionPath, returnInfoOut);
            },
            [&](const Expr &valueExpr, const LocalMap &valueLocals) {
              return inferExprKind(valueExpr, valueLocals);
            },
            callResolutionAdapters.semanticProgram,
            &callResolutionAdapters.semanticProductTargets.semanticIndex,
            &error),
        [&](const Expr &valueExpr, const LocalMap &valueLocals) {
          return inferArrayElementKind(valueExpr, valueLocals);
        },
        [&]() { emitFileScopeCleanupAll(); },
        error,
        stateOut.emitSharedReturn,
        ir_lowerer::makePackedResultBlockReturnAdjust(packedResultBlockSlots,
                                                      function.instructions,
                                                      allocTempLocal,
                                                      realCallStructReturnLocal,
                                                      emitStructCopyFromPtrs));
    if (returnResult == ir_lowerer::ReturnStatementEmitResult::Error) {
      return false;
    }
    if (returnResult == ir_lowerer::ReturnStatementEmitResult::Emitted) {
      // A return from a block nested in an inlined callee jumps to the call's exit, which only
      // cleans the callee body's scope: clean the scopes in between before the jump.
      if (activeInlineContext != nullptr) {
        ir_lowerer::cleanNestedScopesBeforeInlineReturn(
            setupStage,
            activeInlineContext->bodyScopeDepth,
            activeInlineContext->returnJumps,
            [&](const std::vector<int32_t> &scope) { emitFileScopeCleanup(scope); });
      }
      return true;
    }
    const auto matchIfResult = ir_lowerer::tryEmitMatchIfStatement(
        stmt,
        localsIn,
        [&](const Expr &valueExpr, const LocalMap &valueLocals) { return emitExpr(valueExpr, valueLocals); },
        [&](const Expr &valueExpr, const LocalMap &valueLocals) { return inferExprKind(valueExpr, valueLocals); },
        [&](const Expr &blockExpr, LocalMap &blockLocals) { return emitBlock(blockExpr, blockLocals); },
        [&](const Expr &loweredStmt, LocalMap &statementLocals) { return emitStatement(loweredStmt, statementLocals); },
        function.instructions,
        error);
    if (matchIfResult == ir_lowerer::StatementMatchIfEmitResult::Error) {
      return false;
    }
    if (matchIfResult == ir_lowerer::StatementMatchIfEmitResult::Emitted) {
      return true;
    }
