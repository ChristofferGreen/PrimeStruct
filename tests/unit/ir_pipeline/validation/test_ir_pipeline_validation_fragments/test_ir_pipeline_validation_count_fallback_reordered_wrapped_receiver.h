  primec::Expr tempReceiver;
  tempReceiver.kind = primec::Expr::Kind::Call;
  tempReceiver.name = "wrapItems";

  primec::Expr reorderedPushCall;
  reorderedPushCall.kind = primec::Expr::Kind::Call;
  reorderedPushCall.name = "push";
  reorderedPushCall.args = {indexArg, targetArg};
  int reorderedPushResolveCalls = 0;
  int reorderedPushEmitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            reorderedPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::Expr &methodExpr) -> primec::ir_lowerer::HirDefinitionPtr {
              ++reorderedPushResolveCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              if (!methodExpr.args.empty() && methodExpr.args.front().kind == primec::Expr::Kind::Name &&
                  methodExpr.args.front().name == "items") {
                return &callee;
              }
              return nullptr;
            },
            [&](const primec::Expr &methodExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++reorderedPushEmitCalls;
              CHECK(methodExpr.isMethodCall);
              REQUIRE_FALSE(methodExpr.args.empty());
              CHECK(methodExpr.args.front().kind == primec::Expr::Kind::Name);
              CHECK(methodExpr.args.front().name == "items");
              CHECK(resolvedCallee.fullPath == "/pkg/items/count");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(reorderedPushResolveCalls == 2);
  CHECK(reorderedPushEmitCalls == 1);

  primec::Expr aliasPushCall = reorderedPushCall;
  aliasPushCall.name = "/vector/push";
  int aliasPushResolveCalls = 0;
  int aliasPushEmitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            aliasPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::Expr &methodExpr) -> primec::ir_lowerer::HirDefinitionPtr {
              ++aliasPushResolveCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              if (!methodExpr.args.empty() && methodExpr.args.front().kind == primec::Expr::Kind::Name &&
                  methodExpr.args.front().name == "items") {
                return &callee;
              }
              return nullptr;
            },
            [&](const primec::Expr &methodExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++aliasPushEmitCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              REQUIRE_FALSE(methodExpr.args.empty());
              CHECK(methodExpr.args.front().kind == primec::Expr::Kind::Name);
              CHECK(methodExpr.args.front().name == "items");
              CHECK(resolvedCallee.fullPath == "/pkg/items/count");
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error.empty());
  CHECK(aliasPushResolveCalls == 0);
  CHECK(aliasPushEmitCalls == 0);

  primec::Expr canonicalPushCall = reorderedPushCall;
  canonicalPushCall.name = "/std/collections/vector/push";
  int canonicalPushResolveCalls = 0;
  int canonicalPushEmitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            canonicalPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::Expr &methodExpr) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalPushResolveCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              if (!methodExpr.args.empty() && methodExpr.args.front().kind == primec::Expr::Kind::Name &&
                  methodExpr.args.front().name == "items") {
                return &callee;
              }
              return nullptr;
            },
            [&](const primec::Expr &methodExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++canonicalPushEmitCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              REQUIRE_FALSE(methodExpr.args.empty());
              CHECK(methodExpr.args.front().kind == primec::Expr::Kind::Name);
              CHECK(methodExpr.args.front().name == "items");
              CHECK(resolvedCallee.fullPath == "/pkg/items/count");
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error.empty());
  CHECK(canonicalPushResolveCalls == 0);
  CHECK(canonicalPushEmitCalls == 0);

  primec::Expr canonicalClearCall;
  canonicalClearCall.kind = primec::Expr::Kind::Call;
  canonicalClearCall.name = "/std/collections/vector/clear";
  canonicalClearCall.args = {targetArg};
  int canonicalClearResolveCalls = 0;
  int canonicalClearEmitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            canonicalClearCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::Expr &methodExpr) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalClearResolveCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "clear");
              return &callee;
            },
            [&](const primec::Expr &methodExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++canonicalClearEmitCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "clear");
              CHECK(resolvedCallee.fullPath == "/pkg/items/count");
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error.empty());
  CHECK(canonicalClearResolveCalls == 0);
  CHECK(canonicalClearEmitCalls == 0);

  primec::Expr boolArg;
  boolArg.kind = primec::Expr::Kind::BoolLiteral;
  boolArg.boolValue = true;
  primec::Expr reorderedBoolPushCall = reorderedPushCall;
  reorderedBoolPushCall.args = {boolArg, targetArg};
  int reorderedBoolPushResolveCalls = 0;
  int reorderedBoolPushEmitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            reorderedBoolPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::Expr &methodExpr) -> primec::ir_lowerer::HirDefinitionPtr {
              ++reorderedBoolPushResolveCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              if (!methodExpr.args.empty() && methodExpr.args.front().kind == primec::Expr::Kind::Name &&
                  methodExpr.args.front().name == "items") {
                return &callee;
              }
              return nullptr;
            },
            [&](const primec::Expr &methodExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++reorderedBoolPushEmitCalls;
              CHECK(methodExpr.isMethodCall);
              REQUIRE_FALSE(methodExpr.args.empty());
              CHECK(methodExpr.args.front().kind == primec::Expr::Kind::Name);
              CHECK(methodExpr.args.front().name == "items");
              CHECK(resolvedCallee.fullPath == "/pkg/items/count");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(reorderedBoolPushResolveCalls == 2);
  CHECK(reorderedBoolPushEmitCalls == 1);

  primec::Expr namedPushCall = reorderedPushCall;
  primec::Expr namedPushValueArg;
  namedPushValueArg.kind = primec::Expr::Kind::StringLiteral;
  namedPushValueArg.stringValue = "\"payload\"raw_utf8";
  namedPushCall.args = {namedPushValueArg, targetArg};
  namedPushCall.argNames = {std::string("value"), std::string("values")};
  int namedPushResolveCalls = 0;
  int namedPushEmitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            namedPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::Expr &methodExpr) -> primec::ir_lowerer::HirDefinitionPtr {
              ++namedPushResolveCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              if (!methodExpr.args.empty() && methodExpr.args.front().kind == primec::Expr::Kind::Name &&
                  methodExpr.args.front().name == "items") {
                return &callee;
              }
              return nullptr;
            },
            [&](const primec::Expr &methodExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++namedPushEmitCalls;
              CHECK(methodExpr.isMethodCall);
              REQUIRE_FALSE(methodExpr.args.empty());
              CHECK(methodExpr.args.front().kind == primec::Expr::Kind::Name);
              CHECK(methodExpr.args.front().name == "items");
              CHECK(resolvedCallee.fullPath == "/pkg/items/count");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(namedPushResolveCalls == 1);
  CHECK(namedPushEmitCalls == 1);

  primec::Expr tempFirstPushCall = reorderedPushCall;
  tempFirstPushCall.args = {tempReceiver, targetArg};
  int tempFirstPushResolveCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            tempFirstPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::Expr &methodExpr) -> primec::ir_lowerer::HirDefinitionPtr {
              ++tempFirstPushResolveCalls;
              CHECK(methodExpr.isMethodCall);
              CHECK(methodExpr.name == "push");
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              CHECK(false);
              return false;
            },
            error) == Result::NoCallee);
  CHECK(error.empty());
  CHECK(tempFirstPushResolveCalls == 1);

  int builtinLikeResolveCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++builtinLikeResolveCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              CHECK(false);
              return false;
            },
            error) == Result::NoCallee);
  CHECK(builtinLikeResolveCalls == 1);

  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              CHECK(false);
              return false;
            },
            error) == Result::NoCallee);

  error = "preserve";
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            capacityCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              CHECK(false);
              return false;
            },
            error) == Result::NoCallee);
  CHECK(error == "preserve");

  primec::Expr bodyArgExpr;
  bodyArgExpr.kind = primec::Expr::Kind::Literal;
  bodyArgExpr.intWidth = 32;
  bodyArgExpr.literalValue = 1;
  primec::Expr countWithBodyArgs = countCall;
  countWithBodyArgs.hasBodyArguments = true;
  countWithBodyArgs.bodyArguments.push_back(bodyArgExpr);
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            countWithBodyArgs,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              CHECK(false);
              return false;
            },
            error) == Result::Error);
  CHECK(error == "native backend does not support block arguments on calls");

  error.clear();
  CHECK(primec::ir_lowerer::tryEmitNonMethodCountFallback(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              error = "emit failed";
              return false;
            },
            error) == Result::Error);
  CHECK(error == "emit failed");
