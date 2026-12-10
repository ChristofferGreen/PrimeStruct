  emitStatement = [&](const Expr &stmtInput, LocalMap &localsIn) -> bool {
    Expr normalizedStmt = stmtInput;
    auto resolveDirectKeyValueHelperPath = [&](const Expr &exprIn) {
      if (!exprIn.name().empty() && exprIn.name().front() == '/') {
        return exprIn.name();
      }
      if (!exprIn.namespacePrefix().empty()) {
        std::string scoped = exprIn.namespacePrefix();
        if (!scoped.empty() && scoped.front() != '/') {
          scoped.insert(scoped.begin(), '/');
        }
        return scoped + "/" + exprIn.name();
      }
      return exprIn.name();
    };
    auto findDirectKeyValueHelperDefinition = [&](const std::string &rawPath) -> const Definition * {
      auto defIt = defMap.find(rawPath);
      if (defIt != defMap.end()) {
        return defIt->second;
      }
      const std::string specializedPrefix = rawPath + "__t";
      const std::string overloadPrefix = rawPath + "__ov";
      for (const auto &[path, def] : defMap) {
        if (def == nullptr) {
          continue;
        }
        if (path.rfind(specializedPrefix, 0) == 0 ||
            path.rfind(overloadPrefix, 0) == 0) {
          return def;
        }
      }
      return nullptr;
    };
    std::function<void(Expr &)> canonicalizeExplicitBuiltinKeyValueHelpers =
        [&](Expr &exprIn) {
          for (auto &argExpr : exprIn.mutableArgsSpan()) {
            canonicalizeExplicitBuiltinKeyValueHelpers(argExpr);
          }
          for (auto &bodyExpr : exprIn.mutableBodyArgumentsSpan()) {
            canonicalizeExplicitBuiltinKeyValueHelpers(bodyExpr);
          }
          if (exprIn.kind() != Expr::Kind::Call || exprIn.isMethodCall || exprIn.args().empty()) {
            return;
          }
          std::string helperName;
          if (!resolveKeyValueHelperAliasName(exprIn, helperName) ||
              (helperName != "count" && helperName != "contains" &&
               helperName != "tryAt")) {
            return;
          }
          if (exprIn.name().find('/') == std::string::npos && exprIn.namespacePrefix().empty() &&
              exprIn.templateArgs().empty()) {
            return;
          }
          const std::string rawPath = resolveDirectKeyValueHelperPath(exprIn);
          std::string directHelperName;
          const auto *metadata =
              keyValueHelperSurfaceMetadata();
          if (metadata != nullptr &&
              resolvePublishedStdlibSurfaceMemberName(
                  rawPath,
                  metadata->id,
                  directHelperName) &&
              findDirectKeyValueHelperDefinition(rawPath) != nullptr) {
            return;
          }
          exprIn.setName(helperName);
          exprIn.mutableNamespacePrefix().clear();
          exprIn.mutableTemplateArgs().clear();
        };
    canonicalizeExplicitBuiltinKeyValueHelpers(normalizedStmt);
    const Expr &stmt = normalizedStmt;
    // The definition whose result a `return` statement here returns, and whether it is a real call that returns its
    // result in a block of its caller.
    const auto declaredReturnDefinition = [&]() -> const Definition * {
      const auto defIt = defMap.find(activeInlineContext != nullptr ? activeInlineContext->defPath
                                                                    : function.name);
      return defIt == defMap.end() ? nullptr : defIt->second;
    };
    const bool realCallStructResult =
        realCallStructReturnLocal >= 0 && activeInlineContext == nullptr;
    auto extractDeclaredStructReturnPath = [&]() {
      const Definition *returnDef = declaredReturnDefinition();
      if (returnDef == nullptr) {
        return std::string{};
      }
      // A real call returns a builtin `map` (a spawned call's) as its storage struct.
      if (realCallStructResult) {
        if (std::string mapPath = ir_lowerer::declaredReturnMapStoragePath(*returnDef, defMap);
            !mapPath.empty()) {
          return mapPath;
        }
      }
      return ir_lowerer::declaredReturnStructPath(*returnDef, resolveStructTypeName);
    };
    // A builtin vector local owns its record only when the initializer makes a fresh vector (the
    // vector constructor or a user definition returning one), never when it aliases a name, field,
    // element or stdlib accessor result.
    auto initializerMakesFreshBuiltinVector = [&](const LocalInfo &vectorInfo,
                                                  const Expr &initExpr) {
      if (fileScopeStack.empty() || vectorInfo.kind != LocalInfo::Kind::Vector ||
          vectorInfo.isSoaVector) {
        return false;
      }
      // `take(storage)` moves the vector out of uninitialized storage: the binding owns it now.
      const bool takesFromStorage = initExpr.kind() == Expr::Kind::Call && !initExpr.isMethodCall &&
                                    isSimpleCallName(initExpr, "take") &&
                                    initExpr.args().size() == 1;
      return takesFromStorage || ir_lowerer::isTaskVectorWait(initExpr, localsIn) ||
             ir_lowerer::isFreshBuiltinVectorExpr(
                 initExpr,
                 ir_lowerer::makeCallOrMethodResolver(
                     resolveDefinitionCall, resolveMethodCallDefinition, localsIn),
                 &setupStage.inferredVectorResults);
    };
    // A `soa<T>` local owns its record when the initializer makes a fresh soa.
    auto initializerMakesFreshSoa = [&](const LocalInfo &soaInfo, const Expr &initExpr) {
      return soaInfo.isSoaVector && !soaInfo.structTypeName.empty() && !fileScopeStack.empty() &&
             ir_lowerer::isFreshSoaVectorExpr(
                 initExpr,
                 ir_lowerer::makeCallOrMethodResolver(
                     resolveDefinitionCall, resolveMethodCallDefinition, localsIn),
                 &setupStage.inferredSoaResults);
    };
    auto extractDeclaredSumReturnDefinition = [&]() -> const Definition * {
      const std::string &definitionPath =
          activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
      auto defIt = defMap.find(definitionPath);
      if (defIt == defMap.end() || defIt->second == nullptr) {
        return nullptr;
      }
      for (const auto &transform : defIt->second->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        if (const Definition *sumDef = sumHelpers.resolveSumDefinitionForTypeText(
            trimTemplateTypeText(transform.templateArgs.front()),
            defIt->second->namespacePrefix)) {
          return sumDef;
        }
        break;
      }
      const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
      if (semanticTargets.hasSemanticProduct) {
        const SemanticProgramReturnFact *returnFact =
            findSemanticProductReturnFactByPath(semanticTargets, definitionPath);
        if (returnFact != nullptr) {
          auto resolveSemanticReturnSum =
              [&](const std::string &typeText, SymbolId typeTextId) -> const Definition * {
            return sumHelpers.resolveSumDefinitionForTypeText(
                resolveSemanticProductTypeText(semanticTargets.semanticProgram,
                                               typeText,
                                               typeTextId),
                defIt->second->namespacePrefix);
          };
          if (const Definition *sumDef =
                  resolveSemanticReturnSum(returnFact->structPath,
                                           returnFact->structPathId)) {
            return sumDef;
          }
          if (const Definition *sumDef =
                  resolveSemanticReturnSum(returnFact->bindingTypeText,
                                           returnFact->bindingTypeTextId)) {
            return sumDef;
          }
        }
      }
      return nullptr;
    };
    const Definition *declaredReturnDef = declaredReturnDefinition();
    const std::string declaredReturnBase =
        declaredReturnDef != nullptr ? ir_lowerer::declaredReturnTypeBase(*declaredReturnDef)
                                     : std::string{};
    const bool declaredReturnIsReferenceHandle = declaredReturnBase == "Reference";
    const bool declaredReturnIsPointerLikeHandle =
        declaredReturnBase == "Reference" || declaredReturnBase == "Pointer" ||
        (declaredReturnBase == "map" && !realCallStructResult);
    if (!stmt.isBinding && stmt.kind() == Expr::Kind::StringLiteral) {
      error = "native backend does not support string literal statements";
      return false;
    }
    if (stmt.isBinding) {
      if (stmt.args().size() != 1) {
        error = "binding requires exactly one argument";
        return false;
      }
      if (localsIn.count(stmt.name()) > 0) {
        error = "binding redefines existing name: " + stmt.name();
        return false;
      }
      const Expr &init = stmt.args().front();
      std::string uninitializedType;
      if (!extractUninitializedTemplateArg(stmt, uninitializedType) &&
          init.kind() == Expr::Kind::Call && !init.isMethodCall &&
          isSimpleCallName(init, "uninitialized") && init.templateArgs().size() == 1) {
        uninitializedType = trimTemplateTypeText(init.templateArgs().front());
      }
      if (!uninitializedType.empty()) {
        if (const Definition *sumDef = sumHelpers.resolveSumDefinitionForTypeText(
                uninitializedType, stmt.namespacePrefix())) {
          int32_t totalSlots = 0;
          if (!sumHelpers.loweredSumSlotCount(*sumDef, totalSlots)) {
            if (!error.empty()) {
              return false;
            }
            if (const SumVariant *unsupportedVariant = sumHelpers.firstUnsupportedSumPayloadVariant(*sumDef);
                unsupportedVariant != nullptr) {
              error = sumHelpers.unsupportedSumPayloadError(*sumDef, *unsupportedVariant);
            } else {
              error = "native backend does not support sum payload type on " + sumDef->fullPath;
            }
            return false;
          }
          LocalInfo info;
          info.isMutable = isBindingMutable(stmt);
          info.isUninitializedStorage = true;
          info.kind = LocalInfo::Kind::Value;
          info.structTypeName = sumDef->fullPath;
          info.structSlotCount = totalSlots;
          const int32_t baseLocal = nextLocal;
          nextLocal += totalSlots;
          info.index = nextLocal++;
          sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
          function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
          localsIn.emplace(stmt.name(), info);
          return true;
        }
        UninitializedTypeInfo uninitInfo;
        if (!resolveUninitializedTypeInfo(uninitializedType, stmt.namespacePrefix(), uninitInfo)) {
          if (error.empty()) {
            error = "native backend does not support uninitialized storage for type: " + uninitializedType;
          }
          return false;
        }
        LocalInfo info;
        info.isMutable = isBindingMutable(stmt);
        info.isUninitializedStorage = true;
        info.kind = uninitInfo.kind;
        info.valueKind = uninitInfo.valueKind;
        info.keyValueKeyKind = uninitInfo.keyValueKeyKind;
        info.keyValueValueKind = uninitInfo.keyValueValueKind;
        info.structTypeName = uninitInfo.structPath;
        if (info.kind == LocalInfo::Kind::Value && !info.structTypeName.empty()) {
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
          localsIn.emplace(stmt.name(), info);
          return true;
        }
        info.index = nextLocal++;
        IrOpcode zeroOp = IrOpcode::PushI32;
        uint64_t zeroImm = 0;
        if (!selectUninitializedStorageZeroInstruction(
                info.kind, info.valueKind, stmt.name(), zeroOp, zeroImm, error)) {
          return false;
        }
        function.instructions.push_back({zeroOp, zeroImm});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
        localsIn.emplace(stmt.name(), info);
        return true;
      }
      auto isLocalAutoBindingCandidate = [&](const Expr &bindingExpr) {
        std::string explicitTypeName;
        std::vector<std::string> explicitTemplateArgs;
        if (!extractFirstBindingTypeTransform(bindingExpr, explicitTypeName, explicitTemplateArgs)) {
          return true;
        }
        return trimTemplateTypeText(explicitTypeName) == "auto";
      };
      Expr semanticLocalAutoBindingExpr;
      const Expr *bindingTypeExpr = &stmt;
      if (callResolutionAdapters.semanticProgram != nullptr &&
          stmt.semanticNodeId != 0 &&
          isLocalAutoBindingCandidate(stmt)) {
        const SemanticProgramLocalAutoFact *localAutoFact =
            findSemanticProductLocalAutoFactBySemanticId(
                callResolutionAdapters.semanticProductTargets.semanticIndex,
                stmt);
        std::string bindingTypeText;
        if (localAutoFact != nullptr) {
          if (localAutoFact->bindingTypeTextId != InvalidSymbolId) {
            bindingTypeText = std::string(semanticProgramResolveCallTargetString(
                *callResolutionAdapters.semanticProgram,
                localAutoFact->bindingTypeTextId));
          }
          if (bindingTypeText.empty()) {
            bindingTypeText = localAutoFact->bindingTypeText;
          }
          bindingTypeText = trimTemplateTypeText(bindingTypeText);
        }
        if (bindingTypeText.empty()) {
          const std::string scopePath =
              activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
          error = "missing semantic-product local-auto fact: " + scopePath + " -> local " +
                  (stmt.name().empty() ? std::string("<unnamed>") : stmt.name());
          return false;
        }
        semanticLocalAutoBindingExpr = stmt;
        semanticLocalAutoBindingExpr.semanticNodeId = 0;
        semanticLocalAutoBindingExpr.mutableTransforms().clear();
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
          semanticTypeTransform.name = bindingTypeText;
        }
        semanticLocalAutoBindingExpr.mutableTransforms().push_back(
            std::move(semanticTypeTransform));
        bindingTypeExpr = &semanticLocalAutoBindingExpr;
      }
      if (const std::optional<bool> taskSpawnResult = ir_lowerer::tryLowerTaskSpawnBinding(
              stmt, *bindingTypeExpr, init, localsIn, taskSpawnBindingServices);
          taskSpawnResult.has_value()) {
        return *taskSpawnResult;
      }
      const StatementBindingTypeInfo bindingTypeInfo = inferStatementBindingTypeInfo(
          *bindingTypeExpr,
          init,
          localsIn,
          hasExplicitBindingTypeTransform,
          bindingKind,
          bindingValueKind,
          inferExprKind,
          [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
          callResolutionAdapters.semanticProgram,
          &callResolutionAdapters.semanticProductTargets.semanticIndex);
      LocalInfo::Kind kind = bindingTypeInfo.kind;
      LocalInfo::ValueKind valueKind = bindingTypeInfo.valueKind;
      LocalInfo::ValueKind keyValueKeyKind = bindingTypeInfo.keyValueKeyKind;
      LocalInfo::ValueKind keyValueValueKind = bindingTypeInfo.keyValueValueKind;
      std::string structTypeName = bindingTypeInfo.structTypeName;
      LocalInfo info;
      auto extractDeclaredResultValueType = [&](const std::string &typeText, std::string &valueTypeOut) {
        valueTypeOut.clear();
        std::string base;
        std::string argList;
        std::vector<std::string> args;
        if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argList) ||
            normalizeCollectionBindingTypeName(base) != "Result" ||
            !splitTemplateArgs(argList, args) || args.size() != 2) {
          return false;
        }
        valueTypeOut = trimTemplateTypeText(args.front());
        return true;
      };
      auto assignDeclaredResultStructType = [&](const std::string &typeText) {
        if (!info.resultHasValue || info.resultValueCollectionKind != LocalInfo::Kind::Value) {
          return;
        }
        std::string structPath;
        const std::string normalizedTypeText = trimTemplateTypeText(typeText);
        if (resolveStructTypeName(normalizedTypeText, stmt.namespacePrefix(), structPath)) {
          info.resultValueStructType = std::move(structPath);
          info.resultValueKind = LocalInfo::ValueKind::Unknown;
        } else if (normalizedTypeText == "ContainerError" ||
                   normalizedTypeText == primec::collection_helpers::kCanonicalContainerErrorType) {
          info.resultValueStructType = primec::collection_helpers::kCanonicalContainerErrorType;
          info.resultValueKind = LocalInfo::ValueKind::Unknown;
        } else if (normalizedTypeText == "ImageError" ||
                   normalizedTypeText == "/std/image/ImageError") {
          info.resultValueStructType = "/std/image/ImageError";
          info.resultValueKind = LocalInfo::ValueKind::Unknown;
        } else if (normalizedTypeText == "GfxError" || normalizedTypeText == "/std/gfx/GfxError" ||
                   normalizedTypeText == "/std/gfx/experimental/GfxError") {
          info.resultValueStructType = normalizedTypeText == "/std/gfx/experimental/GfxError"
                                           ? "/std/gfx/experimental/GfxError"
                                           : "/std/gfx/GfxError";
          info.resultValueKind = LocalInfo::ValueKind::Unknown;
        }
      };
      auto assignDeclaredResultFileHandle = [&](const std::string &typeText) {
        std::string base;
        std::string arg;
        info.resultValueIsFileHandle =
            info.resultHasValue && splitTemplateTypeName(trimTemplateTypeText(typeText), base, arg) &&
            normalizeCollectionBindingTypeName(base) == "File";
      };
      auto assignDeclaredResultCollection = [&](const std::string &typeText) {
        info.resultValueCollectionKind = LocalInfo::Kind::Value;
        info.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
        if (!info.resultHasValue) {
          return;
        }
        resolveSupportedResultCollectionType(
            typeText, info.resultValueCollectionKind, info.resultValueKind, &info.resultValueMapKeyKind);
      };
      info.isMutable = isBindingMutable(stmt);
      info.kind = kind;
      info.valueKind = valueKind;
      info.keyValueKeyKind = keyValueKeyKind;
      info.keyValueValueKind = keyValueValueKind;
      info.structTypeName = structTypeName;
      info.referenceToArray = bindingTypeInfo.referenceToArray;
      info.pointerToArray = bindingTypeInfo.pointerToArray;
      info.referenceToVector = bindingTypeInfo.referenceToVector;
      info.pointerToVector = bindingTypeInfo.pointerToVector;
      info.referenceToBuffer = bindingTypeInfo.referenceToBuffer;
      info.pointerToBuffer = bindingTypeInfo.pointerToBuffer;
      info.isSoaVector = bindingTypeInfo.isSoaVector;
      info.usesBuiltinCollectionLayout = bindingTypeInfo.usesBuiltinCollectionLayout;
      const bool semanticLocalAutoBinding = bindingTypeExpr != &stmt;
      const Expr &bindingTypeExprRef = *bindingTypeExpr;
#include "IrLowererLowerStatementsBindingLocalInfo.h"
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
      auto applyWrappedStdlibResultSumBindingInfo = [&]() {
        if (info.kind != LocalInfo::Kind::Reference &&
            info.kind != LocalInfo::Kind::Pointer) {
          return;
        }
        for (const auto &transform : bindingTypeExprRef.transforms()) {
          if ((info.kind == LocalInfo::Kind::Reference &&
               transform.name != "Reference") ||
              (info.kind == LocalInfo::Kind::Pointer &&
               transform.name != "Pointer") ||
              transform.templateArgs.size() != 1) {
            continue;
          }
          const std::string targetType =
              trimTemplateTypeText(transform.templateArgs.front());
          if (const Definition *sumDef =
                  sumHelpers.resolveSumDefinitionForTypeText(targetType, stmt.namespacePrefix());
              sumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*sumDef)) {
            sumHelpers.applyStdlibResultSumInfoToLocal(*sumDef, info);
          }
          return;
        }
      };
      applyWrappedStdlibResultSumBindingInfo();
      auto resolveBindingSumDefinition = [&]() -> const Definition * {
        if (info.kind != LocalInfo::Kind::Value) {
          return nullptr;
        }
        if (const Definition *sumDef = sumHelpers.resolveSumDefinitionForTypeText(
                info.structTypeName, stmt.namespacePrefix())) {
          return sumDef;
        }
        auto resolveSemanticSumTypeText =
            [&](const std::string &typeText, SymbolId typeTextId) -> const Definition * {
          const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
          return sumHelpers.resolveSumDefinitionForTypeText(
              resolveSemanticProductTypeText(semanticTargets.semanticProgram, typeText, typeTextId),
              stmt.namespacePrefix());
        };
        for (const auto &transform : bindingTypeExprRef.transforms()) {
          if (transform.name == "effects" || transform.name == "capabilities" ||
              isBindingQualifierName(transform.name) || !transform.arguments.empty()) {
            continue;
          }
          std::string typeText = trimTemplateTypeText(transform.name);
          if (!transform.templateArgs.empty()) {
            typeText += "<" + joinTemplateArgsText(transform.templateArgs) + ">";
          }
          if (const Definition *sumDef =
                  sumHelpers.resolveSumDefinitionForTypeText(typeText, stmt.namespacePrefix())) {
            return sumDef;
          }
          break;
        }
        const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
        if (semanticTargets.hasSemanticProduct) {
          const SemanticProgramBindingFact *bindingFact = nullptr;
          if (stmt.semanticNodeId != 0) {
            bindingFact = findSemanticProductBindingFact(semanticTargets, stmt);
          }
          if (bindingFact != nullptr) {
            if (const Definition *sumDef = resolveSemanticSumTypeText(
                    bindingFact->bindingTypeText,
                    bindingFact->bindingTypeTextId)) {
              return sumDef;
            }
          }
          if (const SemanticProgramBindingFact *initBindingFact =
                  findSemanticProductBindingFact(semanticTargets, init);
              initBindingFact != nullptr) {
            if (const Definition *sumDef = resolveSemanticSumTypeText(
                    initBindingFact->bindingTypeText,
                    initBindingFact->bindingTypeTextId)) {
              return sumDef;
            }
          }
          if (const SemanticProgramQueryFact *initQueryFact =
                  findSemanticProductQueryFact(semanticTargets, init);
              initQueryFact != nullptr) {
            if (const Definition *sumDef = resolveSemanticSumTypeText(
                    initQueryFact->bindingTypeText,
                    initQueryFact->bindingTypeTextId)) {
              return sumDef;
            }
            if (const Definition *sumDef = resolveSemanticSumTypeText(
                    initQueryFact->queryTypeText,
                    initQueryFact->queryTypeTextId)) {
              return sumDef;
            }
          }
        }
        return nullptr;
      };
      if (const Definition *sumDef = resolveBindingSumDefinition()) {
        int32_t totalSlots = 0;
        if (!sumHelpers.loweredSumSlotCount(*sumDef, totalSlots)) {
          if (!error.empty()) {
            return false;
          }
          LoweredSumVariantSelection selection;
          const bool selectedForDiagnostic =
              sumHelpers.selectSumVariantForInitializer(init, *sumDef, localsIn, selection);
          if (!selectedForDiagnostic && !error.empty()) {
            return false;
          }
          if (selectedForDiagnostic && selection.variant != nullptr) {
            error = sumHelpers.unsupportedSumPayloadError(*sumDef, *selection.variant);
          } else if (const SumVariant *unsupportedVariant = sumHelpers.firstUnsupportedSumPayloadVariant(*sumDef);
                     unsupportedVariant != nullptr) {
            error = sumHelpers.unsupportedSumPayloadError(*sumDef, *unsupportedVariant);
          } else {
            error = "native backend does not support sum payload type on " + sumDef->fullPath;
          }
          return false;
        }
        const int32_t baseLocal = nextLocal;
        nextLocal += totalSlots;
        info.kind = LocalInfo::Kind::Value;
        info.valueKind = LocalInfo::ValueKind::Int64;
        info.structTypeName = sumDef->fullPath;
        info.structSlotCount = totalSlots;
        sumHelpers.applyStdlibResultSumInfoToLocal(*sumDef, info);
        info.index = nextLocal++;
        sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
        function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
        bool emittedSumMove = false;
        if (!sumHelpers.tryEmitLoweredSumMoveIntoLocal(baseLocal, *sumDef, init, localsIn, emittedSumMove)) {
          return false;
        }
        if (!emittedSumMove && !sumHelpers.emitLoweredSumConstructionIntoLocal(baseLocal, *sumDef, init, localsIn)) {
          return false;
        }
        // A sum local built from a fresh value owns its payload and destroys it at scope end. A `mut` one
        // built from a place only stands for that place's value until an assignment gives it one of its own.
        const bool ownsFreshSum = !emittedSumMove && init.kind() == Expr::Kind::Call &&
                                  !init.isFieldAccess &&
                                  isTemporaryStructCopySource(init, localsIn);
        // `move(other)` hands over what `other` owned.
        int32_t movedFromDropFlagLocal = -1;
        if (emittedSumMove) {
          if (const auto movedIt = localsIn.find(init.args().front().name());
              movedIt != localsIn.end()) {
            movedFromDropFlagLocal = movedIt->second.dropFlagLocal;
          }
        }
        if (!fileScopeStack.empty() &&
            (ownsFreshSum || info.isMutable || movedFromDropFlagLocal >= 0) &&
            sumHelpers.sumPayloadsNeedDestroy(*sumDef)) {
          info.dropFlagLocal = allocTempLocal();
          if (movedFromDropFlagLocal >= 0) {
            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(movedFromDropFlagLocal)});
            function.instructions.push_back({IrOpcode::PushI32, 0});
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(movedFromDropFlagLocal)});
          } else {
            function.instructions.push_back({IrOpcode::PushI32, ownsFreshSum ? 1u : 0u});
          }
          function.instructions.push_back(
              {IrOpcode::StoreLocal, static_cast<uint64_t>(info.dropFlagLocal)});
          LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, sumDef->fullPath};
          entry.sumDef = sumDef;
          setupStage.dropEntries.push_back(std::move(entry));
          fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
        }
        localsIn.emplace(stmt.name(), info);
        return true;
      }
      if (info.kind == LocalInfo::Kind::Value &&
          info.valueKind == LocalInfo::ValueKind::Unknown &&
          info.structTypeName.empty()) {
        if (init.kind() == Expr::Kind::Call) {
          if (const Definition *initCallee = resolveDefinitionCall(init);
              initCallee != nullptr && ir_lowerer::isStructDefinition(*initCallee)) {
            info.structTypeName = initCallee->fullPath;
            info.valueKind = LocalInfo::ValueKind::Int64;
          }
        }
        if (info.structTypeName.empty()) {
          for (const auto &transform : bindingTypeExprRef.transforms()) {
            if (transform.name == "effects" || transform.name == "capabilities" ||
                isBindingQualifierName(transform.name) || !transform.arguments.empty()) {
              continue;
            }
            std::string resolvedStructPath;
            if (resolveStructTypeName(transform.name, stmt.namespacePrefix(), resolvedStructPath)) {
              info.structTypeName = std::move(resolvedStructPath);
            } else if (transform.name == "ImageError" ||
                       transform.name == "/std/image/ImageError") {
              info.structTypeName = "/std/image/ImageError";
            } else if (transform.name == "ContainerError" ||
                       transform.name == primec::collection_helpers::kCanonicalContainerErrorType) {
              info.structTypeName = primec::collection_helpers::kCanonicalContainerErrorType;
            } else if (transform.name == "GfxError" || transform.name == "/std/gfx/GfxError" ||
                       transform.name == "/std/gfx/experimental/GfxError") {
              info.structTypeName =
                  transform.name == "/std/gfx/experimental/GfxError" ? "/std/gfx/experimental/GfxError"
                                                                      : "/std/gfx/GfxError";
            }
            break;
          }
          if (!info.structTypeName.empty()) {
            info.valueKind = LocalInfo::ValueKind::Int64;
          }
        }
      }
      if (info.kind == LocalInfo::Kind::Value && !info.structTypeName.empty()) {
        std::string initStruct = inferStructExprPath(init, localsIn);
        const Definition *initCallee = nullptr;
        if (init.kind() == Expr::Kind::Call) {
          initCallee = resolveDefinitionCall(init);
        }
