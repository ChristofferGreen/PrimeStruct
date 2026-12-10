#include "primec/support/CollectionHelperNames.h"
  emitFileErrorWhy = {};
  if (!ir_lowerer::runLowerReturnCallsSetup(
          {
              .function = &function,
              .internString = internString,
          },
          emitFileErrorWhy,
          error)) {
    return false;
  }
  emitMovePassthroughCall = {};
  emitUploadPassthroughCall = {};
  emitReadbackPassthroughCall = {};
  if (!ir_lowerer::runLowerExprEmitSetup(
          {},
          emitMovePassthroughCall,
          emitUploadPassthroughCall,
          emitReadbackPassthroughCall,
          error)) {
    return false;
  }

  const ir_lowerer::ReturnedArrayHoistInput returnedArrayHoistInput{
      .setupStage = setupStage,
      .resolveDefinitionCall = resolveDefinitionCall,
      .getReturnInfo = getReturnInfo,
      .inferStructExprPath = inferStructExprPath,
      .allocTempLocal = [&]() { return allocTempLocal(); },
      .emitStatement =
          [&](const Expr &hiddenStmt, LocalMap &hiddenLocals) {
            return emitStatement(hiddenStmt, hiddenLocals);
          },
  };

  const ir_lowerer::StatementTemporaryServices statementTemporaryServices{
      setupStage,
      error,
      returnedArrayHoistInput,
      emitExpr,
      emitStatement,
      allocTempLocal,
      activeInlineContext,
      resolveDefinitionCall,
      resolveMethodCallDefinition,
      inferExprKind,
      inferStructExprPath,
      [&](const Expr &e, const LocalMap &m) { return ownedTemporaryStructPath(e, m); },
      stateOut.isTemporaryStructCopySource,
      pushFileScope,
      popFileScope,
      emitFileScopeCleanup};
  auto readsStatementVectorTemporary = [&](const Expr &candidate, const LocalMap &localsIn) {
    return ir_lowerer::readsStatementVectorTemporary(
        statementTemporaryServices, candidate, localsIn);
  };
  auto isPlaceInStatementVectorTemporary = [&](const Expr &place, const LocalMap &localsIn) {
    return ir_lowerer::isPlaceInStatementVectorTemporary(
        statementTemporaryServices, place, localsIn);
  };

  const ir_lowerer::FieldAccessServices fieldAccessServices{
      setupStage,
      callResolutionAdapters,
      error,
      nextLocal,
      emitExpr,
      emitStatement,
      allocTempLocal,
      emitInlineDefinitionCall,
      resolveStructTypeName,
      resolveStructSlotLayout,
      resolveStructFieldSlot,
      inferStructExprPath,
      [&](const Expr &e, const LocalMap &m) { return discardedTemporaryStructPath(e, m); },
      valueKindFromTypeName};

  emitExpr = [&, semanticProgram](const Expr &expr, const LocalMap &localsIn) -> bool {
    if (expr.isLambda) {
      error = "IR backends do not support lambdas";
      return false;
    }
    if (const std::optional<bool> temporaryReadResult =
            ir_lowerer::tryEmitStatementTemporaryRead(statementTemporaryServices, expr, localsIn);
        temporaryReadResult.has_value()) {
      return *temporaryReadResult;
    }
    const auto moveResult = ir_lowerer::runLowerExprEmitMovePassthroughStep(
        expr,
        localsIn,
        emitMovePassthroughCall,
        [&](const Expr &argExpr, const LocalMap &argLocals) { return emitExpr(argExpr, argLocals); },
        error);
    if (moveResult != ir_lowerer::UnaryPassthroughCallResult::NotMatched) {
      if (moveResult == ir_lowerer::UnaryPassthroughCallResult::Emitted &&
          expr.args().size() == 1 && expr.args().front().kind() == Expr::Kind::Name) {
        ir_lowerer::emitReleaseDropFlag(
            localsIn, expr.args().front().name(), [&](IrOpcode op, uint64_t imm) {
              function.instructions.push_back({op, imm});
            });
      }
      return moveResult == ir_lowerer::UnaryPassthroughCallResult::Emitted;
    }
    switch (expr.kind()) {
    case Expr::Kind::Literal: {
      if (expr.intWidth == 64 || expr.isUnsigned) {
        IrInstruction inst;
        inst.op = IrOpcode::PushI64;
        inst.imm = expr.literalValue();
        function.instructions.push_back(inst);
        return true;
      }
      int64_t value = static_cast<int64_t>(expr.literalValue());
      if (value < std::numeric_limits<int32_t>::min() ||
          value > std::numeric_limits<int32_t>::max()) {
        error = "i32 literal out of range for native backend";
        return false;
      }
      IrInstruction inst;
      inst.op = IrOpcode::PushI32;
      inst.imm = static_cast<int32_t>(value);
      function.instructions.push_back(inst);
      return true;
    }
      case Expr::Kind::FloatLiteral:
        return emitFloatLiteral(expr);
      case Expr::Kind::StringLiteral:
        {
          std::string decoded;
          if (!ir_lowerer::parseLowererStringLiteral(expr.stringValue(), decoded, error)) {
            return false;
          }
          int32_t index = internString(decoded);
          function.instructions.push_back(
              {ir_lowerer::stringLiteralPushOp(IrOpcode::PushI64), static_cast<uint64_t>(index)});
          return true;
        }
      case Expr::Kind::BoolLiteral: {
        IrInstruction inst;
        inst.op = IrOpcode::PushI32;
        inst.imm = expr.boolValue ? 1 : 0;
        function.instructions.push_back(inst);
        return true;
      }
      case Expr::Kind::Name: {
        auto it = localsIn.find(expr.name());
        if (it != localsIn.end()) {
          // The wait of a task whose structs crossed in a heap block (LowerSetupStageState::TaskSpawnSite) hands
          // the arguments it lent back to their owners and frees the block.
          const auto emitTaskBlockRelease = [&](const LowerSetupStageState::TaskSpawnSite &site) {
            for (const int32_t dropFlagLocal : site.lentArgumentDropFlags) {
              function.instructions.push_back({IrOpcode::PushI32, 1});
              function.instructions.push_back(
                  {IrOpcode::StoreLocal, static_cast<uint64_t>(dropFlagLocal)});
            }
            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(site.blockLocal)});
            function.instructions.push_back({IrOpcode::HeapFree, 0});
          };
          if (it->second.taskSpawnSite >= 0 && !it->second.isTaskHandle) {
            // A struct result: the task wrote it at the block's start, and the binding's own block takes it over.
            const LowerSetupStageState::TaskSpawnSite &site =
                setupStage.taskSpawnSites[static_cast<size_t>(it->second.taskSpawnSite)];
            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(site.handleLocal)});
            function.instructions.push_back({IrOpcode::TaskWait, 0});
            function.instructions.push_back({IrOpcode::Pop, 0});
            if (!ir_lowerer::emitStructCopyFromPtrs(
                    function.instructions, it->second.index, site.blockLocal, site.resultSlots)) {
              return false;
            }
            if (it->second.dropFlagLocal >= 0) {
              function.instructions.push_back({IrOpcode::PushI32, 1});
              function.instructions.push_back(
                  {IrOpcode::StoreLocal, static_cast<uint64_t>(it->second.dropFlagLocal)});
            }
            emitTaskBlockRelease(site);
          }
          function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
          if (it->second.isTaskHandle) {
            // The only read of a task handle the checker allows is a wait (`wait(t)`, or a name in a multi-wait
            // tuple), and it consumes the handle. A `Task<void>` wait pushes 0, which its statement pops.
            if (it->second.taskSpawnSite >= 0) {
              const LowerSetupStageState::TaskSpawnSite &vectorSite =
                  setupStage.taskSpawnSites[static_cast<size_t>(it->second.taskSpawnSite)];
              if (vectorSite.resultIsVector) {
                // A vector result: the task copied the record into the block; it moves to a record of this frame,
                // whose address is the value, and the waiter owns the vector it holds.
                function.instructions.push_back({IrOpcode::TaskWait, 0});
                function.instructions.push_back({IrOpcode::Pop, 0});
                const int32_t destPtrLocal = allocTempLocal();
                function.instructions.push_back(
                    {IrOpcode::AddressOfLocal,
                     static_cast<uint64_t>(vectorSite.resultRecordLocal)});
                function.instructions.push_back(
                    {IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal)});
                if (!ir_lowerer::emitStructCopyFromPtrs(function.instructions,
                                                        destPtrLocal,
                                                        vectorSite.blockLocal,
                                                        vectorSite.resultSlots,
                                                        [&]() { return allocTempLocal(); })) {
                  return false;
                }
                emitTaskBlockRelease(vectorSite);
                function.instructions.push_back(
                    {IrOpcode::AddressOfLocal,
                     static_cast<uint64_t>(vectorSite.resultRecordLocal)});
                return true;
              }
            }
            function.instructions.push_back({IrOpcode::TaskWait, 0});
            if (it->second.taskSpawnSite >= 0) {
              emitTaskBlockRelease(
                  setupStage.taskSpawnSites[static_cast<size_t>(it->second.taskSpawnSite)]);
            }
            return true;
          }
          const bool isAggregateReference =
              it->second.kind == LocalInfo::Kind::Reference &&
              (!it->second.structTypeName.empty() || it->second.referenceToArray ||
               it->second.referenceToVector || hasKeyValueKinds(it->second) || it->second.referenceToBuffer);
          if (it->second.kind == LocalInfo::Kind::Reference && !isAggregateReference) {
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
          }
          return true;
        }
        if (hasEntryArgs && expr.name() == entryArgsName) {
          error = "native backend only supports count() on entry arguments";
          return false;
        }
        std::string mathConst;
        if (getMathConstantName(expr.name(), mathConst)) {
          double value = 0.0;
          if (mathConst == "pi") {
            value = 3.14159265358979323846;
          } else if (mathConst == "tau") {
            value = 6.28318530717958647692;
          } else if (mathConst == "e") {
            value = 2.71828182845904523536;
          }
          uint64_t bits = 0;
          std::memcpy(&bits, &value, sizeof(bits));
          function.instructions.push_back({IrOpcode::PushF64, bits});
          return true;
        }
        error = "native backend does not know identifier: " + expr.name();
        return false;
      }
      case Expr::Kind::Call: {
        if (!expr.isMethodCall && expr.args().size() == 2 && expr.argNames().size() == 2 &&
            expr.argNames()[0].has_value() && expr.argNames()[1].has_value() &&
            *expr.argNames()[0] != "values" && *expr.argNames()[1] == "values") {
          const std::string namedAccessResolvedPath = resolveExprPath(expr);
          const bool isNamedAtAccess =
              namedAccessResolvedPath == primec::soa_paths::collectionPath("vector", "at") ||
              namedAccessResolvedPath == primec::soa_paths::collectionPath("vector", "at_unsafe");
          if (isNamedAtAccess) {
            Expr reorderedExpr = expr;
            std::swap(reorderedExpr.mutableArgs()[0], reorderedExpr.mutableArgs()[1]);
            std::swap(reorderedExpr.mutableArgNames()[0], reorderedExpr.mutableArgNames()[1]);
            return emitExpr(reorderedExpr, localsIn);
          }
        }
        auto isWrapperReturnedKeyValueAccessCall = [&](const Expr &candidate) {
          if (candidate.kind() != Expr::Kind::Call || candidate.args().size() < 2 ||
              candidate.args().front().kind() != Expr::Kind::Call) {
            return false;
          }
          // `holder.items[i]`: a field of a builtin vector is a place, not a wrapper call that returns one.
          if (candidate.args().front().isFieldAccess) {
            const auto fieldInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
                candidate.args().front(),
                localsIn,
                {},
                semanticProgram,
                &callResolutionAdapters.semanticProductTargets.semanticIndex);
            if (fieldInfo.isVectorTarget && !fieldInfo.isSoaVector && !fieldInfo.isArgsPackTarget) {
              return false;
            }
          }
          std::string helperName;
          if (resolveKeyValueHelperAliasName(candidate, helperName)) {
            return helperName == "at" || helperName == "at_unsafe" ||
                   helperName == primec::collection_helpers::kAtRef ||
                   helperName == primec::collection_helpers::kAtUnsafeRef;
          }
          auto accessLeafMatches = [](std::string path) {
            path = normalizeCollectionHelperPath(std::move(path));
            const size_t leafStart = path.find_last_of('/');
            std::string leaf =
                leafStart == std::string::npos ? path : path.substr(leafStart + 1);
            if (const size_t generatedSuffix = leaf.find("__");
                generatedSuffix != std::string::npos) {
              leaf.erase(generatedSuffix);
            }
            return leaf == "at" || leaf == "at_unsafe" ||
                   leaf == primec::collection_helpers::kAtRef || leaf == primec::collection_helpers::kAtUnsafeRef;
          };
          // Vector access helpers forwarding a helper-returned vector are
          // only a struct mismatch when the helper actually yields a
          // struct; a declared scalar/string return is a valid `count(...)`
          // operand.
          auto isVectorAccessPath = [](std::string path) {
            path = normalizeCollectionHelperPath(std::move(path));
            return path.rfind("/" + std::string("vector") + "/", 0) == 0 ||
                   path.rfind(collectionMemberRoot("vector"), 0) == 0;
          };
          if (isVectorAccessPath(candidate.name()) ||
              isVectorAccessPath(resolveExprPath(candidate))) {
            const Definition *accessCallee = resolveDefinitionCall(candidate);
            if (accessCallee == nullptr) {
              // Slash-method receivers (`wrapValues()./<helper>(i)`) do not
              // resolve through resolveDefinitionCall; look the explicit
              // helper path up directly.
              for (const std::string &accessPath : {resolveExprPath(candidate), candidate.name()}) {
                auto accessIt = defMap.find(accessPath);
                if (accessIt != defMap.end() && accessIt->second != nullptr) {
                  accessCallee = accessIt->second;
                  break;
                }
              }
            }
            if (accessCallee != nullptr && getReturnInfo) {
              ReturnInfo accessReturnInfo;
              if (getReturnInfo(accessCallee->fullPath, accessReturnInfo) &&
                  !accessReturnInfo.returnsVoid &&
                  !accessReturnInfo.returnsArray &&
                  !accessReturnInfo.isResult &&
                  accessReturnInfo.kind != LocalInfo::ValueKind::Unknown) {
                return false;
              }
            }
          }
          if (accessLeafMatches(candidate.name()) ||
              accessLeafMatches(resolveExprPath(candidate))) {
            return true;
          }
          if (!candidate.namespacePrefix().empty()) {
            std::string scoped = candidate.namespacePrefix();
            if (!scoped.empty() && scoped.back() != '/') {
              scoped.push_back('/');
            }
            scoped += candidate.name();
            return accessLeafMatches(scoped);
          }
          return false;
        };
        // An element of a builtin `vector<vector<T>>` field is an inline vector record, not a
        // struct a wrapper returned.
        if (expr.args().size() == 1 && !expr.isFieldAccess &&
            isWrapperReturnedKeyValueAccessCall(expr.args().front()) &&
            !readsStatementVectorTemporary(expr.args().front(), localsIn) &&
            !ir_lowerer::isNestedBuiltinVectorElementAccess(
                expr.args().front(),
                localsIn,
                semanticProgram,
                &callResolutionAdapters.semanticProductTargets.semanticIndex)) {
          error = "struct parameter type mismatch";
          return false;
        }
        if (!expr.isMethodCall && !expr.isFieldAccess && expr.transforms().empty() &&
            isSimpleCallName(expr, "wait") && expr.args().size() == 1 && !expr.hasBodyArguments &&
            expr.bodyArguments().empty() && expr.templateArgs().empty()) {
          return emitExpr(expr.args().front(), localsIn);
        }
        if (!expr.isMethodCall && !expr.isFieldAccess && expr.transforms().empty() &&
            isSimpleCallName(expr, "wait") && expr.args().size() > 1 && !expr.hasBodyArguments &&
            expr.bodyArguments().empty() && expr.templateArgs().empty()) {
          // A multi-wait that is still a call waits tasks without results (one with results is a tuple
          // constructor by now): each handle in order, and the last wait's 0 is the call's value, which its
          // statement pops.
          for (size_t argIndex = 0; argIndex < expr.args().size(); ++argIndex) {
            if (!emitExpr(expr.args()[argIndex], localsIn)) {
              return false;
            }
            if (argIndex + 1 < expr.args().size()) {
              function.instructions.push_back({IrOpcode::Pop, 0});
            }
          }
          return true;
        }
        const auto pickExprResult = sumHelpers.tryEmitPickExpr(expr, localsIn);
        if (pickExprResult == LoweredSumPickEmitResult::Error) {
          return false;
        }
        if (pickExprResult == LoweredSumPickEmitResult::Emitted) {
          return true;
        }
        if (!expr.isMethodCall && !expr.isFieldAccess) {
          if (const Definition *sumDef =
                  sumHelpers.resolveSumDefinitionForTypeText(expr.name(), expr.namespacePrefix());
              sumDef != nullptr) {
            (void)sumDef;
            return sumHelpers.tryEmitLoweredSumConstructorExpr(expr, localsIn);
          }
        }
        auto appendTypeTextCandidate = [&](std::vector<std::string> &candidateTypeTexts,
                                           const std::string &typeText,
                                           SymbolId typeTextId) {
          ir_lowerer::appendSemanticProductTypeTextCandidate(
              callResolutionAdapters.semanticProductTargets,
              candidateTypeTexts,
              typeText,
              typeTextId);
        };
        if (expr.isFieldAccess) {
          return ir_lowerer::emitFieldAccess(fieldAccessServices, expr, localsIn);
        }
        if (!expr.isMethodCall && !expr.args().empty()) {
          std::string canonicalKeyValueHelperName;
          if (resolveKeyValueHelperAliasName(expr, canonicalKeyValueHelperName) &&
              resolveDefinitionCall(expr) == nullptr &&
              (canonicalKeyValueHelperName == "count" ||
               canonicalKeyValueHelperName == "contains" ||
               canonicalKeyValueHelperName == "tryAt" ||
               primec::collection_helpers::isInsertHelperName(canonicalKeyValueHelperName)) &&
              ((expr.name().find('/') != std::string::npos) || !expr.namespacePrefix().empty() ||
               !expr.templateArgs().empty())) {
            Expr rewrittenExpr = expr;
            rewrittenExpr.setName(canonicalKeyValueHelperName);
            rewrittenExpr.mutableNamespacePrefix().clear();
            rewrittenExpr.mutableTemplateArgs().clear();
            return emitExpr(rewrittenExpr, localsIn);
          }
        }
        #include "IrLowererLowerEmitExprStorageHelpers.h"
        if (auto tryHelperResult = tryLowerEmitExprTryHelper(
                setupStage, stateOut, callResolutionAdapters, sumHelpers, expr, localsIn, error);
            tryHelperResult.has_value()) {
          return *tryHelperResult;
        }
        auto isFileHandleExpr = [&](const Expr &valueExpr, const LocalMap &valueLocals) {
          if (valueExpr.kind() != Expr::Kind::Name) {
            return false;
          }
          auto localIt = valueLocals.find(valueExpr.name());
          return localIt != valueLocals.end() && localIt->second.isFileHandle;
        };
        auto resolveResultLambdaValueExpr =
            [&](const Expr &lambdaExpr,
                LocalMap &lambdaLocals,
                const std::string &builtinName,
                const Expr *&mappedValueExprOut) -> bool {
          mappedValueExprOut = nullptr;
          for (size_t i = 0; i < lambdaExpr.bodyArguments().size(); ++i) {
            const Expr &bodyExpr = lambdaExpr.bodyArguments()[i];
            const bool isLast = (i + 1 == lambdaExpr.bodyArguments().size());
            if (bodyExpr.isBinding) {
              if (!emitStatement(bodyExpr, lambdaLocals)) {
                return false;
              }
              continue;
            }
            if (isSimpleCallName(bodyExpr, "return")) {
              if (bodyExpr.args().size() != 1) {
                error = "IR backends require " + builtinName + " lambda returns with a value";
                return false;
              }
              if (!isLast) {
                error = "IR backends require " + builtinName + " lambda returns to be final";
                return false;
              }
              mappedValueExprOut = &bodyExpr.args().front();
              break;
            }
            if (!isLast) {
              if (!emitStatement(bodyExpr, lambdaLocals)) {
                return false;
              }
              continue;
            }
            mappedValueExprOut = &bodyExpr;
          }
          if (mappedValueExprOut == nullptr) {
            error = "IR backends require " + builtinName + " lambdas to produce a value";
            return false;
          }
          return true;
        };
        auto resolvePackedResultPayloadInfo = [&](const Expr &valueExpr,
                                                  const LocalMap &valueLocals,
                                                  LocalInfo::ValueKind &packedKindOut,
                                                  std::string &structTypeOut) -> bool {
          packedKindOut = LocalInfo::ValueKind::Unknown;
          structTypeOut.clear();
          auto isBufferHandleCall = [&](const Expr &candidate) {
            if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
                candidate.isBinding) {
              return false;
            }
            const std::string scopedName = resolveExprPath(candidate);
            return scopedName == "Buffer" || scopedName == "/std/gfx/Buffer" ||
                   scopedName == "/std/gfx/experimental/Buffer" ||
                   scopedName.rfind("/std/gfx/Buffer__t", 0) == 0 ||
                   scopedName.rfind("/std/gfx/experimental/Buffer__t", 0) == 0;
          };
          auto resolveCollectionPayload = [&](LocalInfo::Kind &collectionKindOut,
                                             LocalInfo::ValueKind &collectionValueKindOut) {
            collectionKindOut = LocalInfo::Kind::Value;
            collectionValueKindOut = LocalInfo::ValueKind::Unknown;
            if (valueExpr.kind() == Expr::Kind::Name) {
              auto localIt = valueLocals.find(valueExpr.name());
              if (localIt == valueLocals.end() ||
                  (!ir_lowerer::isSupportedPackedResultCollectionKind(localIt->second.kind) &&
                   !hasKeyValueKinds(localIt->second))) {
                return false;
              }
              collectionKindOut = localIt->second.kind;
              collectionValueKindOut = localIt->second.valueKind;
              return collectionValueKindOut != LocalInfo::ValueKind::Unknown;
            }
            if (valueExpr.kind() != Expr::Kind::Call) {
              return false;
            }
            std::string collectionName;
            if (!valueExpr.isMethodCall && getBuiltinCollectionName(valueExpr, collectionName) &&
                ((((collectionName == "array" || collectionName == "vector") &&
                   valueExpr.templateArgs().size() == 1) ||
                  (collectionName == "Buffer" && valueExpr.templateArgs().size() == 1) ||
                  (collectionName == "map" && valueExpr.templateArgs().size() == 2)))) {
              if (collectionName == "array") {
                collectionKindOut = LocalInfo::Kind::Array;
              } else if (collectionName == "vector") {
                collectionKindOut = LocalInfo::Kind::Vector;
              } else if (collectionName == "Buffer") {
                collectionKindOut = LocalInfo::Kind::Buffer;
              } else if (collectionName == "map") {
                if (valueKindFromTypeName(trimTemplateTypeText(valueExpr.templateArgs().front())) ==
                    LocalInfo::ValueKind::Unknown) {
                  return false;
                }
                collectionKindOut = LocalInfo::Kind::Value;
              } else {
                return false;
              }
              collectionValueKindOut = valueKindFromTypeName(
                  trimTemplateTypeText(collectionName == "map" ? valueExpr.templateArgs().back()
                                                               : valueExpr.templateArgs().front()));
              return collectionValueKindOut != LocalInfo::ValueKind::Unknown;
            }
            if (!valueExpr.isMethodCall && isBufferHandleCall(valueExpr) &&
                valueExpr.templateArgs().size() == 1) {
              collectionKindOut = LocalInfo::Kind::Buffer;
              collectionValueKindOut =
                  valueKindFromTypeName(trimTemplateTypeText(valueExpr.templateArgs().front()));
              return collectionValueKindOut != LocalInfo::ValueKind::Unknown;
            }
            if (!valueExpr.isMethodCall) {
              std::string normalized = resolveExprPath(valueExpr);
              if (!normalized.empty() && normalized.front() == '/') {
                normalized.erase(normalized.begin());
              }
