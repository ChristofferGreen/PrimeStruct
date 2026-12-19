#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer call helpers dispatch inline call with count fallbacks") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition callee;
  callee.fullPath = "/pkg/helper";

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("count");
  primec::Expr countArg;
  countArg.setKind(primec::Expr::Kind::Name);
  countArg.setName("items");
  countCall.mutableArgs().push_back(countArg);

  std::string error;

  int firstResolveMethodCalls = 0;
  int firstResolveDefinitionCalls = 0;
  int firstEmitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++firstResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++firstResolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++firstEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(firstResolveMethodCalls == 1);
  CHECK(firstResolveDefinitionCalls == 1);
  CHECK(firstEmitCalls == 1);

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("helper");
  methodCall.isMethodCall = true;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            methodCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              CHECK(false);
              return false;
            },
            error) == Result::Error);

  primec::Expr methodCountCall;
  methodCountCall.setKind(primec::Expr::Kind::Call);
  methodCountCall.setName("count");
  methodCountCall.isMethodCall = true;
  methodCountCall.mutableArgs().push_back(countArg);
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            methodCountCall,
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) { return false; },
            error) == Result::NotHandled);
  CHECK(error.empty());

  primec::Expr indexArg;
  indexArg.setKind(primec::Expr::Kind::Literal);
  indexArg.intWidth = 32;
  indexArg.setLiteralValue(1);
  primec::Expr methodAccessCall;
  methodAccessCall.setKind(primec::Expr::Kind::Call);
  methodAccessCall.setName("at");
  methodAccessCall.isMethodCall = true;
  methodAccessCall.mutableArgs() = {countArg, indexArg};
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            methodAccessCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) { return false; },
            error) == Result::Error);
  CHECK(error == "stale");

  primec::Expr directCall;
  directCall.setKind(primec::Expr::Kind::Call);
  directCall.setName("helper");
  int directEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            directCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++directEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(directEmitCalls == 1);

  primec::Expr canonicalMapCountCall = countCall;
  canonicalMapCountCall.setName("/std/collections/map/count");
  int canonicalMapCountResolveMethodCalls = 0;
  int canonicalMapCountResolveDefinitionCalls = 0;
  int canonicalMapCountEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            canonicalMapCountCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalMapCountResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalMapCountResolveDefinitionCalls;
              CHECK(callExpr.name() == "/std/collections/map/count");
              CHECK_FALSE(callExpr.isMethodCall);
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++canonicalMapCountEmitCalls;
              CHECK(callExpr.name() == "/std/collections/map/count");
              CHECK_FALSE(callExpr.isMethodCall);
              return true;
            },
            error) == Result::Emitted);
  CHECK(canonicalMapCountResolveMethodCalls == 0);
  CHECK(canonicalMapCountResolveDefinitionCalls == 1);
  CHECK(canonicalMapCountEmitCalls == 1);

  primec::Expr explicitVectorCountCall = countCall;
  explicitVectorCountCall.setName("/vector/count");
  int explicitVectorCountResolveMethodCalls = 0;
  int explicitVectorCountResolveDefinitionCalls = 0;
  int explicitVectorCountEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            explicitVectorCountCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++explicitVectorCountResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++explicitVectorCountResolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++explicitVectorCountEmitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(explicitVectorCountResolveMethodCalls == 0);
  CHECK(explicitVectorCountResolveDefinitionCalls == 2);
  CHECK(explicitVectorCountEmitCalls == 0);

  primec::Definition vectorAccessDef;
  vectorAccessDef.fullPath = "/std/collections/vector/at";
  primec::Expr explicitVectorAtCall = methodAccessCall;
  explicitVectorAtCall.isMethodCall = false;
  explicitVectorAtCall.setName("/std/collections/vector/at");
  int explicitVectorAtResolveMethodCalls = 0;
  int explicitVectorAtResolveDefinitionCalls = 0;
  int explicitVectorAtEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            explicitVectorAtCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++explicitVectorAtResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              ++explicitVectorAtResolveDefinitionCalls;
              CHECK(callExpr.name() == "/std/collections/vector/at");
              CHECK_FALSE(callExpr.isMethodCall);
              return &vectorAccessDef;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++explicitVectorAtEmitCalls;
              CHECK(callExpr.name() == "/std/collections/vector/at");
              CHECK_FALSE(callExpr.isMethodCall);
              CHECK(resolvedCallee.fullPath == "/std/collections/vector/at");
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error.empty());
  CHECK(explicitVectorAtResolveMethodCalls == 0);
  CHECK(explicitVectorAtResolveDefinitionCalls == 1);
  CHECK(explicitVectorAtEmitCalls == 0);

  primec::Definition arrayCountDef;
  arrayCountDef.fullPath = "/array/count";
  int arrayCountResolveMethodCalls = 0;
  int arrayCountResolveDefinitionCalls = 0;
  int arrayCountEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++arrayCountResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++arrayCountResolveDefinitionCalls;
              return &arrayCountDef;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++arrayCountEmitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(arrayCountResolveMethodCalls == 0);
  CHECK(arrayCountResolveDefinitionCalls == 1);
  CHECK(arrayCountEmitCalls == 0);

  int arrayCountFallbackResolveMethodCalls = 0;
  int arrayCountFallbackResolveDefinitionCalls = 0;
  int arrayCountFallbackEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++arrayCountFallbackResolveMethodCalls;
              return &arrayCountDef;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++arrayCountFallbackResolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++arrayCountFallbackEmitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(arrayCountFallbackResolveMethodCalls == 2);
  CHECK(arrayCountFallbackResolveDefinitionCalls == 2);
  CHECK(arrayCountFallbackEmitCalls == 0);

  primec::Definition stringCountDef;
  stringCountDef.fullPath = "/string/count";
  int stringCountResolveMethodCalls = 0;
  int stringCountResolveDefinitionCalls = 0;
  int stringCountEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++stringCountResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++stringCountResolveDefinitionCalls;
              return &stringCountDef;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++stringCountEmitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(stringCountResolveMethodCalls == 0);
  CHECK(stringCountResolveDefinitionCalls == 1);
  CHECK(stringCountEmitCalls == 0);

  int stringCountFallbackResolveMethodCalls = 0;
  int stringCountFallbackResolveDefinitionCalls = 0;
  int stringCountFallbackEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++stringCountFallbackResolveMethodCalls;
              return &stringCountDef;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++stringCountFallbackResolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++stringCountFallbackEmitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(stringCountFallbackResolveMethodCalls == 2);
  CHECK(stringCountFallbackResolveDefinitionCalls == 2);
  CHECK(stringCountFallbackEmitCalls == 0);

  primec::Expr canonicalPushCall = countCall;
  canonicalPushCall.setName("/std/collections/vector/push");
  canonicalPushCall.mutableArgs().push_back(indexArg);
  int canonicalPushResolveMethodCalls = 0;
  int canonicalPushResolveDefinitionCalls = 0;
  int canonicalPushEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            canonicalPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalPushResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalPushResolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++canonicalPushEmitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(canonicalPushResolveMethodCalls == 0);
  CHECK(canonicalPushResolveDefinitionCalls == 2);
  CHECK(canonicalPushEmitCalls == 0);

  primec::Definition vectorPushDef;
  vectorPushDef.fullPath = "/std/collections/vector/push";
  int canonicalPushDirectResolveMethodCalls = 0;
  int canonicalPushDirectResolveDefinitionCalls = 0;
  int canonicalPushDirectEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            canonicalPushCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalPushDirectResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalPushDirectResolveDefinitionCalls;
              CHECK(callExpr.name() == "/std/collections/vector/push");
              CHECK_FALSE(callExpr.isMethodCall);
              return &vectorPushDef;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++canonicalPushDirectEmitCalls;
              CHECK(callExpr.name() == "/std/collections/vector/push");
              CHECK_FALSE(callExpr.isMethodCall);
              CHECK(resolvedCallee.fullPath == "/std/collections/vector/push");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(canonicalPushDirectResolveMethodCalls == 0);
  CHECK(canonicalPushDirectResolveDefinitionCalls == 1);
  CHECK(canonicalPushDirectEmitCalls == 1);

  primec::Expr experimentalMapCountCall = countCall;
  experimentalMapCountCall.setName("/std/collections/experimental_map/mapCount");
  int experimentalMapCountResolveMethodCalls = 0;
  int experimentalMapCountResolveDefinitionCalls = 0;
  int experimentalMapCountEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            experimentalMapCountCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++experimentalMapCountResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++experimentalMapCountResolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++experimentalMapCountEmitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(experimentalMapCountResolveMethodCalls == 0);
  CHECK(experimentalMapCountResolveDefinitionCalls == 2);
  CHECK(experimentalMapCountEmitCalls == 0);

  int secondResolveMethodCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            countCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++secondResolveMethodCalls;
              return secondResolveMethodCalls == 1 ? nullptr : &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) { return true; },
            error) == Result::Emitted);
  CHECK(secondResolveMethodCalls == 2);

  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            directCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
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

  primec::Expr plainCall;
  plainCall.setKind(primec::Expr::Kind::Call);
  plainCall.setName("plain");
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            plainCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
}

TEST_CASE("ir lowerer call helpers preserve canonical map helper method return chains") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  auto isMapReceiver = [](const primec::ir_lowerer::HirExprView &expr) {
    return expr.kind() == primec::Expr::Kind::Name && expr.name() == "values";
  };
  auto makeReturnTransform = [](const std::string &typeText) {
    primec::Transform transform;
    transform.name = "return";
    transform.templateArgs = {typeText};
    return transform;
  };
  auto makeMapHelper = [&](const std::string &path, const std::string &returnType) {
    primec::Definition def;
    def.fullPath = path;
    const size_t slash = path.find_last_of('/');
    if (slash != std::string::npos && slash > 0) {
      def.namespacePrefix = path.substr(0, slash);
    }
    def.transforms.push_back(makeReturnTransform(returnType));
    return def;
  };

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(1);

  primec::Expr containsCall;
  containsCall.setKind(primec::Expr::Kind::Call);
  containsCall.setName("contains");
  containsCall.isMethodCall = true;
  containsCall.mutableArgs() = {valuesName, keyLiteral};

  const primec::Definition markerContains =
      makeMapHelper("/std/collections/map/contains", "Marker");
  int markerContainsResolveCalls = 0;
  int markerContainsEmitCalls = 0;
  std::string error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            containsCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            isMapReceiver,
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++markerContainsResolveCalls;
              return &markerContains;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++markerContainsEmitCalls;
              CHECK(callExpr.name() == "contains");
              CHECK(callExpr.isMethodCall);
              CHECK(resolvedCallee.fullPath == "/std/collections/map/contains");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(markerContainsResolveCalls == 1);
  CHECK(markerContainsEmitCalls == 1);

  const primec::Definition builtinContains =
      makeMapHelper("/std/collections/map/contains", "bool");
  int builtinContainsEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            containsCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            isMapReceiver,
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &builtinContains;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++builtinContainsEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(builtinContainsEmitCalls == 1);

  primec::Expr tryAtCall;
  tryAtCall.setKind(primec::Expr::Kind::Call);
  tryAtCall.setName("tryAt");
  tryAtCall.isMethodCall = true;
  tryAtCall.mutableArgs() = {valuesName, keyLiteral};

  const primec::Definition markerTryAt =
      makeMapHelper("/std/collections/map/tryAt", "Marker");
  int markerTryAtResolveCalls = 0;
  int markerTryAtEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            tryAtCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            isMapReceiver,
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++markerTryAtResolveCalls;
              return &markerTryAt;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++markerTryAtEmitCalls;
              CHECK(callExpr.name() == "tryAt");
              CHECK(callExpr.isMethodCall);
              CHECK(resolvedCallee.fullPath == "/std/collections/map/tryAt");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(markerTryAtResolveCalls == 1);
  CHECK(markerTryAtEmitCalls == 1);

  const primec::Definition builtinTryAt =
      makeMapHelper("/std/collections/map/tryAt", "Result<i32, ContainerError>");
  int builtinTryAtEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            tryAtCall,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            isMapReceiver,
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &builtinTryAt;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++builtinTryAtEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(builtinTryAtEmitCalls == 1);
}

TEST_CASE("ir lowerer call helpers split legacy and canonical map count defs") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  auto makeDirectCall = [](const std::string &name, std::vector<primec::Expr> args) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setName(name);
    callExpr.mutableArgs() = std::move(args);
    return callExpr;
  };
  auto makeNamespacedDirectCall = [](const std::string &namespacePrefix,
                                     const std::string &name,
                                     std::vector<primec::Expr> args) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setNamespacePrefix(namespacePrefix);
    callExpr.setName(name);
    callExpr.mutableArgs() = std::move(args);
    return callExpr;
  };

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(1);

  primec::Definition rootedCount;
  rootedCount.fullPath = "/map/count";

  primec::Definition rootedContains;
  rootedContains.fullPath = "/map/contains";

  primec::Definition rootedTryAt;
  rootedTryAt.fullPath = "/map/tryAt";

  primec::Definition canonicalCount;
  canonicalCount.fullPath = "/std/collections/map/count";

  primec::Definition canonicalContains;
  canonicalContains.fullPath = "/std/collections/map/contains";

  primec::Definition canonicalTryAt;
  canonicalTryAt.fullPath = "/std/collections/map/tryAt";

  auto expectDirectDefWins = [&](primec::Expr callExpr,
                                 const primec::ir_lowerer::HirDefinitionView &expectedCallee) {
    int resolveMethodCalls = 0;
    int resolveDefinitionCalls = 0;
    int emitCalls = 0;
    std::string error = "stale";
    CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
              callExpr,
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
                ++resolveMethodCalls;
                return primec::ir_lowerer::HirDefinitionPtr(expectedCallee);
              },
              [&](const primec::ir_lowerer::HirExprView &candidate)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                ++resolveDefinitionCalls;
                CHECK(candidate.name() == callExpr.mutableName());
                CHECK(candidate.namespacePrefix() == callExpr.mutableNamespacePrefix());
                CHECK_FALSE(candidate.isMethodCall);
                return primec::ir_lowerer::HirDefinitionPtr(expectedCallee);
              },
              [&](const primec::ir_lowerer::HirExprView &emittedExpr,
                  const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
                ++emitCalls;
                CHECK(emittedExpr.name() == callExpr.mutableName());
                CHECK(emittedExpr.namespacePrefix() == callExpr.mutableNamespacePrefix());
                CHECK_FALSE(emittedExpr.isMethodCall);
                CHECK(resolvedCallee.fullPath == expectedCallee.fullPath);
                return true;
              },
              error) == Result::Emitted);
    CHECK(error == "stale");
    CHECK(resolveMethodCalls == 0);
    CHECK(resolveDefinitionCalls == 1);
    CHECK(emitCalls == 1);
  };

  auto expectDirectDefDefers = [&](primec::Expr callExpr,
                                   const primec::ir_lowerer::HirDefinitionView &expectedCallee) {
    int resolveMethodCalls = 0;
    int resolveDefinitionCalls = 0;
    int emitCalls = 0;
    std::string error = "stale";
    CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
              callExpr,
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
                ++resolveMethodCalls;
                return primec::ir_lowerer::HirDefinitionPtr(expectedCallee);
              },
              [&](const primec::ir_lowerer::HirExprView &candidate)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                ++resolveDefinitionCalls;
                CHECK(candidate.name() == callExpr.mutableName());
                CHECK(candidate.namespacePrefix() == callExpr.mutableNamespacePrefix());
                CHECK_FALSE(candidate.isMethodCall);
                return primec::ir_lowerer::HirDefinitionPtr(expectedCallee);
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &) {
                ++emitCalls;
                return true;
              },
              error) == Result::NotHandled);
    CHECK(error == "stale");
    CHECK(resolveMethodCalls == 0);
    CHECK(resolveDefinitionCalls == 1);
    CHECK(emitCalls == 0);
  };

  expectDirectDefWins(makeDirectCall("/map/count", {valuesName}), rootedCount);
  expectDirectDefWins(makeDirectCall("/map/contains", {valuesName, keyLiteral}), rootedContains);
  expectDirectDefWins(makeDirectCall("/map/tryAt", {valuesName, keyLiteral}), rootedTryAt);
  expectDirectDefDefers(
      makeNamespacedDirectCall("/std/collections/map", "count", {valuesName}),
      canonicalCount);
  expectDirectDefWins(
      makeNamespacedDirectCall("/std/collections/map", "contains", {valuesName, keyLiteral}),
      canonicalContains);
  expectDirectDefWins(
      makeNamespacedDirectCall("/std/collections/map", "tryAt", {valuesName, keyLiteral}),
      canonicalTryAt);
}

TEST_CASE("ir lowerer call helpers split legacy and canonical map access defs") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  auto isMapReceiver = [](const primec::ir_lowerer::HirExprView &receiverExpr) {
    return receiverExpr.kind() == primec::Expr::Kind::Name ||
           receiverExpr.kind() == primec::Expr::Kind::Call;
  };

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(1);

  auto expectDirectAccessDef = [&](const std::string &callPath,
                                   const std::string &calleePath,
                                   Result expectedResult,
                                   int expectedEmitCalls) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setName(callPath);
    callExpr.mutableArgs() = {valuesName, keyLiteral};

    primec::Definition callee;
    callee.fullPath = calleePath;

    int resolveMethodCalls = 0;
    int resolveDefinitionCalls = 0;
    int emitCalls = 0;
    std::string error = "stale";
    CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
              callExpr,
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              isMapReceiver,
              [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
                ++resolveMethodCalls;
                return &callee;
              },
              [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
                ++resolveDefinitionCalls;
                return &callee;
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
                ++emitCalls;
                CHECK(resolvedCallee.fullPath == callee.fullPath);
                return true;
              },
              error) == expectedResult);
    CHECK(error == "stale");
    CHECK(resolveMethodCalls == 0);
    CHECK(resolveDefinitionCalls == 1);
    CHECK(emitCalls == expectedEmitCalls);
  };

  expectDirectAccessDef("/map/at", "/map/at", Result::NotHandled, 0);
  expectDirectAccessDef("/map/at_unsafe", "/map/at_unsafe", Result::NotHandled, 0);
  expectDirectAccessDef("/std/collections/map/at", "/std/collections/map/at",
                        Result::NotHandled, 0);
  expectDirectAccessDef("/std/collections/map/at_unsafe",
                        "/std/collections/map/at_unsafe", Result::NotHandled, 0);
}

TEST_CASE("ir lowerer call helpers keep map count and local access same-path defs") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  auto isMapReceiver = [](const primec::ir_lowerer::HirExprView &receiverExpr) {
    return receiverExpr.kind() == primec::Expr::Kind::Name ||
           receiverExpr.kind() == primec::Expr::Kind::Call;
  };

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(1);

  primec::Definition canonicalCount;
  canonicalCount.fullPath = "/std/collections/map/count";
  canonicalCount.transforms.push_back(primec::Transform{.name = "return", .arguments = {"i32"}});

  primec::Expr countMethod;
  countMethod.setKind(primec::Expr::Kind::Call);
  countMethod.setName("count");
  countMethod.isMethodCall = true;
  countMethod.mutableArgs() = {valuesName};

  int countEmitCalls = 0;
  std::string error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            countMethod,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            isMapReceiver,
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &canonicalCount;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++countEmitCalls;
              CHECK(callExpr.name() == "count");
              CHECK(callExpr.isMethodCall);
              CHECK(resolvedCallee.fullPath == "/std/collections/map/count");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(countEmitCalls == 1);

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";
  canonicalAt.transforms.push_back(primec::Transform{.name = "return", .arguments = {"i32"}});

  primec::Expr atMethod;
  atMethod.setKind(primec::Expr::Kind::Call);
  atMethod.setName("at");
  atMethod.isMethodCall = true;
  atMethod.mutableArgs() = {valuesName, keyLiteral};

  int atEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            atMethod,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            isMapReceiver,
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &canonicalAt;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
              ++atEmitCalls;
              CHECK(callExpr.name() == "at");
              CHECK(callExpr.isMethodCall);
              CHECK(resolvedCallee.fullPath == "/std/collections/map/at");
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(atEmitCalls == 1);

  primec::Expr wrapCall;
  wrapCall.setKind(primec::Expr::Kind::Call);
  wrapCall.setName("wrapValues");

  primec::Expr wrapperAtMethod = atMethod;
  wrapperAtMethod.mutableArgs().front() = wrapCall;

  int wrapperAtEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
            wrapperAtMethod,
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) { return false; },
            isMapReceiver,
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &canonicalAt;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &) {
              ++wrapperAtEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(wrapperAtEmitCalls == 1);
}

TEST_CASE("ir lowerer call helpers dispatch bare semantic map sugar inline") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo mapInfo;
  mapInfo.kind = LocalInfo::Kind::Value;
  mapInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  mapInfo.keyValueValueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("values", mapInfo);

  primec::Definition canonicalCount;
  canonicalCount.fullPath = "/std/collections/map/count";
  primec::Definition canonicalContains;
  canonicalContains.fullPath = "/std/collections/map/contains";
  primec::Definition canonicalTryAt;
  canonicalTryAt.fullPath = "/std/collections/map/tryAt";
  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";
  primec::Definition canonicalAtUnsafe;
  canonicalAtUnsafe.fullPath = "/std/collections/map/at_unsafe";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(1);

  auto expectEmitted = [&](primec::Expr callExpr,
                           const primec::ir_lowerer::HirDefinitionView &expectedCallee) {
    int methodProbeCalls = 0;
    int emitCalls = 0;
    std::string error = "stale";
    CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
              callExpr,
              locals,
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
                ++methodProbeCalls;
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &expr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                if (expr.name() == "count") {
                  return &canonicalCount;
                }
                if (expr.name() == "contains") {
                  return &canonicalContains;
                }
                if (expr.name() == "tryAt") {
                  return &canonicalTryAt;
                }
                if (expr.name() == "at") {
                  return &canonicalAt;
                }
                if (expr.name() == "at_unsafe") {
                  return &canonicalAtUnsafe;
                }
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &emittedExpr,
                  const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                  const primec::ir_lowerer::LocalMap &) {
                ++emitCalls;
                CHECK(emittedExpr.name() == callExpr.mutableName());
                CHECK(resolvedCallee.fullPath == expectedCallee.fullPath);
                return true;
              },
              error) == Result::Emitted);
    CHECK(error == "stale");
    CHECK(emitCalls == 1);
    CHECK(methodProbeCalls <= 2);
  };

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("count");
  countCall.semanticNodeId = 101;
  countCall.mutableArgs() = {valuesName};
  expectEmitted(countCall, canonicalCount);

  primec::Expr containsCall;
  containsCall.setKind(primec::Expr::Kind::Call);
  containsCall.setName("contains");
  containsCall.semanticNodeId = 102;
  containsCall.mutableArgs() = {valuesName, keyLiteral};
  expectEmitted(containsCall, canonicalContains);

  primec::Expr tryAtCall = containsCall;
  tryAtCall.setName("tryAt");
  tryAtCall.semanticNodeId = 103;
  expectEmitted(tryAtCall, canonicalTryAt);

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("at");
  atCall.semanticNodeId = 104;
  atCall.mutableArgs() = {valuesName, keyLiteral};
  expectEmitted(atCall, canonicalAt);

  primec::Expr atUnsafeCall = atCall;
  atUnsafeCall.setName("at_unsafe");
  atUnsafeCall.semanticNodeId = 105;
  expectEmitted(atUnsafeCall, canonicalAtUnsafe);
}

TEST_CASE("ir lowerer call helpers gate canonical map helpers with semantic target facts") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::SemanticProgram semanticProgram;
  auto addBindingFact = [&](uint64_t semanticNodeId,
                            const std::string &bindingTypeText) {
    primec::SemanticProgramBindingFact fact;
    fact.semanticNodeId = semanticNodeId;
    fact.bindingTypeText = bindingTypeText;
    fact.bindingTypeTextId =
        primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText);
    const size_t factIndex = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(fact);
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId, factIndex);
  };
  auto addMapFact = [&](uint64_t semanticNodeId,
                        const std::string &keyType,
                        const std::string &valueType) {
    primec::SemanticProgramCollectionSpecialization fact;
    fact.semanticNodeId = semanticNodeId;
    fact.collectionFamily = "map";
    fact.collectionFamilyId =
        primec::semanticProgramInternCallTargetString(semanticProgram, "map");
    fact.keyTypeText = keyType;
    fact.keyTypeTextId =
        primec::semanticProgramInternCallTargetString(semanticProgram, keyType);
    fact.valueTypeText = valueType;
    fact.valueTypeTextId =
        primec::semanticProgramInternCallTargetString(semanticProgram, valueType);
    const size_t factIndex = semanticProgram.collectionSpecializations.size();
    semanticProgram.collectionSpecializations.push_back(fact);
    semanticProgram.publishedRoutingLookups.collectionSpecializationIndicesByExpr
        .insert_or_assign(semanticNodeId, factIndex);
  };
  addBindingFact(7601, "i32");
  addMapFact(7602, "i32", "i32");

  primec::Definition canonicalCount;
  canonicalCount.fullPath = "/std/collections/map/count";

  primec::Expr scalarReceiver;
  scalarReceiver.setKind(primec::Expr::Kind::Name);
  scalarReceiver.setName("values");
  scalarReceiver.semanticNodeId = 7601;

  primec::Expr mapReceiver = scalarReceiver;
  mapReceiver.semanticNodeId = 7602;

  primec::ir_lowerer::LocalMap staleMapLocals;
  LocalInfo staleMapInfo;
  staleMapInfo.kind = LocalInfo::Kind::Value;
  staleMapInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  staleMapInfo.keyValueValueKind = LocalInfo::ValueKind::Int32;
  staleMapLocals.emplace("values", staleMapInfo);

  primec::ir_lowerer::LocalMap staleScalarLocals;
  LocalInfo staleScalarInfo;
  staleScalarInfo.kind = LocalInfo::Kind::Value;
  staleScalarInfo.valueKind = LocalInfo::ValueKind::Int32;
  staleScalarLocals.emplace("values", staleScalarInfo);

  const HirCallTargetsScope hirCallTargets(semanticProgram);
  auto makeCountCall = [](const primec::ir_lowerer::HirExprView &receiver) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setName("/std/collections/map/count");
    callExpr.mutableArgs() = {receiver.toExpr()};
    return callExpr;
  };
  auto expectDispatch = [&](const primec::ir_lowerer::HirExprView &callExpr,
                            const primec::ir_lowerer::LocalMap &locals,
                            Result expectedResult,
                            int expectedEmitCalls) {
    int emitCalls = 0;
    std::string error = "stale";
    CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
              callExpr,
              locals,
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                  -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
              [&](const primec::ir_lowerer::HirExprView &expr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                return expr.name() == "/std/collections/map/count" ? &canonicalCount : nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                  const primec::ir_lowerer::LocalMap &) {
                ++emitCalls;
                CHECK(resolvedCallee.fullPath == canonicalCount.fullPath);
                return true;
              },
              error,
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return LocalInfo::ValueKind::Unknown;
              }) == expectedResult);
    CHECK(error == "stale");
    CHECK(emitCalls == expectedEmitCalls);
  };

  expectDispatch(makeCountCall(scalarReceiver), staleMapLocals, Result::NotHandled, 0);
  expectDispatch(makeCountCall(mapReceiver), staleScalarLocals, Result::Emitted, 1);
}

TEST_CASE("ir lowerer call helpers prefer graph facts for inline map receiver probes") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo keyInfo;
  keyInfo.kind = LocalInfo::Kind::Value;
  keyInfo.valueKind = LocalInfo::ValueKind::String;
  locals.emplace("key", keyInfo);
  LocalInfo mapInfo;
  mapInfo.kind = LocalInfo::Kind::Value;
  mapInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  mapInfo.keyValueValueKind = LocalInfo::ValueKind::Int64;
  locals.emplace("values", mapInfo);

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";

  primec::Expr keyName;
  keyName.setKind(primec::Expr::Kind::Name);
  keyName.setName("key");
  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("/std/collections/map/at");
  atCall.mutableArgs() = {keyName, valuesName};

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    CHECK(false);
    return nullptr;
  };
  auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &expr) -> primec::ir_lowerer::HirDefinitionPtr {
    return expr.name() == "/std/collections/map/at" ? &canonicalAt : nullptr;
  };
  const auto noCountClassifier = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; };

  int emitCalls = 0;
  std::string error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            atCall,
            locals,
            noCountClassifier,
            noCountClassifier,
            noCountClassifier,
            resolveMethodCall,
            resolveDefinitionCall,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              CHECK(resolvedCallee.fullPath == canonicalAt.fullPath);
              return true;
            },
            error,
            [](const primec::ir_lowerer::HirExprView &candidate,
               const primec::ir_lowerer::LocalMap &) {
              return candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "key"
                         ? LocalInfo::ValueKind::Int32
                         : LocalInfo::ValueKind::Unknown;
            }) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(emitCalls == 1);

  emitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            atCall,
            locals,
            noCountClassifier,
            noCountClassifier,
            noCountClassifier,
            resolveMethodCall,
            resolveDefinitionCall,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error,
            [](const primec::ir_lowerer::HirExprView &candidate,
               const primec::ir_lowerer::LocalMap &) {
              return candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "key"
                         ? LocalInfo::ValueKind::String
                         : LocalInfo::ValueKind::Unknown;
            }) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(emitCalls == 0);

  emitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            atCall,
            locals,
            noCountClassifier,
            noCountClassifier,
            noCountClassifier,
            resolveMethodCall,
            resolveDefinitionCall,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return LocalInfo::ValueKind::Unknown;
            }) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(emitCalls == 0);
}

TEST_CASE("ir lowerer call helpers keep vector at methods on builtin path") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo vectorInfo;
  vectorInfo.kind = LocalInfo::Kind::Vector;
  vectorInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("values", vectorInfo);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(1);

  primec::Expr atMethod;
  atMethod.setKind(primec::Expr::Kind::Call);
  atMethod.setName("at");
  atMethod.isMethodCall = true;
  atMethod.mutableArgs() = {valuesName, keyLiteral};

  int resolveMethodCalls = 0;
  int resolveDefinitionCalls = 0;
  int emitCalls = 0;
  std::string error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            atMethod,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++resolveMethodCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++resolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error) == Result::Error);
  CHECK(error == "stale");
  CHECK(resolveMethodCalls == 1);
  CHECK(resolveDefinitionCalls == 0);
  CHECK(emitCalls == 0);
}

TEST_CASE("ir lowerer call helpers preserve direct wrapper map access defs") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  auto isMapReceiver = [](const primec::ir_lowerer::HirExprView &expr) {
    return (expr.kind() == primec::Expr::Kind::Name && expr.name() == "values") ||
           (expr.kind() == primec::Expr::Kind::Call && expr.name() == "wrapValues");
  };

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";
  canonicalAt.transforms.push_back(primec::Transform{.name = "return", .arguments = {"i32"}});

  primec::Definition canonicalAtUnsafe;
  canonicalAtUnsafe.fullPath = "/std/collections/map/at_unsafe";
  canonicalAtUnsafe.transforms.push_back(primec::Transform{.name = "return", .arguments = {"i32"}});

  primec::Expr wrapCall;
  wrapCall.setKind(primec::Expr::Kind::Call);
  wrapCall.setName("wrapValues");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(1);

  auto expectEmitted = [&](primec::Expr callExpr,
                           const primec::ir_lowerer::HirDefinitionView &expectedCallee) {
    int emitCalls = 0;
    std::string error = "stale";
    CHECK(primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
              callExpr,
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              [](const primec::ir_lowerer::HirExprView &) { return false; },
              isMapReceiver,
              [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
                CHECK(false);
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &expr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                if (expr.name() == "at") {
                  return &canonicalAt;
                }
                if (expr.name() == "at_unsafe") {
                  return &canonicalAtUnsafe;
                }
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &emittedExpr,
                  const primec::ir_lowerer::HirDefinitionView &resolvedCallee) {
                ++emitCalls;
                CHECK(emittedExpr.name() == callExpr.mutableName());
                CHECK_FALSE(emittedExpr.isMethodCall);
                CHECK(resolvedCallee.fullPath == expectedCallee.fullPath);
                return true;
              },
              error) == Result::Emitted);
    CHECK(error == "stale");
    CHECK(emitCalls == 1);
  };

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("at");
  atCall.mutableArgs() = {wrapCall, keyLiteral};
  expectEmitted(atCall, canonicalAt);

  primec::Expr atUnsafeCall = atCall;
  atUnsafeCall.setName("at_unsafe");
  expectEmitted(atUnsafeCall, canonicalAtUnsafe);
}


TEST_SUITE_END();
