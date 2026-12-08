        bool handledConversionsAndCalls = false;
        if (!ir_lowerer::emitConversionsAndCallsOperatorExpr(
                expr,
                localsIn,
                nextLocal,
                emitExpr,
                inferExprKind,
                emitCompareToZero,
                allocTempLocal,
                emitPointerIndexOutOfBounds,
                emitArrayIndexOutOfBounds,
                resolveStringTableTarget,
                valueKindFromTypeName,
                getMathConstantName,
                inferStructExprPath,
                [&](const std::string &typeName,
                    const std::string &namespacePrefix,
                    std::string &structPathOut) {
                  return resolveStructTypeName(typeName, namespacePrefix, structPathOut);
                },
                [&](const std::string &structTypeName, int32_t &slotCount) {
                  StructSlotLayout layout;
                  if (!resolveStructSlotLayout(structTypeName, layout)) {
                    return false;
                  }
                  slotCount = layout.totalSlots;
                  return true;
                },
                [&](const std::string &structTypeName,
                    const std::string &fieldName,
                    int32_t &slotOffset,
                    int32_t &slotCount,
                    std::string &fieldStructPath) {
                  StructSlotFieldInfo fieldInfo;
                  if (!resolveStructFieldSlot(structTypeName, fieldName, fieldInfo)) {
                    return false;
                  }
                  slotOffset = fieldInfo.slotOffset;
                  slotCount = fieldInfo.slotCount;
                  fieldStructPath = fieldInfo.structPath;
                  return true;
                },
                [&](const std::string &structTypeName,
                    const std::string &fieldName,
                    LayoutFieldBinding &fieldBindingOut) {
                  return resolveStructLayoutFieldBinding(
                      structTypeName, fieldName, structFieldInfoByName, defMap, fieldBindingOut);
                },
                emitStructCopyFromPtrs,
                function.instructions,
                handledConversionsAndCalls,
                error,
                [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
                &callResolutionAdapters.semanticProductTargets,
                activeInlineContext != nullptr ? activeInlineContext->defPath : function.name,
                [&](int32_t destPtrLocal,
                    int32_t srcPtrLocal,
                    int32_t slotCount,
                    const std::string &structPath,
                    const Expr &rhsExpr,
                    int32_t destDropFlagLocal) -> bool {
                  const auto findHelper = [&](std::vector<std::string> helperNames) {
                    return [&, helperNames = std::move(helperNames)](
                               const std::string &path) -> const Definition * {
                      for (const std::string &helperName : helperNames) {
                        auto helperIt = defMap.find(path + helperName);
                        if (helperIt != defMap.end() && helperIt->second != nullptr) {
                          return helperIt->second;
                        }
                      }
                      return nullptr;
                    };
                  };
                  const auto findCopyHelper = findHelper({"/Copy"});
                  const auto findDestroyHelper = [&](const std::string &path) {
                    return ir_lowerer::findStackDestroyHelper(defMap, path);
                  };
                  const auto resolveLayout = [&](const std::string &path,
                                                 StructSlotLayoutInfo &layoutOut) {
                    return resolveStructSlotLayout(path, layoutOut);
                  };
                  const auto emitInstruction = [&](IrOpcode op, uint64_t imm) {
                    function.instructions.push_back({op, imm});
                  };
                  // A builtin vector local that owns its record (`destPtrLocal` is the local holding the
                  // record pointer): a fresh vector is taken over, a place is copied with a buffer of its
                  // own first (so `kept = kept` stays valid), then the vector the local held is destroyed.
                  if (const std::string_view localArrayPrefix =
                          ir_lowerer::OwnedArrayLocalAssignPath;
                      structPath.rfind(localArrayPrefix, 0) == 0) {
                    return ir_lowerer::emitOwnedArrayLocalElementsAssign(
                        function.instructions,
                        allocTempLocal,
                        destPtrLocal,
                        destDropFlagLocal,
                        srcPtrLocal,
                        rhsExpr,
                        localsIn,
                        slotCount,
                        setupStage.ownedArrayElementHelpers(
                            structPath.substr(localArrayPrefix.size()), localsIn),
                        [&]() { emitArrayIndexOutOfBounds(); });
                  }
                  if (const std::string_view ownedArrayPrefix =
                          ir_lowerer::OwnedArrayFieldAssignPath;
                      structPath.rfind(ownedArrayPrefix, 0) == 0) {
                    // An element struct whose copy or destroy runs code gets its helpers run per element.
                    const std::string elementPath = structPath.substr(ownedArrayPrefix.size());
                    const ir_lowerer::OwnedArrayElementHelpers elementHelpers =
                        setupStage.ownedArrayElementHelpers(elementPath, localsIn);
                    const bool elementsNeedLifecycle =
                        !elementPath.empty() &&
                        ir_lowerer::arrayElementNeedsLifecycleCode(
                            elementPath, resolveLayout, [&](const std::string &path) {
                              return defMap.count(path) > 0;
                            });
                    return ir_lowerer::emitOwnedArrayFieldAssign(
                        function.instructions,
                        allocTempLocal,
                        setupStage.returnedArrayResult,
                        rhsExpr,
                        resolveDefinitionCall,
                        destPtrLocal,
                        srcPtrLocal,
                        slotCount,
                        elementsNeedLifecycle ? &elementHelpers : nullptr);
                  }
                  if (const std::string_view vectorFieldPrefix =
                          ir_lowerer::BuiltinVectorFieldAssignPath;
                      structPath.rfind(vectorFieldPrefix, 0) == 0) {
                    // A builtin vector field: its record is replaced where it is, as for a mutable borrow below.
                    const std::string fieldPath = structPath.substr(vectorFieldPrefix.size());
                    const size_t fieldSplit = fieldPath.find_last_of('/');
                    StructSlotFieldInfo fieldInfo;
                    if (fieldSplit == std::string::npos ||
                        !resolveStructFieldSlot(fieldPath.substr(0, fieldSplit),
                                                fieldPath.substr(fieldSplit + 1),
                                                fieldInfo) ||
                        !fieldInfo.builtinVectorElementKnown) {
                      // An element type that is not known keeps sharing the buffer, as a struct copy does.
                      return emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
                    }
                    const std::string &elementPath = fieldInfo.builtinVectorElementStructPath;
                    LowerSetupStageState::DropEntry entry{destPtrLocal, -1, std::string{}};
                    StructSlotLayoutInfo elementLayout;
                    entry.builtinVectorElementSlots =
                        !elementPath.empty() && resolveLayout(elementPath, elementLayout)
                            ? std::max<int32_t>(1, elementLayout.totalSlots)
                            : 1;
                    entry.builtinVectorElementCopyPath = elementPath;
                    if (!elementPath.empty() &&
                        ir_lowerer::structNeedsDestroyHelpers(
                            elementPath, findDestroyHelper, resolveLayout)) {
                      entry.structPath = elementPath;
                    }
                    const int32_t newBaseLocal = nextLocal;
                    nextLocal += slotCount;
                    if (!emitStructCopySlots(newBaseLocal, srcPtrLocal, slotCount)) {
                      return false;
                    }
                    const int32_t newPtrLocal = allocTempLocal();
                    emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(newBaseLocal));
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(newPtrLocal));
                    // A temporary or a moved local is taken over; a place is copied first, so `this.items =
                    // this.items` stays valid.
                    if (!isSimpleCallName(rhsExpr, "move") &&
                        !ir_lowerer::isFreshBuiltinVectorExpr(
                            rhsExpr,
                            ir_lowerer::makeCallOrMethodResolver(
                                resolveDefinitionCall, resolveMethodCallDefinition, localsIn),
                            &setupStage.inferredVectorResults) &&
                        !ir_lowerer::emitBuiltinVectorCopyFromPtrs(newPtrLocal,
                                                                   srcPtrLocal,
                                                                   elementPath,
                                                                   findCopyHelper,
                                                                   resolveLayout,
                                                                   allocTempLocal,
                                                                   function.instructions,
                                                                   localsIn,
                                                                   emitInlineDefinitionCall,
                                                                   error)) {
                      return false;
                    }
                    if (!emitBuiltinVectorDrop(entry)) {
                      return false;
                    }
                    return emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount);
                  }
                  if (structPath == ir_lowerer::BuiltinVectorAssignPath) {
                    // The target's element type comes from its binding; a vector whose element copy is not
                    // known is only repointed.
                    const LocalInfo *targetInfo = nullptr;
                    for (const auto &[localName, localInfo] : localsIn) {
                      if (localInfo.index == destPtrLocal &&
                          localInfo.kind == LocalInfo::Kind::Vector &&
                          localInfo.vectorElementLifecyclePath.has_value()) {
                        targetInfo = &localInfo;
                        break;
                      }
                    }
                    if (targetInfo == nullptr) {
                      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
                      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
                      return true;
                    }
                    // `move(other)` of a local that owns its vector hands the record over (the move released
                    // the local's drop flag): nothing is copied. Moving the target into itself keeps it.
                    bool takesOverMovedLocal = false;
                    if (isSimpleCallName(rhsExpr, "move") && rhsExpr.args().size() == 1 &&
                        rhsExpr.args().front().kind() == Expr::Kind::Name) {
                      const auto movedIt = localsIn.find(rhsExpr.args().front().name());
                      if (movedIt != localsIn.end() &&
                          movedIt->second.kind == LocalInfo::Kind::Vector &&
                          movedIt->second.dropFlagLocal >= 0) {
                        if (movedIt->second.index == destPtrLocal && destDropFlagLocal >= 0) {
                          emitInstruction(IrOpcode::PushI32, 1);
                          emitInstruction(IrOpcode::StoreLocal,
                                          static_cast<uint64_t>(destDropFlagLocal));
                          return true;
                        }
                        takesOverMovedLocal = movedIt->second.index != destPtrLocal;
                      }
                    }
                    LowerSetupStageState::DropEntry entry{
                        destPtrLocal, destDropFlagLocal, std::string{}};
                    entry.builtinVectorElementSlots =
                        std::max<int32_t>(1, targetInfo->vectorStructElementSlotCount);
                    entry.builtinVectorElementCopyPath = targetInfo->vectorElementLifecyclePath;
                    if (!entry.builtinVectorElementCopyPath->empty() &&
                        ir_lowerer::structNeedsDestroyHelpers(*entry.builtinVectorElementCopyPath,
                                                              findDestroyHelper,
                                                              resolveLayout)) {
                      entry.structPath = *entry.builtinVectorElementCopyPath;
                    }
                    const int32_t newBaseLocal = nextLocal;
                    nextLocal += slotCount;
                    if (!emitStructCopySlots(newBaseLocal, srcPtrLocal, slotCount)) {
                      return false;
                    }
                    const int32_t newPtrLocal = allocTempLocal();
                    emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(newBaseLocal));
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(newPtrLocal));
                    if (!takesOverMovedLocal &&
                        !ir_lowerer::isFreshBuiltinVectorExpr(
                            rhsExpr,
                            ir_lowerer::makeCallOrMethodResolver(
                                resolveDefinitionCall, resolveMethodCallDefinition, localsIn),
                            &setupStage.inferredVectorResults) &&
                        !ir_lowerer::emitBuiltinVectorCopyFromPtrs(
                            newPtrLocal,
                            srcPtrLocal,
                            *entry.builtinVectorElementCopyPath,
                            findCopyHelper,
                            resolveLayout,
                            allocTempLocal,
                            function.instructions,
                            localsIn,
                            emitInlineDefinitionCall,
                            error)) {
                      return false;
                    }
                    if (destDropFlagLocal < 0) {
                      // A mutable borrow (a `mut` parameter given a place): the owner's record is
                      // replaced where it is, so the owner sees and later destroys the new vector.
                      if (!emitBuiltinVectorDrop(entry)) {
                        return false;
                      }
                      return emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount);
                    }
                    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(destDropFlagLocal));
                    const size_t skipJump = function.instructions.size();
                    emitInstruction(IrOpcode::JumpIfZero, 0);
                    if (!emitBuiltinVectorDrop(entry)) {
                      return false;
                    }
                    function.instructions[skipJump].imm =
                        static_cast<uint64_t>(function.instructions.size());
                    // The record the local holds from here on: not the temporary above, which the next
                    // run of this assignment overwrites before the old vector is destroyed.
                    const int32_t homeBaseLocal = nextLocal;
                    nextLocal += slotCount;
                    const int32_t homePtrLocal = allocTempLocal();
                    emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(homeBaseLocal));
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(homePtrLocal));
                    if (!emitStructCopyFromPtrs(homePtrLocal, newPtrLocal, slotCount)) {
                      return false;
                    }
                    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(homePtrLocal));
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
                    emitInstruction(IrOpcode::PushI32, 1);
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destDropFlagLocal));
                    return true;
                  }
                  // A sum local that owns its payload: the new value is taken over from a temporary or
                  // copied from a place first (so `held = held` stays valid), then the payload the local
                  // held is destroyed. A target without a drop flag (a parameter, a reference) is not known
                  // to own what it holds and is only overwritten.
                  if (const Definition *sumDef = sumHelpers.resolveSumDefinitionByPath(structPath);
                      sumDef != nullptr && destDropFlagLocal >= 0 &&
                      sumHelpers.sumPayloadsNeedDestroy(*sumDef)) {
                    const int32_t newBaseLocal = nextLocal;
                    nextLocal += slotCount;
                    if (!emitStructCopySlots(newBaseLocal, srcPtrLocal, slotCount)) {
                      return false;
                    }
                    const int32_t newPtrLocal = allocTempLocal();
                    emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(newBaseLocal));
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(newPtrLocal));
                    if (!isTemporaryStructCopySource(rhsExpr, localsIn) &&
                        !sumHelpers.emitActiveSumPayloadCopyFromSumPtrs(
                            *sumDef, newPtrLocal, srcPtrLocal, localsIn)) {
                      return false;
                    }
                    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(destDropFlagLocal));
                    const size_t skipJump = function.instructions.size();
                    emitInstruction(IrOpcode::JumpIfZero, 0);
                    if (!sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(
                            *sumDef, destPtrLocal, localsIn)) {
                      return false;
                    }
                    function.instructions[skipJump].imm =
                        static_cast<uint64_t>(function.instructions.size());
                    if (!emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount)) {
                      return false;
                    }
                    emitInstruction(IrOpcode::PushI32, 1);
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destDropFlagLocal));
                    return true;
                  }
                  const bool needsDestroy = ir_lowerer::structNeedsDestroyHelpers(
                      structPath, findDestroyHelper, resolveLayout);
                  const bool needsCopy = ir_lowerer::structNeedsCopyHelpersOrVectorCopies(
                      structPath, findCopyHelper, resolveLayout);
                  if (!needsDestroy && !needsCopy) {
                    return emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
                  }
                  // Copy the new value first (so assigning a value to itself stays valid), then
                  // destroy the old one and install the copy.
                  const int32_t newBaseLocal = nextLocal;
                  nextLocal += slotCount;
                  if (!emitStructCopySlots(newBaseLocal, srcPtrLocal, slotCount)) {
                    return false;
                  }
                  const int32_t newPtrLocal = allocTempLocal();
                  emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(newBaseLocal));
                  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(newPtrLocal));
                  if (isTemporaryStructCopySource(rhsExpr, localsIn)) {
                    ir_lowerer::emitDisarmTemporaryStructAfterCopy(
                        emitInstruction, srcPtrLocal, structPath);
                  } else {
                    bool ranCopyHelper = false;
                    if (!ir_lowerer::emitStructCopyHelpersFromPtrs(newPtrLocal,
                                                                   srcPtrLocal,
                                                                   structPath,
                                                                   findCopyHelper,
                                                                   resolveLayout,
                                                                   allocTempLocal,
                                                                   function.instructions,
                                                                   localsIn,
                                                                   emitInlineDefinitionCall,
                                                                   ranCopyHelper,
                                                                   error)) {
                      return false;
                    }
                  }
                  if (needsDestroy) {
                    size_t skipJump = 0;
                    if (destDropFlagLocal >= 0) {
                      emitInstruction(IrOpcode::LoadLocal,
                                      static_cast<uint64_t>(destDropFlagLocal));
                      skipJump = function.instructions.size();
                      emitInstruction(IrOpcode::JumpIfZero, 0);
                    }
                    if (!ir_lowerer::emitStructDestroyHelpersFromPtr(destPtrLocal,
                                                                     structPath,
                                                                     findDestroyHelper,
                                                                     resolveLayout,
                                                                     allocTempLocal,
                                                                     function.instructions,
                                                                     localsIn,
                                                                     emitInlineDefinitionCall,
                                                                     error)) {
                      return false;
                    }
                    if (destDropFlagLocal >= 0) {
                      function.instructions[skipJump].imm =
                          static_cast<uint64_t>(function.instructions.size());
                    }
                  }
                  if (!emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount)) {
                    return false;
                  }
                  if (destDropFlagLocal >= 0) {
                    emitInstruction(IrOpcode::PushI32, 1);
                    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destDropFlagLocal));
                  }
                  return true;
                })) {
          return false;
        }
        if (handledConversionsAndCalls) {
          return true;
        }

        std::vector<std::optional<OnErrorHandler>> conversionsAndCallsScopeStack;
        bool handledConversionsAndCallsControlTail = false;
        if (!ir_lowerer::emitConversionsAndCallsControlExprTail(
                expr,
                localsIn,
                emitExpr,
                emitStatement,
                inferExprKind,
                combineNumericKinds,
                hasNamedArguments,
                resolveDefinitionCall,
                resolveExprPath,
                lowerMatchToIf,
                isBindingMutable,
                bindingKind,
                hasExplicitBindingTypeTransform,
                bindingValueKind,
                inferStructExprPath,
                applyStructArrayInfo,
                applyStructValueInfo,
                [&]() {
                  conversionsAndCallsScopeStack.push_back(currentOnError);
                  currentOnError = std::nullopt;
                  pushFileScope();
                },
                [&]() {
                  emitFileScopeCleanup(fileScopeStack.back());
                  popFileScope();
                  currentOnError = conversionsAndCallsScopeStack.back();
                  conversionsAndCallsScopeStack.pop_back();
                },
                isReturnCall,
                isBlockCall,
                isMatchCall,
                isIfCall,
                function.instructions,
                handledConversionsAndCallsControlTail,
                error)) {
          return false;
        }
        if (handledConversionsAndCallsControlTail) {
          return true;
        }
