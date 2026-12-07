            if (declaredStructSurface == calleeStructSurface) {
              info.structTypeName = callee.fullPath;
            }
          }
        };
        if (initCallee != nullptr) {
          if (init.isBraceConstructor &&
              ir_lowerer::isStructDefinition(*initCallee)) {
            adoptStructInitializerCallee(*initCallee);
          } else if (initStruct.empty()) {
            initStruct = ir_lowerer::inferStructReturnPathFromDefinition(
                initCallee->fullPath,
                structNames,
                [&](const std::string &typeName, const std::string &namespacePrefix) {
                  std::string structPathOut;
                  return resolveStructTypeName(typeName, namespacePrefix, structPathOut) ? structPathOut
                                                                                        : std::string{};
                },
                [&](const Expr &exprIn) { return resolveExprPath(exprIn); },
                defMap);
          }
        }
        if (initCallee == nullptr && init.kind() == Expr::Kind::Call && !init.isFieldAccess &&
            init.isBraceConstructor && !initStruct.empty()) {
          const auto initDefIt = defMap.find(initStruct);
          if (initDefIt != defMap.end() && initDefIt->second != nullptr &&
              ir_lowerer::isStructDefinition(*initDefIt->second)) {
            initCallee = initDefIt->second;
            adoptStructInitializerCallee(*initCallee);
          }
        }
        auto collectionWrapperAlias =
            [](std::string_view collectionName, std::string_view suffix) {
              return std::string(collectionName) + std::string(suffix);
            };
        auto matchesGeneratedSpecializedType =
            [&](std::string_view path, std::string_view collectionName,
                std::string_view typeName) {
              const std::string typePath =
                  experimentalCollectionTypePath(collectionName, typeName);
              return path.rfind(typePath + "__", 0) == 0;
            };
        auto isCollectionVectorConstructorCallee = [&](const Definition *callee) {
          if (callee == nullptr) {
            return false;
          }
          const std::string prefix = vectorBackingMemberRoot();
          const std::string_view prefixView(prefix.data(), prefix.size());
          if (callee->fullPath.rfind(prefixView, 0) != 0) {
            return false;
          }
          std::string leaf = callee->fullPath.substr(prefix.size());
          const size_t generatedSuffix = leaf.find("__");
          if (generatedSuffix != std::string::npos) {
            leaf.erase(generatedSuffix);
          }
          return leaf == "vector" ||
                 leaf == collectionWrapperAlias("vector", "New") ||
                 leaf == collectionWrapperAlias("vector", "Single") ||
                 leaf == collectionWrapperAlias("vector", "Pair") ||
                 leaf == collectionWrapperAlias("vector", "Triple") ||
                 leaf == collectionWrapperAlias("vector", "Quad") ||
                 leaf == collectionWrapperAlias("vector", "Quint") ||
                 leaf == collectionWrapperAlias("vector", "Sext") ||
                 leaf == collectionWrapperAlias("vector", "Sept") ||
                 leaf == collectionWrapperAlias("vector", "Oct");
        };
        if (!info.structTypeName.empty() &&
            (info.structTypeName == vectorBackingTypePath() ||
             matchesGeneratedSpecializedType(info.structTypeName, "vector", "Vector")) &&
            (isCollectionVectorConstructorCallee(initCallee) ||
             [&]() {
               std::string collectionName;
               return getBuiltinCollectionName(init, collectionName) &&
                      collectionName == "vector";
             }())) {
          initStruct = info.structTypeName;
        }
        if (!initStruct.empty() && initStruct != info.structTypeName) {
          error = "struct binding initializer type mismatch on " + stmt.name();
          return false;
        }
        // An owning struct local is destroyed when its scope ends unless it was moved out
        // (docs/spec/value-lifecycle.md): set its drop flag and register it with the scope.
        const auto registerOwnedStructLocal = [&](LocalInfo &ownedInfo) {
          if (fileScopeStack.empty() ||
              !ir_lowerer::structNeedsDestroyHelpers(
                  ownedInfo.structTypeName,
                  [&](const std::string &path) {
                    return ir_lowerer::findStackDestroyHelper(defMap, path);
                  },
                  [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                    return resolveStructSlotLayout(path, layoutOut);
                  })) {
            return;
          }
          ownedInfo.dropFlagLocal = allocTempLocal();
          ir_lowerer::emitSetI32Local(function.instructions, ownedInfo.dropFlagLocal, 1);
          setupStage.dropEntries.push_back(
              {ownedInfo.index, ownedInfo.dropFlagLocal, ownedInfo.structTypeName});
          fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
        };
        // Builtin-storage key/value maps (constructed via `map<K, V>(...)` sugar
        // without a stdlib constructor definition in scope) are materialized by
        // `tryEmitBuiltinKeyValueConstructor` as a heap pointer to an inline
        // [count, key, value, ...] region, not as a by-value map backing struct.
        // Store that pointer in a single slot instead of struct-copying the
        // map backing layout, which would read past the smaller builtin region.
        if (hasKeyValueKinds(info) && init.kind() == Expr::Kind::Call && !init.isMethodCall &&
            (initCallee == nullptr || returnsMapLikeValue(initCallee) ||
             !ir_lowerer::isStructDefinition(*initCallee)) &&
            (initCallee != nullptr || init.templateArgs().size() == 2)) {
          std::string builtinMapCollectionName;
          if ((initCallee != nullptr && returnsMapLikeValue(initCallee)) ||
              (getBuiltinCollectionName(init, builtinMapCollectionName) &&
               builtinMapCollectionName == "map")) {
            if (!emitExpr(init, localsIn)) {
              return false;
            }
            info.index = nextLocal++;
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
            // A map a definition returns by value is this binding's to destroy: its two buffers are freed when
            // the scope ends.
            if (initCallee != nullptr && returnsMapLikeValue(initCallee)) {
              registerOwnedStructLocal(info);
            }
            localsIn.emplace(stmt.name(), info);
            return true;
          }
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
        if (init.kind() == Expr::Kind::Call && !init.isFieldAccess && init.isBraceConstructor &&
            initCallee != nullptr && ir_lowerer::isStructDefinition(*initCallee) &&
            initCallee->fullPath == info.structTypeName) {
          std::vector<Expr> callParams;
          std::vector<const Expr *> orderedArgs;
          std::vector<const Expr *> packedArgs;
          size_t packedParamIndex = 0;
          if (!ir_lowerer::buildInlineCallOrderedArguments(
                  init,
                  *initCallee,
                  structNames,
                  localsIn,
                  callParams,
                  orderedArgs,
                  packedArgs,
                  packedParamIndex,
                  error)) {
            return false;
          }
          if (!packedArgs.empty()) {
            error = "struct constructors do not support variadic field packs";
            return false;
          }
          if (!ir_lowerer::emitInlineStructDefinitionArguments(
                  initCallee->fullPath,
                  callParams,
                  orderedArgs,
                  localsIn,
                  false,
                  nextLocal,
                  [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
                    return resolveStructSlotLayout(structPath, layoutOut);
                  },
                  [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
                    return inferExprKind(candidateExpr, candidateLocals);
                  },
                  [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
                    return inferStructExprPath(candidateExpr, candidateLocals);
                  },
                  [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
                    return emitExpr(candidateExpr, candidateLocals);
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
                  [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
                  error,
                  baseLocal,
                  [&](int32_t destPtrLocal, int32_t srcPtrLocal, const StructSlotFieldInfo &field) {
                    bool ranCopyHelper = false;
                    return ir_lowerer::emitStructFieldCopyHelpersFromPtrs(
                        destPtrLocal,
                        srcPtrLocal,
                        field,
                        [&](const std::string &path) -> const Definition * {
                          auto copyIt = defMap.find(path + "/Copy");
                          return copyIt == defMap.end() ? nullptr : copyIt->second;
                        },
                        [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                          return resolveStructSlotLayout(path, layoutOut);
                        },
                        [&]() { return allocTempLocal(); },
                        function.instructions,
                        localsIn,
                        emitInlineDefinitionCall,
                        ranCopyHelper,
                        error);
                  },
                  [&](const Expr &argExpr, const LocalMap &argLocals) {
                    return isTemporaryStructCopySource(argExpr, argLocals);
                  },
                  [&](const Expr &argExpr,
                      int32_t srcArrayLocal,
                      int32_t destPtrLocal,
                      const StructSlotFieldInfo &field) {
                    return ir_lowerer::emitReturnedArrayFieldInit(function.instructions,
                                                                  allocTempLocal,
                                                                  setupStage.returnedArrayResult,
                                                                  argExpr,
                                                                  resolveDefinitionCall,
                                                                  destPtrLocal,
                                                                  srcArrayLocal,
                                                                  field.arrayElementSlotCount);
                  })) {
            return false;
          }
          registerOwnedStructLocal(info);
          localsIn.emplace(stmt.name(), info);
          return true;
        }
        int32_t srcPtrLocal = allocTempLocal();
        bool emittedStructArgsPackAccessInit = false;
        std::string accessName;
        if (init.kind() == Expr::Kind::Call && getBuiltinArrayAccessName(init, accessName) &&
            init.args().size() == 2) {
          const auto targetInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
              init.args().front(),
              localsIn,
              {},
              callResolutionAdapters.semanticProgram,
              &callResolutionAdapters.semanticProductTargets.semanticIndex);
          const bool isVectorArgsPackAccess =
              targetInfo.isArgsPackTarget &&
              targetInfo.argsPackElementKind == LocalInfo::Kind::Vector;
          const bool isStructArgsPackAccess =
              targetInfo.isArgsPackTarget &&
              !targetInfo.isVectorTarget &&
              !isVectorArgsPackAccess &&
              !targetInfo.structTypeName.empty() &&
              targetInfo.elemSlotCount > 0;
          if (isStructArgsPackAccess) {
            if (!ir_lowerer::emitArrayVectorIndexedAccess(
                    accessName,
                    init.args().front(),
                    init.args()[1],
                    localsIn,
                    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                      return inferExprKind(valueExpr, valueLocals);
                    },
                    [&]() { return allocTempLocal(); },
                    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                      return emitExpr(valueExpr, valueLocals);
                    },
                    [&]() { emitArrayIndexOutOfBounds(); },
                    [&]() { return function.instructions.size(); },
                    [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
                    [&](size_t indexToPatch, uint64_t target) {
                      function.instructions[indexToPatch].imm = target;
                    },
                    error)) {
              return false;
            }
            emittedStructArgsPackAccessInit = true;
          }
        }
        if (!emittedStructArgsPackAccessInit && !emitExpr(init, localsIn)) {
          return false;
        }
        bool shouldMaterializePackedTryScalar = false;
        if (!emittedStructArgsPackAccessInit && init.kind() == Expr::Kind::Call &&
            !init.isMethodCall && isSimpleCallName(init, "try") && init.args().size() == 1) {
          if (init.args().front().kind() == Expr::Kind::Call &&
              (init.args().front().name() == "map" || init.args().front().name() == "and_then" ||
               init.args().front().name() == "map2")) {
            shouldMaterializePackedTryScalar = true;
          } else {
            ResultExprInfo tryResultInfo;
            if (ir_lowerer::resolveResultExprInfoFromLocals(
                    init.args().front(),
                    localsIn,
                    [&](const Expr &callExpr, const LocalMap &callLocals) {
                      return resolveMethodCallDefinition(callExpr, callLocals);
                    },
                    [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
                    [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
                      return getReturnInfo(definitionPath, returnInfo);
                    },
                    [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                      return inferExprKind(valueExpr, valueLocals);
                    },
                    tryResultInfo,
                    callResolutionAdapters.semanticProgram,
                    &callResolutionAdapters.semanticProductTargets.semanticIndex,
                    &error) &&
                tryResultInfo.isResult && tryResultInfo.hasValue &&
                tryResultInfo.valueStructType.empty()) {
              shouldMaterializePackedTryScalar = true;
            }
          }
        }
        if (shouldMaterializePackedTryScalar) {
          ir_lowerer::materializePackedSingleSlotPayload(function.instructions,
                                                         info.structTypeName,
                                                         resolveStructSlotLayout,
                                                         nextLocal,
                                                         allocTempLocal);
        }
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal)});
        if (!emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
          return false;
        }
        if (isTemporaryStructCopySource(init, localsIn)) {
          ir_lowerer::emitDisarmTemporaryStructAfterCopy(
              [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
              srcPtrLocal,
              info.structTypeName);
        } else if (!info.isMutable && ir_lowerer::emitDisarmTemporaryStructAfterCopy(
                                          [&](IrOpcode op, uint64_t imm) {
                                            function.instructions.push_back({op, imm});
                                          },
                                          info.index,
                                          info.structTypeName)) {
          // A read-only collection binding is a view of the place: it shares the storage
          // without owning it, so its scope has nothing to destroy.
          localsIn.emplace(stmt.name(), info);
          return true;
        } else {
          // Any other binding initialized from an existing place owns a copy of it
          // (docs/spec/value-lifecycle.md, Copies): containers copy their elements.
          bool ranCopyHelper = false;
          if (!ir_lowerer::emitStructCopyHelpersFromPtrs(
                  info.index,
                  srcPtrLocal,
                  info.structTypeName,
                  [&](const std::string &path) -> const Definition * {
                    auto copyIt = defMap.find(path + "/Copy");
                    return copyIt == defMap.end() ? nullptr : copyIt->second;
                  },
                  [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                    return resolveStructSlotLayout(path, layoutOut);
                  },
                  [&]() { return allocTempLocal(); },
                  function.instructions,
                  localsIn,
                  emitInlineDefinitionCall,
                  ranCopyHelper,
                  error)) {
            return false;
          }
        }
        registerOwnedStructLocal(info);
        localsIn.emplace(stmt.name(), info);
        return true;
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
      const bool fileHandleStartsClosed = info.isFileHandle && !fileScopeStack.empty();
      if (fileHandleStartsClosed) {
        info.index = ir_lowerer::emitClosedFileHandleLocal(function.instructions, nextLocal);
      }
      {
        // A `Reference` binding of a call that returns a `Reference<T>` is the address the call yields.
        std::optional<ir_lowerer::ReferenceCallAddressScope> addressScope;
        if (info.kind == LocalInfo::Kind::Reference &&
            ir_lowerer::callReturnsReference(
                init,
                resolveDefinitionCall,
                [&](const Expr &call) { return resolveMethodCallDefinition(call, localsIn); },
                error)) {
          addressScope.emplace();
        }
        if (!emitExpr(init, localsIn)) {
          return false;
        }
      }
      info.index = fileHandleStartsClosed ? info.index : nextLocal++;
      function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
      ir_lowerer::bindOwnedArrayLocal(info,
                                      init,
                                      localsIn,
                                      isTemporaryStructCopySource(init, localsIn),
                                      resolveDefinitionCall,
                                      function.instructions,
                                      allocTempLocal,
                                      setupStage);
      // The element struct of a `vector<T>` binding, when `T` is a struct.
      std::string vectorElementStructPath;
      bool vectorElementTypeFound = false;
      if (info.kind == LocalInfo::Kind::Vector && !info.isSoaVector) {
        // The declared type, or the one semantics inferred for a binding without one.
        for (const auto &transform : bindingTypeExprRef.transforms()) {
          if (transform.templateArgs.size() == 1 &&
              normalizeCollectionBindingTypeName(transform.name) == "vector") {
            // A struct, a builtin vector ("/vector<E>") or a scalar; another collection has no
            // known element copy.
            vectorElementTypeFound = ir_lowerer::resolveBuiltinVectorElementStructPath(
                transform.templateArgs.front(),
                stmt.namespacePrefix(),
                [&](const std::string &typeName,
                    const std::string &namespacePrefix,
                    std::string &pathOut) {
                  return resolveStructTypeName(typeName, namespacePrefix, pathOut);
                },
                vectorElementStructPath);
            break;
          }
        }
      }
      // A mutable `vector<T>` binding initialized from another vector local, a field or an element
      // of a vector of vectors owns a copy of its elements (docs/spec/value-lifecycle.md, Copies);
      // a read-only one stays a view of it, unless the place is in a vector temporary that ends with the
      // statement.
      bool copiedNamedVector = false;
      if (vectorElementTypeFound && info.isMutable && !fileScopeStack.empty() &&
          init.kind() == Expr::Kind::Name) {
        const auto sourceIt = localsIn.find(init.name());
        copiedNamedVector = sourceIt != localsIn.end() &&
                            sourceIt->second.kind == LocalInfo::Kind::Vector &&
                            !sourceIt->second.isSoaVector;
      } else if (vectorElementTypeFound &&
                 (info.isMutable || isPlaceInStatementVectorTemporary(init, localsIn)) &&
                 !fileScopeStack.empty() && init.kind() == Expr::Kind::Call &&
                 (init.isFieldAccess || ir_lowerer::isElementAccessCopySourceExpr(init)) &&
                 !isTemporaryStructCopySource(init, localsIn)) {
        copiedNamedVector = true;
      }
      if (copiedNamedVector) {
        constexpr int32_t VectorRecordSlots = 5;
        const int32_t recordBaseLocal = nextLocal;
        nextLocal += VectorRecordSlots;
        if (!emitStructCopySlots(recordBaseLocal, info.index, VectorRecordSlots)) {
          return false;
        }
        const int32_t recordPtrLocal = allocTempLocal();
        function.instructions.push_back(
            {IrOpcode::AddressOfLocal, static_cast<uint64_t>(recordBaseLocal)});
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(recordPtrLocal)});
        if (!ir_lowerer::emitBuiltinVectorCopyFromPtrs(
                recordPtrLocal,
                info.index,
                vectorElementStructPath,
                [&](const std::string &path) -> const Definition * {
                  auto copyIt = defMap.find(path + "/Copy");
                  return copyIt == defMap.end() ? nullptr : copyIt->second;
                },
                [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                  return resolveStructSlotLayout(path, layoutOut);
                },
                [&]() { return allocTempLocal(); },
                function.instructions,
                localsIn,
                emitInlineDefinitionCall,
                error)) {
          return false;
        }
        function.instructions.push_back(
            {IrOpcode::LoadLocal, static_cast<uint64_t>(recordPtrLocal)});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
      }
      // A builtin vector local that owns its record destroys its elements and frees its buffer
      // at scope end, like a stdlib Vector local (docs/spec/value-lifecycle.md).
      if (copiedNamedVector || initializerMakesFreshBuiltinVector(info, init)) {
        std::string elementStructPath;
        if (!vectorElementStructPath.empty() &&
            ir_lowerer::structNeedsDestroyHelpers(
                vectorElementStructPath,
                [&](const std::string &path) {
                  return ir_lowerer::findStackDestroyHelper(defMap, path);
                },
                [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                  return resolveStructSlotLayout(path, layoutOut);
                })) {
          elementStructPath = vectorElementStructPath;
        }
        info.dropFlagLocal = allocTempLocal();
        ir_lowerer::emitSetI32Local(function.instructions, info.dropFlagLocal, 1);
        LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, elementStructPath};
        entry.builtinVectorElementSlots = std::max<int32_t>(1, info.vectorStructElementSlotCount);
        if (vectorElementTypeFound) {
          entry.builtinVectorElementCopyPath = vectorElementStructPath;
        } else if (info.valueKind != LocalInfo::ValueKind::Unknown && info.structTypeName.empty() &&
                   info.vectorStructElementSlotCount == 0) {
          // A vector of scalars whose type text names no element.
          entry.builtinVectorElementCopyPath = std::string{};
        }
        info.vectorElementLifecyclePath = entry.builtinVectorElementCopyPath;
        setupStage.dropEntries.push_back(std::move(entry));
        fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
      }
      localsIn.emplace(stmt.name(), info);
      if (info.isFileHandle && !fileScopeStack.empty()) {
        fileScopeStack.back().push_back(info.index);
      }
      return true;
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
      // A local whose value the return hands to the caller (returned itself, wrapped by
      // Result.ok or a variant helper, or as an if branch's value) must not be destroyed by its
      // scope. Anything only read (a field, an operand, a borrowed argument) or copied (a
      // struct field initializer) stays owned here.
      std::function<void(const Expr &)> releaseReturnedLocals = [&](const Expr &returnedExpr) {
        if (returnedExpr.kind() == Expr::Kind::Name) {
          ir_lowerer::emitReleaseDropFlag(
              localsIn, returnedExpr.name(), [&](IrOpcode op, uint64_t imm) {
                function.instructions.push_back({op, imm});
              });
          return;
        }
        if (returnedExpr.kind() != Expr::Kind::Call) {
          return;
        }
        if (sumHelpers.isLegacyResultOkCall(returnedExpr) ||
            sumHelpers.isStdlibResultVariantHelperCall(returnedExpr, "ok") ||
            sumHelpers.isStdlibResultVariantHelperCall(returnedExpr, "error")) {
          for (const Expr &arg : returnedExpr.args()) {
            releaseReturnedLocals(arg);
          }
          return;
        }
        if (isIfCall(returnedExpr) && returnedExpr.args().size() == 3) {
          releaseReturnedLocals(returnedExpr.args()[1]);
          releaseReturnedLocals(returnedExpr.args()[2]);
          return;
        }
        // An if branch's block envelope yields its last statement.
        if (returnedExpr.args().empty() && !returnedExpr.bodyArguments().empty()) {
          releaseReturnedLocals(returnedExpr.bodyArguments().back());
        }
      };
      releaseReturnedLocals(stmt.args().front());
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
    Expr rewrittenReturnStmt;
    const Expr *emittedReturnStmt = &stmt;
    LocalMap rewrittenReturnLocals;
    const LocalMap *emittedReturnLocals = &localsIn;
    // `return(holder.values)` or `return(holders[i].values)` of a builtin vector that a place owns hands the caller a
    // vector of its own: the elements are copied into a new buffer, like a `mut` binding of the same place, and the
    // place keeps its vector (docs/spec/value-lifecycle.md, Copies). `return(local)` moves the local instead.
    if (isReturnCall(stmt) && stmt.args().size() == 1 && !fileScopeStack.empty() &&
        stmt.args().front().kind() == Expr::Kind::Call && !stmt.args().front().isBinding &&
        (stmt.args().front().isFieldAccess ||
         ir_lowerer::isElementAccessCopySourceExpr(stmt.args().front())) &&
        !isTemporaryStructCopySource(stmt.args().front(), localsIn)) {
      const std::string &returnDefinitionPath =
          activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
      const auto returnDefIt = defMap.find(returnDefinitionPath);
      const std::string returnedElementText =
          returnDefIt != defMap.end() && returnDefIt->second != nullptr
              ? ir_lowerer::declaredBuiltinVectorReturnElementText(*returnDefIt->second)
              : std::string{};
      std::string returnedElementStructPath;
      if (!returnedElementText.empty() &&
          ir_lowerer::resolveBuiltinVectorElementStructPath(
              returnedElementText,
              returnDefIt->second->namespacePrefix,
              [&](const std::string &typeName,
                  const std::string &namespacePrefix,
                  std::string &pathOut) {
                return resolveStructTypeName(typeName, namespacePrefix, pathOut);
              },
              returnedElementStructPath)) {
        constexpr int32_t VectorRecordSlots = 5;
        const int32_t sourceRecordLocal = allocTempLocal();
        if (!emitExpr(stmt.args().front(), localsIn)) {
          return false;
        }
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(sourceRecordLocal)});
        const int32_t recordBaseLocal = nextLocal;
        nextLocal += VectorRecordSlots;
        if (!emitStructCopySlots(recordBaseLocal, sourceRecordLocal, VectorRecordSlots)) {
          return false;
        }
        const int32_t recordPtrLocal = allocTempLocal();
        function.instructions.push_back(
            {IrOpcode::AddressOfLocal, static_cast<uint64_t>(recordBaseLocal)});
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(recordPtrLocal)});
        if (!ir_lowerer::emitBuiltinVectorCopyFromPtrs(
                recordPtrLocal,
                sourceRecordLocal,
                returnedElementStructPath,
                [&](const std::string &path) -> const Definition * {
                  auto copyIt = defMap.find(path + "/Copy");
                  return copyIt == defMap.end() ? nullptr : copyIt->second;
                },
                [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                  return resolveStructSlotLayout(path, layoutOut);
                },
                [&]() { return allocTempLocal(); },
                function.instructions,
                localsIn,
                emitInlineDefinitionCall,
                error)) {
          return false;
        }
        rewrittenReturnLocals = localsIn;
        LocalInfo copiedVectorInfo;
        copiedVectorInfo.kind = LocalInfo::Kind::Vector;
        copiedVectorInfo.index = recordPtrLocal;
        const std::string copiedVectorName =
            "__native_return_vector_" + std::to_string(recordPtrLocal);
        rewrittenReturnLocals.emplace(copiedVectorName, copiedVectorInfo);
        rewrittenReturnStmt = stmt;
        Expr copiedVectorExpr;
        copiedVectorExpr.setKind(Expr::Kind::Name);
        copiedVectorExpr.setName(copiedVectorName);
        rewrittenReturnStmt.mutableArgs().front() = std::move(copiedVectorExpr);
        emittedReturnStmt = &rewrittenReturnStmt;
        emittedReturnLocals = &rewrittenReturnLocals;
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
      const Expr &returnValueExpr = emittedReturnStmt->args().front();
      if (const Definition *returnSumDef = extractDeclaredSumReturnDefinition();
          returnSumDef != nullptr &&
          sumHelpers.isStdlibResultSumDefinition(*returnSumDef) &&
          (sumHelpers.isLegacyResultOkCall(returnValueExpr) ||
           sumHelpers.isStdlibResultVariantHelperCall(returnValueExpr, "ok") ||
           sumHelpers.isStdlibResultVariantHelperCall(returnValueExpr, "error") ||
           sumHelpers.isLegacyResultMapCall(returnValueExpr) ||
           sumHelpers.isLegacyResultAndThenCall(returnValueExpr) || sumHelpers.isLegacyResultMap2Call(returnValueExpr))) {
        int32_t totalSlots = 0;
        if (!sumHelpers.loweredSumSlotCount(*returnSumDef, totalSlots)) {
          if (!error.empty()) {
            return false;
          }
          error = "native backend does not support sum payload type on " +
                  returnSumDef->fullPath;
          return false;
        }
        const int32_t baseLocal = nextLocal;
        nextLocal += totalSlots;
        const int32_t ptrLocal = nextLocal++;
        sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
        function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
        if (!sumHelpers.emitLoweredSumConstructionIntoLocal(baseLocal, *returnSumDef, returnValueExpr, localsIn)) {
          return false;
        }
        return emitReturnSumStorage(ptrLocal, totalSlots);
      }
      if (returnsStdlibResultSum && returnValueIsPackedResult(returnValueExpr)) {
        // A hand-packed Result (the stdlib error helpers, legacy producers) is decoded into sum
        // storage so callers still read one representation.
        const Definition *returnSumDef = extractDeclaredSumReturnDefinition();
        int32_t totalSlots = 0;
        if (!sumHelpers.loweredSumSlotCount(*returnSumDef, totalSlots)) {
          if (error.empty()) {
            error = "native backend does not support sum payload type on " + returnSumDef->fullPath;
          }
          return false;
        }
        const int32_t baseLocal = nextLocal;
        const std::optional<bool> decoded =
            sumHelpers.emitPackedResultIntoSum(*returnSumDef, baseLocal, [&]() {
              nextLocal += totalSlots;
              sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
              return emitExpr(returnValueExpr, localsIn);
            });
        if (decoded.has_value()) {
          if (!*decoded) {
            return false;
          }
          const int32_t ptrLocal = nextLocal++;
          function.instructions.push_back(
              {IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
          return emitReturnSumStorage(ptrLocal, totalSlots);
        }
      }
      const Expr &stableReturnValueExpr = emittedReturnStmt->args().front();
      const bool stableReturnValueIsPackedResult =
          stableReturnValueExpr.kind() == Expr::Kind::Name && [&]() {
            auto localIt = emittedReturnLocals->find(stableReturnValueExpr.name());
            return localIt != emittedReturnLocals->end() &&
                   localIt->second.isResult &&
                   localIt->second.structTypeName.empty();
          }();
      StructSlotLayout layout;
      std::string aggregateStructPath;
      const std::string inferredStructPath = inferStructExprPath(stableReturnValueExpr, *emittedReturnLocals);
      if (!inferredStructPath.empty() && resolveStructSlotLayout(inferredStructPath, layout)) {
        aggregateStructPath = inferredStructPath;
      }
      if (aggregateStructPath.empty() && !stableReturnValueIsPackedResult) {
        const std::string declaredStructPath = extractDeclaredStructReturnPath();
        if (!declaredStructPath.empty() && resolveStructSlotLayout(declaredStructPath, layout)) {
          aggregateStructPath = declaredStructPath;
        }
      }
      const bool shouldStabilizeAggregateReturn =
          !aggregateStructPath.empty() && !declaredReturnIsPointerLikeHandle &&
          (stableReturnValueExpr.kind() == Expr::Kind::Call ||
           stableReturnValueExpr.kind() == Expr::Kind::Name);
      if (realCallStructReturnLocal >= 0 && !returnInlineContext.has_value() &&
          ir_lowerer::definitionReturnsBuiltinVector(defMap, function.name)) {
        if (!ir_lowerer::emitRealCallVectorReturn(*emittedReturnStmt,
                                                  *emittedReturnLocals,
                                                  realCallStructReturnLocal,
                                                  emitExpr,
                                                  allocTempLocal,
                                                  function.instructions,
                                                  rewrittenReturnStmt,
                                                  rewrittenReturnLocals,
                                                  error)) {
          return false;
        }
        emittedReturnStmt = &rewrittenReturnStmt;
        emittedReturnLocals = &rewrittenReturnLocals;
      } else if (realCallStructReturnLocal >= 0 && !returnInlineContext.has_value() &&
                 !shouldStabilizeAggregateReturn && packedResultBlockSlots == 0) {
        error = "a real call that returns a struct needs a struct value to return: " + function.name;
        return false;
      }
      if (shouldStabilizeAggregateReturn) {
        // A real call copies the struct straight into the caller's result block, its last parameter.
        const bool intoCallerBlock = realCallStructReturnLocal >= 0 && !returnInlineContext.has_value();
        int32_t baseLocal = -1;
        int32_t ptrLocal = realCallStructReturnLocal;
        if (!intoCallerBlock) {
          baseLocal = nextLocal;
          nextLocal += layout.totalSlots;
          ptrLocal = nextLocal++;
          function.instructions.push_back(
              {IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1))});
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
          function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
        }
        const int32_t srcPtrLocal = allocTempLocal();
        if (!emitExpr(stableReturnValueExpr, *emittedReturnLocals)) {
          return false;
        }
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal)});
        sumHelpers.emitKeepSumBlockInFrame(intoCallerBlock ? aggregateStructPath : std::string());
        if (intoCallerBlock ? !emitStructCopyFromPtrs(ptrLocal, srcPtrLocal, layout.totalSlots)
                            : !emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
          return false;
        }
        if (stableReturnValueExpr.kind() == Expr::Kind::Name ||
            isTemporaryStructCopySource(stableReturnValueExpr, *emittedReturnLocals)) {
          ir_lowerer::emitDisarmTemporaryStructAfterCopy(
              [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
              srcPtrLocal,
              aggregateStructPath);
        } else {
          // A value returned from a place (a field, an element) is the caller's own copy; the
          // place keeps owning its value.
          bool ranCopyHelper = false;
          if (!ir_lowerer::emitStructCopyHelpersFromPtrs(
                  ptrLocal,
                  srcPtrLocal,
                  aggregateStructPath,
                  [&](const std::string &path) -> const Definition * {
                    auto copyIt = defMap.find(path + "/Copy");
                    return copyIt == defMap.end() ? nullptr : copyIt->second;
                  },
                  [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                    return resolveStructSlotLayout(path, layoutOut);
                  },
                  [&]() { return allocTempLocal(); },
                  function.instructions,
                  *emittedReturnLocals,
                  emitInlineDefinitionCall,
                  ranCopyHelper,
                  error)) {
            return false;
          }
        }
        const int32_t returnedAddressLocal = ptrLocal;
        rewrittenReturnLocals = localsIn;
        LocalInfo returnInfo;
        returnInfo.kind = LocalInfo::Kind::Value;
        returnInfo.valueKind = LocalInfo::ValueKind::Int64;
        returnInfo.structTypeName = aggregateStructPath;
        returnInfo.index = returnedAddressLocal;
        if (const Definition *returnSumDef =
                sumHelpers.resolveSumDefinitionByPath(aggregateStructPath);
            returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
          sumHelpers.applyStdlibResultSumInfoToLocal(*returnSumDef, returnInfo);
        }
        const std::string tempReturnName = "__native_return_struct_" + std::to_string(ptrLocal);
        rewrittenReturnLocals.emplace(tempReturnName, returnInfo);
        rewrittenReturnStmt = *emittedReturnStmt;
        Expr stableReturnValueExpr;
        stableReturnValueExpr.setKind(Expr::Kind::Name);
        stableReturnValueExpr.setName(tempReturnName);
        rewrittenReturnStmt.mutableArgs().front() = std::move(stableReturnValueExpr);
        emittedReturnStmt = &rewrittenReturnStmt;
        emittedReturnLocals = &rewrittenReturnLocals;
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
      if (activeInlineContext != nullptr &&
          fileScopeStack.size() > activeInlineContext->bodyScopeDepth &&
          !function.instructions.empty() && function.instructions.back().op == IrOpcode::Jump &&
          !activeInlineContext->returnJumps.empty() &&
          activeInlineContext->returnJumps.back() + 1 == function.instructions.size()) {
        const IrInstruction returnJump = function.instructions.back();
        function.instructions.pop_back();
        for (size_t depth = fileScopeStack.size(); depth > activeInlineContext->bodyScopeDepth;
             --depth) {
          emitFileScopeCleanup(fileScopeStack[depth - 1]);
        }
        activeInlineContext->returnJumps.back() = function.instructions.size();
        function.instructions.push_back(returnJump);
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
