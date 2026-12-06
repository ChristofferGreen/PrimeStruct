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

  // Lowers a scalar expression that runs conditionally or repeatedly inside one statement (a loop condition,
  // the right side of `and`/`or`) in a scope of its own, so the hidden locals it makes are destroyed each
  // time it has run instead of at the end of the statement.
  auto emitScopedValueExpr = [&](const Expr &valueExpr, const LocalMap &valueLocals) -> bool {
    pushFileScope();
    if (!emitExpr(valueExpr, valueLocals)) {
      return false;
    }
    if (!fileScopeStack.back().empty()) {
      const int32_t resultLocal = allocTempLocal();
      function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal)});
      emitFileScopeCleanup(fileScopeStack.back());
      function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
    }
    popFileScope();
    return true;
  };

  // An element read from a fresh builtin vector inside a statement: the vector becomes a hidden local that
  // lives to the end of the statement (see `emitExpr`), so the element is a place like any other.
  auto readsStatementVectorTemporary = [&](const Expr &candidate, const LocalMap &localsIn) {
    return candidate.kind() == Expr::Kind::Call && candidate.args().size() == 2 &&
           !fileScopeStack.empty() && setupStage.statementNesting > 0 &&
           ir_lowerer::isFreshBuiltinVectorExpr(
               candidate.args().front(),
               ir_lowerer::makeCallOrMethodResolver(
                   resolveDefinitionCall, resolveMethodCallDefinition, localsIn));
  };

  // A place (a chain of field and element reads) inside such a statement temporary: it is gone when the
  // statement ends, so a binding cannot stay a view of it.
  auto isPlaceInStatementVectorTemporary = [&](const Expr &place, const LocalMap &localsIn) {
    const Expr *current = &place;
    while (current->kind() == Expr::Kind::Call && !current->args().empty()) {
      if (readsStatementVectorTemporary(*current, localsIn)) {
        return true;
      }
      if (!(current->isFieldAccess && current->args().size() == 1) &&
          !ir_lowerer::isElementAccessCopySourceExpr(*current)) {
        return false;
      }
      current = &current->args().front();
    }
    return false;
  };

  // An array a definition returns that is a heap buffer (IrLowererReturnedArray.h) and is only read or copied by
  // the call it is an argument of (`make()[0]`, `make().count()`, a call that returns a scalar, `assign`) is bound
  // to a hidden local that lives to the end of the statement and frees the buffer there.
  auto hoistReturnedArrayArguments = [&](const Expr &expr,
                                         const LocalMap &localsIn,
                                         Expr &rewrittenOut,
                                         LocalMap &hoistedLocals) -> bool {
    if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isFieldAccess ||
        expr.args().empty() || fileScopeStack.empty() || setupStage.statementNesting <= 0) {
      return false;
    }
    const auto returnedArrayCallee = [&](const Expr &arg) -> const Definition * {
      if (arg.kind() != Expr::Kind::Call || arg.isBinding || arg.isMethodCall ||
          arg.isFieldAccess || arg.isBraceConstructor) {
        return nullptr;
      }
      const Definition *argCallee = resolveDefinitionCall(arg);
      return argCallee != nullptr &&
                     ir_lowerer::declaresScalarArrayResult(*argCallee, valueKindFromTypeName)
                 ? argCallee
                 : nullptr;
    };
    if (std::none_of(expr.args().begin(), expr.args().end(), [&](const Expr &arg) {
          return returnedArrayCallee(arg) != nullptr;
        })) {
      return false;
    }
    const bool readsOnly = ir_lowerer::callReadsReturnedArrays(
        expr, localsIn, resolveDefinitionCall, getReturnInfo, inferStructExprPath);
    if (!readsOnly) {
      return false;
    }
    bool hoisted = false;
    for (size_t i = 0; i < expr.args().size(); ++i) {
      const Expr &arg = expr.args()[i];
      if (returnedArrayCallee(arg) == nullptr) {
        continue;
      }
      if (!hoisted) {
        rewrittenOut = expr;
        hoistedLocals = localsIn;
        hoisted = true;
      }
      Expr hiddenBinding;
      hiddenBinding.setKind(Expr::Kind::Call);
      hiddenBinding.isBinding = true;
      hiddenBinding.setName("__returned_array_" + std::to_string(allocTempLocal()));
      hiddenBinding.setNamespacePrefix(arg.namespacePrefix());
      hiddenBinding.sourceLine = arg.sourceLine;
      hiddenBinding.sourceColumn = arg.sourceColumn;
      hiddenBinding.mutableArgs().push_back(arg);
      const size_t scopeDepth = fileScopeStack.size() - 1;
      const size_t entriesBefore = fileScopeStack[scopeDepth].size();
      if (!emitStatement(hiddenBinding, hoistedLocals)) {
        return true;
      }
      for (size_t entry = entriesBefore; entry < fileScopeStack[scopeDepth].size(); ++entry) {
        if (fileScopeStack[scopeDepth][entry] < 0) {
          setupStage.statementTemporaryDrops.push_back(fileScopeStack[scopeDepth][entry]);
        }
      }
      Expr nameExpr;
      nameExpr.setKind(Expr::Kind::Name);
      nameExpr.setName(hiddenBinding.name());
      nameExpr.setNamespacePrefix(arg.namespacePrefix());
      rewrittenOut.mutableArgs()[i] = std::move(nameExpr);
    }
    return hoisted;
  };

  emitExpr = [&, semanticProgram](const Expr &expr, const LocalMap &localsIn) -> bool {
    if (expr.isLambda) {
      error = "IR backends do not support lambdas";
      return false;
    }
    {
      Expr hoistedExpr;
      LocalMap hoistedLocals;
      if (hoistReturnedArrayArguments(expr, localsIn, hoistedExpr, hoistedLocals)) {
        return error.empty() && emitExpr(hoistedExpr, hoistedLocals);
      }
    }
    // A fresh builtin vector that is only read (`make_values().count()`, `make_rows()[1i32].id`) is a hidden
    // local of a scope that spans the read: it is lowered like any named vector and destroyed once the scalar
    // result is loaded (docs/spec/value-lifecycle.md, Ownership).
    if (expr.kind() == Expr::Kind::Call && !expr.isBinding && !fileScopeStack.empty()) {
      size_t fieldDepth = 0;
      const Expr *read = &expr;
      while (read->isFieldAccess && read->args().size() == 1 &&
             read->args().front().kind() == Expr::Kind::Call) {
        read = &read->args().front();
        ++fieldDepth;
      }
      const bool countRead =
          read->args().size() == 1 && fieldDepth == 0 &&
          (isSimpleCallName(*read, "count") || isSimpleCallName(*read, "capacity"));
      const bool elementRead = read->args().size() == 2 && (isSimpleCallName(*read, "at") ||
                                                            isSimpleCallName(*read, "at_unsafe"));
      if ((countRead || elementRead) && !read->isFieldAccess && !read->isBinding &&
          read->bodyArguments().empty() &&
          (ir_lowerer::isTaskVectorWait(read->args().front(), localsIn) ||
           ir_lowerer::isFreshBuiltinVectorExpr(
               read->args().front(),
               ir_lowerer::makeCallOrMethodResolver(
                   resolveDefinitionCall, resolveMethodCallDefinition, localsIn)))) {
        const Definition *reader = read->isMethodCall ? resolveMethodCallDefinition(*read, localsIn)
                                                      : resolveDefinitionCall(*read);
        const auto resultKind =
            countRead ? LocalInfo::ValueKind::Int32 : inferExprKind(expr, localsIn);
        const bool scalarResult = resultKind != LocalInfo::ValueKind::Unknown &&
                                  resultKind != LocalInfo::ValueKind::String &&
                                  (countRead || inferStructExprPath(expr, localsIn).empty());
        // An element read as a struct, a `String` or a vector stays a place inside the hidden local, which
        // then lives to the end of the statement: every consumer copies out of it like out of a named vector.
        const bool statementLifetime =
            !scalarResult && elementRead && fieldDepth == 0 && setupStage.statementNesting > 0;
        if ((reader == nullptr || reader->fullPath.rfind("/std/", 0) == 0) &&
            (scalarResult || statementLifetime)) {
          const Expr &receiver = read->args().front();
          Expr hiddenBinding;
          hiddenBinding.setKind(Expr::Kind::Call);
          hiddenBinding.isBinding = true;
          hiddenBinding.setName("__vector_read_" + std::to_string(allocTempLocal()));
          hiddenBinding.setNamespacePrefix(receiver.namespacePrefix());
          hiddenBinding.sourceLine = receiver.sourceLine;
          hiddenBinding.sourceColumn = receiver.sourceColumn;
          hiddenBinding.mutableArgs().push_back(receiver);
          // The declared type of the hidden local: the constructor's element or the callee's return type.
          Transform vectorType;
          vectorType.name = "vector";
          std::string collectionName;
          if (getBuiltinCollectionName(receiver, collectionName)) {
            vectorType.templateArgs = receiver.templateArgs();
          } else if (isSimpleCallName(receiver, "wait") && receiver.args().size() == 1 &&
                     receiver.args().front().kind() == Expr::Kind::Name) {
            // The vector a task returned: its element type is on the handle.
            const auto handleIt = localsIn.find(receiver.args().front().name());
            if (handleIt != localsIn.end() &&
                !handleIt->second.taskResultVectorElementText.empty()) {
              vectorType.templateArgs.push_back(handleIt->second.taskResultVectorElementText);
            }
          } else if (const Definition *maker = ir_lowerer::makeCallOrMethodResolver(
                         resolveDefinitionCall, resolveMethodCallDefinition, localsIn)(receiver);
                     maker != nullptr) {
            hiddenBinding.setNamespacePrefix(maker->namespacePrefix);
            for (const auto &transform : maker->transforms) {
              std::string base;
              std::string elementText;
              if (transform.name == "return" && transform.templateArgs.size() == 1 &&
                  splitTemplateTypeName(
                      trimTemplateTypeText(transform.templateArgs.front()), base, elementText)) {
                vectorType.templateArgs.push_back(trimTemplateTypeText(elementText));
                break;
              }
            }
          }
          if (vectorType.templateArgs.size() == 1) {
            hiddenBinding.mutableTransforms().push_back(std::move(vectorType));
          }
          Expr readExpr = expr;
          Expr *readCopy = &readExpr;
          for (size_t depth = 0; depth < fieldDepth; ++depth) {
            readCopy = &readCopy->mutableArgs().front();
          }
          Expr &receiverName = readCopy->mutableArgs().front();
          receiverName = Expr{};
          receiverName.setKind(Expr::Kind::Name);
          receiverName.setName(hiddenBinding.name());
          receiverName.setNamespacePrefix(receiver.namespacePrefix());
          if (statementLifetime) {
            const size_t scopeDepth = fileScopeStack.size() - 1;
            const size_t entriesBefore = fileScopeStack[scopeDepth].size();
            LocalMap readLocals = localsIn;
            if (!emitStatement(hiddenBinding, readLocals)) {
              return false;
            }
            for (size_t entry = entriesBefore; entry < fileScopeStack[scopeDepth].size(); ++entry) {
              if (fileScopeStack[scopeDepth][entry] < 0) {
                setupStage.statementTemporaryDrops.push_back(fileScopeStack[scopeDepth][entry]);
              }
            }
            return emitExpr(readExpr, readLocals);
          }
          pushFileScope();
          LocalMap readLocals = localsIn;
          if (!emitStatement(hiddenBinding, readLocals) || !emitExpr(readExpr, readLocals)) {
            return false;
          }
          const int32_t resultLocal = allocTempLocal();
          function.instructions.push_back(
              {IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal)});
          emitFileScopeCleanup(fileScopeStack.back());
          popFileScope();
          function.instructions.push_back(
              {IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
          return true;
        }
      }
    }
    // A method call or element read on a call result that owns resources (`make_values().count()`)
    // binds the receiver to a hidden local that lives to the end of the statement and is destroyed
    // there, so the receiver is evaluated once and is still alive while the method reads it
    // (docs/spec/value-lifecycle.md).
    const bool receiverReadForm =
        expr.isMethodCall ||
        // A stdlib reader (`at`, `count`, `capacity`) of a stdlib vector record a call returns (the builtin vector
        // keeps its own path). `count(make())` keeps its plain name until the call is emitted, so the name is
        // matched as spelled as well as by the path of the resolved helper.
        (expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.args().empty() &&
         (ir_lowerer::isStdlibVectorValueReaderPath(expr.name(), expr.args().size()) ||
          (expr.args().size() == 1 &&
           (isSimpleCallName(expr, "count") || isSimpleCallName(expr, "capacity")))) &&
         expr.args().front().kind() == Expr::Kind::Call &&
         ir_lowerer::isCollectionVectorRecordPath(
             inferStructExprPath(expr.args().front(), localsIn))) ||
        (expr.args().size() == 2 &&
         (isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe")));
    if (expr.kind() == Expr::Kind::Call && receiverReadForm && !expr.isBinding &&
        !expr.isFieldAccess && !expr.args().empty() &&
        expr.args().front().kind() == Expr::Kind::Call && !fileScopeStack.empty() &&
        setupStage.statementNesting > 0 &&
        // A call shaped like an element access (`bag.at(i)`) is a temporary when it resolves to a user definition
        // that returns the value; a builtin vector's element read is a place (`isTemporaryStructCopySource`).
        ((!ownedTemporaryStructPath(expr.args().front(), localsIn).empty() &&
          isTemporaryStructCopySource(expr.args().front(), localsIn)) ||
         (isSimpleCallName(expr.args().front(), "wait") && expr.args().front().args().size() == 1 &&
          expr.args().front().args().front().kind() == Expr::Kind::Name &&
          !inferStructExprPath(expr.args().front(), localsIn).empty()))) {
      const Expr &receiver = expr.args().front();
      Expr hiddenBinding;
      hiddenBinding.setKind(Expr::Kind::Call);
      hiddenBinding.isBinding = true;
      hiddenBinding.setName("__temporary_receiver_" + std::to_string(allocTempLocal()));
      hiddenBinding.setNamespacePrefix(receiver.namespacePrefix());
      hiddenBinding.sourceLine = receiver.sourceLine;
      hiddenBinding.sourceColumn = receiver.sourceColumn;
      hiddenBinding.mutableArgs().push_back(receiver);
      Expr methodExpr = expr;
      Expr &receiverName = methodExpr.mutableArgs().front();
      receiverName = Expr{};
      receiverName.setKind(Expr::Kind::Name);
      receiverName.setName(hiddenBinding.name());
      receiverName.setNamespacePrefix(receiver.namespacePrefix());
      const size_t scopeDepth = fileScopeStack.size() - 1;
      const size_t entriesBefore = fileScopeStack[scopeDepth].size();
      LocalMap readLocals = localsIn;
      if (!emitStatement(hiddenBinding, readLocals)) {
        return false;
      }
      for (size_t entry = entriesBefore; entry < fileScopeStack[scopeDepth].size(); ++entry) {
        if (fileScopeStack[scopeDepth][entry] < 0) {
          setupStage.statementTemporaryDrops.push_back(fileScopeStack[scopeDepth][entry]);
        }
      }
      return emitExpr(methodExpr, readLocals);
    }
    // A method call on a field of a call result (`make().text.view()`): the view is a loan on the field, which is
    // a place inside the temporary, so the temporary becomes a hidden local that lives to the end of the
    // statement and is destroyed there, after the view was read (docs/spec/value-lifecycle.md, Ownership).
    if (expr.kind() == Expr::Kind::Call && expr.isMethodCall && !expr.isBinding &&
        !expr.isFieldAccess && !expr.args().empty() && expr.args().front().isFieldAccess &&
        !fileScopeStack.empty() && setupStage.statementNesting > 0) {
      const Expr *base = &expr.args().front();
      while (base->isFieldAccess && base->args().size() == 1) {
        base = &base->args().front();
      }
      if (base->kind() == Expr::Kind::Call && !base->isFieldAccess && !base->isBinding &&
          !ownedTemporaryStructPath(*base, localsIn).empty() &&
          isTemporaryStructCopySource(*base, localsIn)) {
        Expr hiddenBinding;
        hiddenBinding.setKind(Expr::Kind::Call);
        hiddenBinding.isBinding = true;
        hiddenBinding.setName("__temporary_receiver_" + std::to_string(allocTempLocal()));
        hiddenBinding.setNamespacePrefix(base->namespacePrefix());
        hiddenBinding.sourceLine = base->sourceLine;
        hiddenBinding.sourceColumn = base->sourceColumn;
        hiddenBinding.mutableArgs().push_back(*base);
        Expr methodExpr = expr;
        Expr *rewrite = &methodExpr.mutableArgs().front();
        while (rewrite->isFieldAccess && rewrite->args().size() == 1 &&
               rewrite->args().front().isFieldAccess) {
          rewrite = &rewrite->mutableArgs().front();
        }
        Expr &receiverName = rewrite->mutableArgs().front();
        receiverName = Expr{};
        receiverName.setKind(Expr::Kind::Name);
        receiverName.setName(hiddenBinding.name());
        receiverName.setNamespacePrefix(base->namespacePrefix());
        const size_t scopeDepth = fileScopeStack.size() - 1;
        const size_t entriesBefore = fileScopeStack[scopeDepth].size();
        LocalMap readLocals = localsIn;
        if (!emitStatement(hiddenBinding, readLocals)) {
          return false;
        }
        for (size_t entry = entriesBefore; entry < fileScopeStack[scopeDepth].size(); ++entry) {
          if (fileScopeStack[scopeDepth][entry] < 0) {
            setupStage.statementTemporaryDrops.push_back(fileScopeStack[scopeDepth][entry]);
          }
        }
        return emitExpr(methodExpr, readLocals);
      }
    }
    const auto matchesGeneratedSpecializedType =
        [&](std::string_view path, std::string_view collectionName,
            std::string_view typeName) {
          const std::string typePath =
              experimentalCollectionTypePath(collectionName, typeName);
          return path.rfind(typePath + "__", 0) == 0;
        };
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
        auto appendSemanticProductTypeTextCandidate =
            [&](std::vector<std::string> &candidateTypeTexts,
                const std::string &typeText,
                SymbolId typeTextId) {
          const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
          if (semanticTargets.semanticProgram != nullptr &&
              typeTextId != InvalidSymbolId) {
            std::string resolvedTypeText = std::string(
                semanticProgramResolveCallTargetString(
                    *semanticTargets.semanticProgram, typeTextId));
            if (!resolvedTypeText.empty()) {
              candidateTypeTexts.push_back(trimTemplateTypeText(resolvedTypeText));
              return;
            }
          }
          const std::string fallbackTypeText = trimTemplateTypeText(typeText);
          if (!fallbackTypeText.empty()) {
            candidateTypeTexts.push_back(fallbackTypeText);
          }
        };
        if (expr.isFieldAccess) {
          if (expr.args().size() != 1) {
            error = "field access requires a receiver";
            return false;
          }
          const Expr &receiver = expr.args().front();
          if (receiver.kind() == Expr::Kind::Name &&
              localsIn.find(receiver.name()) == localsIn.end()) {
            std::string receiverStructPath;
            if (resolveStructTypeName(
                    receiver.name(), receiver.namespacePrefix(), receiverStructPath)) {
              auto defIt = defMap.find(receiverStructPath);
              if (defIt == defMap.end() || defIt->second == nullptr) {
                error = "field access requires struct receiver";
                return false;
              }
              auto isStaticField = [](const Expr &stmt) {
                for (const auto &transform : stmt.transforms()) {
                  if (transform.name == "static") {
                    return true;
                  }
                }
                return false;
              };
              for (const auto &stmt : defIt->second->statements) {
                if (!stmt.isBinding || !isStaticField(stmt) || stmt.name() != expr.name()) {
                  continue;
                }
                if (stmt.args().empty()) {
                  error =
                      "static field missing initializer: " + receiverStructPath + "/" + expr.name();
                  return false;
                }
                return emitExpr(stmt.args().front(), localsIn);
              }
              error = "unknown struct field: " + expr.name();
              return false;
            }
          }
          // A scalar field read from a temporary receiver (a call result nobody binds) destroys
          // the receiver once the field value is loaded (docs/spec/value-lifecycle.md).
          if (const std::string receiverStruct = ownedTemporaryStructPath(receiver, localsIn);
              !receiverStruct.empty() && inferStructExprPath(expr, localsIn).empty()) {
            if (!emitExpr(receiver, localsIn)) {
              return false;
            }
            const int32_t receiverPtrLocal = allocTempLocal();
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(receiverPtrLocal)});
            LocalInfo receiverInfo;
            receiverInfo.kind = LocalInfo::Kind::Value;
            receiverInfo.valueKind = LocalInfo::ValueKind::Int64;
            receiverInfo.structTypeName = receiverStruct;
            receiverInfo.index = receiverPtrLocal;
            LocalMap fieldLocals = localsIn;
            Expr fieldExpr = expr;
            Expr &receiverName = fieldExpr.mutableArgs().front();
            receiverName = Expr{};
            receiverName.setKind(Expr::Kind::Name);
            receiverName.setName("__temporary_receiver_" + std::to_string(receiverPtrLocal));
            receiverName.setNamespacePrefix(receiver.namespacePrefix());
            fieldLocals.emplace(receiverName.mutableName(), receiverInfo);
            if (!emitExpr(fieldExpr, fieldLocals)) {
              return false;
            }
            const int32_t fieldValueLocal = allocTempLocal();
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(fieldValueLocal)});
            if (!ir_lowerer::emitStructDestroyHelpersFromPtr(
                    receiverPtrLocal,
                    receiverStruct,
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
                    error)) {
              return false;
            }
            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(fieldValueLocal)});
            return true;
          }
          // A struct or `String` field of such a temporary stays a place inside it that the reader copies, so
          // the receiver becomes a hidden local that lives to the end of the statement and is destroyed there.
          if (!fileScopeStack.empty() && setupStage.statementNesting > 0 &&
              !ownedTemporaryStructPath(receiver, localsIn).empty()) {
            Expr hiddenBinding;
            hiddenBinding.setKind(Expr::Kind::Call);
            hiddenBinding.isBinding = true;
            hiddenBinding.setName("__temporary_receiver_" + std::to_string(allocTempLocal()));
            hiddenBinding.setNamespacePrefix(receiver.namespacePrefix());
            hiddenBinding.sourceLine = receiver.sourceLine;
            hiddenBinding.sourceColumn = receiver.sourceColumn;
            hiddenBinding.mutableArgs().push_back(receiver);
            Expr fieldExpr = expr;
            Expr &receiverName = fieldExpr.mutableArgs().front();
            receiverName = Expr{};
            receiverName.setKind(Expr::Kind::Name);
            receiverName.setName(hiddenBinding.name());
            receiverName.setNamespacePrefix(receiver.namespacePrefix());
            const size_t scopeDepth = fileScopeStack.size() - 1;
            const size_t entriesBefore = fileScopeStack[scopeDepth].size();
            LocalMap readLocals = localsIn;
            if (!emitStatement(hiddenBinding, readLocals)) {
              return false;
            }
            for (size_t entry = entriesBefore; entry < fileScopeStack[scopeDepth].size(); ++entry) {
              if (fileScopeStack[scopeDepth][entry] < 0) {
                setupStage.statementTemporaryDrops.push_back(fileScopeStack[scopeDepth][entry]);
              }
            }
            return emitExpr(fieldExpr, readLocals);
          }
          auto describeFieldReceiver = [&](const Expr &receiverExpr) {
            if (receiverExpr.kind() == Expr::Kind::Name && !receiverExpr.name().empty()) {
              return function.name + " -> " + receiverExpr.name() + "." + expr.name();
            }
            if (!receiverExpr.name().empty()) {
              return function.name + " -> " + receiverExpr.name() + "." + expr.name();
            }
            return function.name + " -> <expr>." + expr.name();
          };
          auto resolveSemanticProductFieldReceiverStructPath =
              [&](const Expr &receiverExpr,
                  std::string &structPathOut) -> std::optional<bool> {
            structPathOut.clear();
            const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
            if (!semanticTargets.hasSemanticProduct) {
              return std::nullopt;
            }
            std::vector<std::string> candidateTypeTexts;
            auto findFieldAccessQueryFact = [&]() -> const SemanticProgramQueryFact * {
              if (expr.semanticNodeId != 0) {
                if (const SemanticProgramQueryFact *fieldQueryFact =
                        findSemanticProductQueryFact(semanticTargets, expr);
                    fieldQueryFact != nullptr) {
                  return fieldQueryFact;
                }
              }
              if (semanticTargets.semanticProgram == nullptr ||
                  expr.sourceLine <= 0 || expr.sourceColumn <= 0) {
                return nullptr;
              }
              const SemanticProgramQueryFact *fallbackQueryFact = nullptr;
              for (const SemanticProgramQueryFact &candidate :
                   semanticTargets.semanticProgram->queryFacts) {
                if (candidate.callName != expr.name() || candidate.sourceLine != expr.sourceLine ||
                    candidate.sourceColumn != expr.sourceColumn ||
                    (candidate.receiverBindingTypeText.empty() &&
                     candidate.receiverBindingTypeTextId == InvalidSymbolId)) {
                  continue;
                }
                if (candidate.scopePath == function.name) {
                  return &candidate;
                }
                if (fallbackQueryFact == nullptr) {
                  fallbackQueryFact = &candidate;
                }
              }
              return fallbackQueryFact;
            };
            if (receiverExpr.semanticNodeId != 0) {
              if (const SemanticProgramBindingFact *bindingFact =
                      findSemanticProductBindingFact(semanticTargets, receiverExpr);
                  bindingFact != nullptr) {
                appendSemanticProductTypeTextCandidate(
                    candidateTypeTexts,
                    bindingFact->bindingTypeText,
                    bindingFact->bindingTypeTextId);
              }
              if (const SemanticProgramQueryFact *queryFact =
                      findSemanticProductQueryFact(semanticTargets, receiverExpr);
                  queryFact != nullptr) {
                appendSemanticProductTypeTextCandidate(
                    candidateTypeTexts,
                    queryFact->bindingTypeText,
                    queryFact->bindingTypeTextId);
                appendSemanticProductTypeTextCandidate(
                    candidateTypeTexts,
                    queryFact->queryTypeText,
                    queryFact->queryTypeTextId);
              }
            }
            if (const SemanticProgramQueryFact *fieldQueryFact =
                    findFieldAccessQueryFact();
                fieldQueryFact != nullptr) {
              appendSemanticProductTypeTextCandidate(
                  candidateTypeTexts,
                  fieldQueryFact->receiverBindingTypeText,
                  fieldQueryFact->receiverBindingTypeTextId);
            }
            if (candidateTypeTexts.empty()) {
              return std::nullopt;
            }
            for (const std::string &typeText : candidateTypeTexts) {
              std::string normalizedTypeText = trimTemplateTypeText(typeText);
              if (normalizedTypeText.empty()) {
                continue;
              }
              std::string wrapperBase;
              std::string wrapperArgs;
              if (splitTemplateTypeName(normalizedTypeText, wrapperBase, wrapperArgs) &&
                  (normalizeCollectionBindingTypeName(trimTemplateTypeText(wrapperBase)) ==
                       "Reference" ||
                   normalizeCollectionBindingTypeName(trimTemplateTypeText(wrapperBase)) ==
                       "Pointer")) {
                std::vector<std::string> wrappedArgs;
                if (splitTemplateArgs(wrapperArgs, wrappedArgs) && wrappedArgs.size() == 1) {
                  normalizedTypeText = trimTemplateTypeText(wrappedArgs.front());
                }
              }
              std::string candidateStructPath;
              // A rewritten receiver (`this.items[i]` as a call of the vector's specialized `at` helper) may have lost
              // its namespace; the collection it indexes still has it, so a bare element type in a namespaced struct
              // (`vector<Item>` inside /lib/Holder) resolves there.
              const std::string collectionNamespace =
                  receiverExpr.kind() == Expr::Kind::Call && !receiverExpr.args().empty()
                      ? receiverExpr.args().front().namespacePrefix()
                      : std::string();
              if (resolveStructTypeName(
                      normalizedTypeText, receiverExpr.namespacePrefix(), candidateStructPath) ||
                  resolveStructTypeName(normalizedTypeText, function.name, candidateStructPath) ||
                  (!collectionNamespace.empty() && resolveStructTypeName(normalizedTypeText,
                                                                         collectionNamespace,
                                                                         candidateStructPath))) {
                structPathOut = std::move(candidateStructPath);
                return true;
              }
              if (valueKindFromTypeName(normalizedTypeText) !=
                  LocalInfo::ValueKind::Unknown) {
                return true;
              }
            }
            error = "stale semantic-product field receiver metadata: " +
                    describeFieldReceiver(receiverExpr);
            return false;
          };
          std::string structPath;
          const std::optional<bool> resolvedFieldReceiverBySemanticProduct =
              resolveSemanticProductFieldReceiverStructPath(receiver, structPath);
          if (resolvedFieldReceiverBySemanticProduct.has_value() &&
              !*resolvedFieldReceiverBySemanticProduct) {
            return false;
          }
          if (!resolvedFieldReceiverBySemanticProduct.has_value()) {
            structPath = inferStructExprPath(receiver, localsIn);
          }
          if (structPath.empty()) {
            error = "field access requires struct receiver";
            return false;
          }
          StructSlotFieldInfo fieldInfo;
          if (!resolveStructFieldSlot(structPath, expr.name(), fieldInfo)) {
            error = "unknown struct field: " + expr.name();
            return false;
          }
          const auto receiverLocalIt =
              receiver.kind() == Expr::Kind::Name ? localsIn.find(receiver.name()) : localsIn.end();
          const bool isRawBuiltinSoaStorageFieldAccess =
              receiver.kind() == Expr::Kind::Name && receiverLocalIt != localsIn.end() &&
              receiverLocalIt->second.usesBuiltinCollectionLayout &&
              receiverLocalIt->second.isSoaVector && expr.name() == "storage" &&
              receiverLocalIt->second.structTypeName.rfind(
                  collection_paths::memberPath(collection_paths::kSoaFolder,
                                               collection_paths::kSoaVectorTypeName),
                  0) != 0 &&
              fieldInfo.structPath.rfind(collection_paths::specializedTypePrefix(
                                             collection_paths::kInternalSoaStorageFolder,
                                             collection_paths::kSoaColumnTypeName),
                                         0) == 0;
          if (isRawBuiltinSoaStorageFieldAccess) {
            StructSlotLayoutInfo storageLayout;
            if (!resolveStructSlotLayout(fieldInfo.structPath, storageLayout)) {
              return false;
            }
            if (storageLayout.totalSlots < 5) {
              error = "internal error: builtin soa" "_vector storage bridge requires SoaColumn layout";
              return false;
            }

            const int32_t baseLocal = nextLocal;
            nextLocal += storageLayout.totalSlots;
            const int32_t receiverPtrLocal = allocTempLocal();
            if (!emitExpr(receiver, localsIn)) {
              return false;
            }
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(receiverPtrLocal)});

            function.instructions.push_back(
                {IrOpcode::PushI32,
                 static_cast<uint64_t>(static_cast<int32_t>(storageLayout.totalSlots - 1))});
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});

            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(receiverPtrLocal)});
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1)});

            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(receiverPtrLocal)});
            function.instructions.push_back(
                {IrOpcode::PushI64, static_cast<uint64_t>(IrSlotBytes)});
            function.instructions.push_back({IrOpcode::AddI64, 0});
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 2)});

            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(receiverPtrLocal)});
            function.instructions.push_back(
                {IrOpcode::PushI64, static_cast<uint64_t>(2 * IrSlotBytes)});
            function.instructions.push_back({IrOpcode::AddI64, 0});
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 3)});

            function.instructions.push_back({IrOpcode::PushI32, 0});
            function.instructions.push_back(
                {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 4)});
            function.instructions.push_back(
                {IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
            return true;
          }
          if (!emitExpr(receiver, localsIn)) {
            return false;
          }
          const int32_t ptrLocal = allocTempLocal();
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
          function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal)});
          const uint64_t offsetBytes = static_cast<uint64_t>(fieldInfo.slotOffset) * IrSlotBytes;
          function.instructions.push_back({IrOpcode::PushI64, offsetBytes});
          function.instructions.push_back({IrOpcode::AddI64, 0});
          if (fieldInfo.structPath.empty()) {
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
          }
          return true;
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
