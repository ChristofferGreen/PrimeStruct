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
    if (const std::optional<bool> bindingResult =
            ir_lowerer::tryLowerBindingStatement(statementServices, stmt, localsIn);
        bindingResult.has_value()) {
      return *bindingResult;
    }
