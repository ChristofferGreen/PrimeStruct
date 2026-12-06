#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup type helper allows count/capacity receiver probing") {
  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("count");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs().push_back(receiverExpr);

  const primec::Expr *receiverOut = nullptr;
  std::string error;
  CHECK(primec::ir_lowerer::resolveMethodCallReceiverExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return true; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      receiverOut,
      error));
  REQUIRE(receiverOut != nullptr);
  CHECK(receiverOut->name() == "items");
  CHECK(error.empty());

  methodCall.setName("capacity");
  receiverOut = nullptr;
  error.clear();
  CHECK(primec::ir_lowerer::resolveMethodCallReceiverExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return true; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      receiverOut,
      error));
  REQUIRE(receiverOut != nullptr);
  CHECK(receiverOut->name() == "items");
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper rejects access receiver fallback probing") {
  primec::Expr entryArgsReceiver;
  entryArgsReceiver.setKind(primec::Expr::Kind::Name);
  entryArgsReceiver.setName("argv");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("at");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {entryArgsReceiver, indexExpr};

  const primec::Expr *receiverOut = &methodCall;
  std::string error = "stale";
  CHECK_FALSE(primec::ir_lowerer::resolveMethodCallReceiverExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
        return expr.kind() == primec::Expr::Kind::Name && expr.name() == "argv";
      },
      receiverOut,
      error));
  CHECK(receiverOut == nullptr);
  CHECK(error == "unknown method target for at");

  methodCall.setName("at_unsafe");
  receiverOut = &methodCall;
  error = "stale";
  CHECK_FALSE(primec::ir_lowerer::resolveMethodCallReceiverExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
        return expr.kind() == primec::Expr::Kind::Name && expr.name() == "argv";
      },
      receiverOut,
      error));
  CHECK(receiverOut == nullptr);
  CHECK(error == "unknown method target for at_unsafe");
}

TEST_CASE("ir lowerer setup type helper resolves method call definitions from expressions") {
  primec::Definition arrayCountDef;
  arrayCountDef.fullPath = "/array/count";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/array/count", &arrayCountDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("count");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs().push_back(receiverExpr);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo itemsLocal;
  itemsLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  locals.emplace("items", itemsLocal);

  std::string error;
  const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &) { return std::string(); },
      defMap,
      error);
  CHECK(resolved == &arrayCountDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper prefers canonical bare vector count and capacity methods") {
  primec::Definition vectorCountDef;
  vectorCountDef.fullPath = "/vector/count";
  primec::Definition stdCountDef;
  stdCountDef.fullPath = "/std/collections/vector/count";
  primec::Definition vectorCapacityDef;
  vectorCapacityDef.fullPath = "/vector/capacity";
  primec::Definition stdCapacityDef;
  stdCapacityDef.fullPath = "/std/collections/vector/capacity";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {vectorCountDef.fullPath, &vectorCountDef},
      {stdCountDef.fullPath, &stdCountDef},
      {vectorCapacityDef.fullPath, &vectorCapacityDef},
      {stdCapacityDef.fullPath, &stdCapacityDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo itemsLocal;
  itemsLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("items", itemsLocal);

  auto expectResolvedMethod = [&](const char *methodName, const primec::Definition *expectedDef) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverExpr};

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == expectedDef);
    CHECK(error.empty());
  };

  expectResolvedMethod("count", &stdCountDef);
  expectResolvedMethod("capacity", &stdCapacityDef);
}

TEST_CASE("ir lowerer setup type helper prefers canonical bare vector access methods") {
  primec::Definition vectorAtDef;
  vectorAtDef.fullPath = "/vector/at";
  primec::Definition stdAtDef;
  stdAtDef.fullPath = "/std/collections/vector/at";
  primec::Definition vectorAtUnsafeDef;
  vectorAtUnsafeDef.fullPath = "/vector/at_unsafe";
  primec::Definition stdAtUnsafeDef;
  stdAtUnsafeDef.fullPath = "/std/collections/vector/at_unsafe";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {vectorAtDef.fullPath, &vectorAtDef},
      {stdAtDef.fullPath, &stdAtDef},
      {vectorAtUnsafeDef.fullPath, &vectorAtUnsafeDef},
      {stdAtUnsafeDef.fullPath, &stdAtUnsafeDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(0);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo itemsLocal;
  itemsLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("items", itemsLocal);

  auto expectResolvedMethod = [&](const char *methodName, const primec::Definition *expectedDef) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverExpr, indexExpr};

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == expectedDef);
    CHECK(error.empty());
  };

  expectResolvedMethod("at", &stdAtDef);
  expectResolvedMethod("at_unsafe", &stdAtUnsafeDef);
}

TEST_CASE("ir lowerer setup type helper resolves parser-shaped canonical vector methods") {
  primec::Definition stdCountDef;
  stdCountDef.fullPath = "/std/collections/vector/count";
  primec::Definition stdCapacityDef;
  stdCapacityDef.fullPath = "/std/collections/vector/capacity";
  primec::Definition stdAtDef;
  stdAtDef.fullPath = "/std/collections/vector/at";
  primec::Definition stdAtUnsafeDef;
  stdAtUnsafeDef.fullPath = "/std/collections/vector/at_unsafe";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {stdCountDef.fullPath, &stdCountDef},
      {stdCapacityDef.fullPath, &stdCapacityDef},
      {stdAtDef.fullPath, &stdAtDef},
      {stdAtUnsafeDef.fullPath, &stdAtUnsafeDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(0);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo itemsLocal;
  itemsLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("items", itemsLocal);

  auto expectResolvedMethod = [&](const char *methodName,
                                  const std::vector<primec::Expr> &args,
                                  const primec::Definition *expectedDef) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.setNamespacePrefix("/std/collections/vector");
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = args;

    std::string error;
    const primec::Definition *resolved =
        primec::validation_test_support::resolveMethodCallNoClassifiers(
            methodCall,
            locals,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::Expr &expr) {
              if (!expr.namespacePrefix().empty()) {
                return expr.namespacePrefix() + "/" + expr.name();
              }
              return expr.name();
            },
            defMap,
            error);
    CHECK(resolved == expectedDef);
    CHECK(error.empty());
  };

  expectResolvedMethod("count", {receiverExpr}, &stdCountDef);
  expectResolvedMethod("capacity", {receiverExpr}, &stdCapacityDef);
  expectResolvedMethod("at", {receiverExpr, indexExpr}, &stdAtDef);
  expectResolvedMethod("at_unsafe", {receiverExpr, indexExpr}, &stdAtUnsafeDef);
}

TEST_CASE("ir lowerer setup type helper prefers canonical bare vector mutator methods") {
  primec::Definition vectorPushDef;
  vectorPushDef.fullPath = "/vector/push";
  primec::Definition stdPushDef;
  stdPushDef.fullPath = "/std/collections/vector/push";
  primec::Definition vectorPopDef;
  vectorPopDef.fullPath = "/vector/pop";
  primec::Definition stdPopDef;
  stdPopDef.fullPath = "/std/collections/vector/pop";
  primec::Definition vectorReserveDef;
  vectorReserveDef.fullPath = "/vector/reserve";
  primec::Definition stdReserveDef;
  stdReserveDef.fullPath = "/std/collections/vector/reserve";
  primec::Definition vectorClearDef;
  vectorClearDef.fullPath = "/vector/clear";
  primec::Definition stdClearDef;
  stdClearDef.fullPath = "/std/collections/vector/clear";
  primec::Definition vectorRemoveAtDef;
  vectorRemoveAtDef.fullPath = "/vector/remove_at";
  primec::Definition stdRemoveAtDef;
  stdRemoveAtDef.fullPath = "/std/collections/vector/remove_at";
  primec::Definition vectorRemoveSwapDef;
  vectorRemoveSwapDef.fullPath = "/vector/remove_swap";
  primec::Definition stdRemoveSwapDef;
  stdRemoveSwapDef.fullPath = "/std/collections/vector/remove_swap";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {vectorPushDef.fullPath, &vectorPushDef},
      {stdPushDef.fullPath, &stdPushDef},
      {vectorPopDef.fullPath, &vectorPopDef},
      {stdPopDef.fullPath, &stdPopDef},
      {vectorReserveDef.fullPath, &vectorReserveDef},
      {stdReserveDef.fullPath, &stdReserveDef},
      {vectorClearDef.fullPath, &vectorClearDef},
      {stdClearDef.fullPath, &stdClearDef},
      {vectorRemoveAtDef.fullPath, &vectorRemoveAtDef},
      {stdRemoveAtDef.fullPath, &stdRemoveAtDef},
      {vectorRemoveSwapDef.fullPath, &vectorRemoveSwapDef},
      {stdRemoveSwapDef.fullPath, &stdRemoveSwapDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Literal);
  valueExpr.intWidth = 32;
  valueExpr.setLiteralValue(1);

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(0);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo itemsLocal;
  itemsLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("items", itemsLocal);

  auto expectResolvedMethod = [&](const char *methodName,
                                  const std::vector<primec::Expr> &args,
                                  const primec::Definition *expectedDef) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = args;

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == expectedDef);
    CHECK(error.empty());
  };

  expectResolvedMethod("push", {receiverExpr, valueExpr}, &stdPushDef);
  expectResolvedMethod("pop", {receiverExpr}, &stdPopDef);
  expectResolvedMethod("reserve", {receiverExpr, valueExpr}, &stdReserveDef);
  expectResolvedMethod("clear", {receiverExpr}, &stdClearDef);
  expectResolvedMethod("remove_at", {receiverExpr, indexExpr}, &stdRemoveAtDef);
  expectResolvedMethod("remove_swap", {receiverExpr, indexExpr}, &stdRemoveSwapDef);
}

TEST_CASE("ir lowerer setup type helper rejects explicit rooted vector slash methods while honoring /array/count") {
  primec::Definition arrayCountDef;
  arrayCountDef.fullPath = "/array/count";
  primec::Definition vectorCountDef;
  vectorCountDef.fullPath = "/vector/count";
  primec::Definition stdCountDef;
  stdCountDef.fullPath = "/std/collections/vector/count";
  primec::Definition vectorCapacityDef;
  vectorCapacityDef.fullPath = "/vector/capacity";
  primec::Definition stdCapacityDef;
  stdCapacityDef.fullPath = "/std/collections/vector/capacity";
  primec::Definition vectorAtDef;
  vectorAtDef.fullPath = "/vector/at";
  primec::Definition stdAtDef;
  stdAtDef.fullPath = "/std/collections/vector/at";
  primec::Definition vectorAtUnsafeDef;
  vectorAtUnsafeDef.fullPath = "/vector/at_unsafe";
  primec::Definition stdAtUnsafeDef;
  stdAtUnsafeDef.fullPath = "/std/collections/vector/at_unsafe";
  primec::Definition vectorPushDef;
  vectorPushDef.fullPath = "/vector/push";
  primec::Definition stdPushDef;
  stdPushDef.fullPath = "/std/collections/vector/push";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/array/count", &arrayCountDef},
      {"/vector/count", &vectorCountDef},
      {"/std/collections/vector/count", &stdCountDef},
      {"/vector/capacity", &vectorCapacityDef},
      {"/std/collections/vector/capacity", &stdCapacityDef},
      {"/vector/at", &vectorAtDef},
      {"/std/collections/vector/at", &stdAtDef},
      {"/vector/at_unsafe", &vectorAtUnsafeDef},
      {"/std/collections/vector/at_unsafe", &stdAtUnsafeDef},
      {"/vector/push", &vectorPushDef},
      {"/std/collections/vector/push", &stdPushDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo itemsLocal;
  itemsLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("items", itemsLocal);

  auto expectResolvedMethod = [&](const char *methodName,
                                  const std::vector<primec::Expr> &args,
                                  const primec::Definition *expectedDef) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = args;

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == expectedDef);
    CHECK(error.empty());
  };
  auto expectRejectedMethod = [&](const char *methodName, const std::vector<primec::Expr> &args) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = args;

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == nullptr);
    CHECK(error == std::string("unknown method: ") + methodName);
  };

  primec::Expr arrayCountCall;
  arrayCountCall.setKind(primec::Expr::Kind::Call);
  arrayCountCall.setName("/array/count");
  arrayCountCall.isMethodCall = true;
  arrayCountCall.mutableArgs() = {receiverExpr};

  std::string error;
  const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      arrayCountCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &) { return std::string(); },
      defMap,
      error);
  CHECK(resolved == &arrayCountDef);
  CHECK(error.empty());

  expectRejectedMethod("/vector/count", {receiverExpr});
  expectResolvedMethod("/std/collections/vector/count", {receiverExpr}, &stdCountDef);
  expectRejectedMethod("/vector/capacity", {receiverExpr});
  expectResolvedMethod("/std/collections/vector/capacity", {receiverExpr}, &stdCapacityDef);
  expectRejectedMethod("/vector/at", {receiverExpr, indexExpr});
  expectResolvedMethod("/std/collections/vector/at", {receiverExpr, indexExpr}, &stdAtDef);
  expectRejectedMethod("/vector/at_unsafe", {receiverExpr, indexExpr});
  expectResolvedMethod("/std/collections/vector/at_unsafe", {receiverExpr, indexExpr}, &stdAtUnsafeDef);
  expectRejectedMethod("/vector/push", {receiverExpr, indexExpr});
  expectResolvedMethod("/std/collections/vector/push", {receiverExpr, indexExpr}, &stdPushDef);
}

TEST_CASE("ir lowerer setup type helper rejects slash-path map methods from expressions") {
  primec::Definition mapCountDef;
  mapCountDef.fullPath = "/map/count";
  primec::Definition stdMapCountDef;
  stdMapCountDef.fullPath = "/std/collections/map/count";
  primec::Definition mapAtDef;
  mapAtDef.fullPath = "/map/at";
  primec::Definition mapAtUnsafeDef;
  mapAtUnsafeDef.fullPath = "/map/at_unsafe";
  primec::Definition stdMapAtDef;
  stdMapAtDef.fullPath = "/std/collections/map/at";
  primec::Definition stdMapAtUnsafeDef;
  stdMapAtUnsafeDef.fullPath = "/std/collections/map/at_unsafe";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/map/count", &mapCountDef},
      {"/std/collections/map/count", &stdMapCountDef},
      {"/map/at", &mapAtDef},
      {"/map/at_unsafe", &mapAtUnsafeDef},
      {"/std/collections/map/at", &stdMapAtDef},
      {"/std/collections/map/at_unsafe", &stdMapAtUnsafeDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  auto expectUnknownMethod = [&](const char *methodName, const std::vector<primec::Expr> &args,
                                 const char *expectedError) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = args;

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == nullptr);
    CHECK(error == std::string(expectedError));
  };

  expectUnknownMethod("/map/count", {receiverExpr}, "unknown method: /map/count");
  expectUnknownMethod(
      "/std/collections/map/count", {receiverExpr}, "unknown method: /std/collections/map/count");
  expectUnknownMethod("/map/contains", {receiverExpr, keyExpr}, "unknown method target for contains");
  expectUnknownMethod("/std/collections/map/contains",
                      {receiverExpr, keyExpr},
                      "unknown method target for contains");
  expectUnknownMethod("/map/tryAt", {receiverExpr, keyExpr}, "unknown method target for tryAt");
  expectUnknownMethod("/std/collections/map/tryAt",
                      {receiverExpr, keyExpr},
                      "unknown method target for tryAt");
  expectUnknownMethod("/map/at", {receiverExpr, keyExpr}, "unknown method: /map/at");
  expectUnknownMethod(
      "/std/collections/map/at", {receiverExpr, keyExpr}, "unknown method: /std/collections/map/at");
  expectUnknownMethod("/map/at_unsafe", {receiverExpr, keyExpr}, "unknown method: /map/at_unsafe");
  expectUnknownMethod("/std/collections/map/at_unsafe",
                      {receiverExpr, keyExpr},
                      "unknown method: /std/collections/map/at_unsafe");
}

TEST_CASE("ir lowerer setup type helper rejects canonical fallback for explicit map contains and tryAt methods") {
  primec::Definition canonicalContainsDef;
  canonicalContainsDef.fullPath = "/std/collections/map/contains";
  primec::Definition canonicalTryAtDef;
  canonicalTryAtDef.fullPath = "/std/collections/map/tryAt";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {canonicalContainsDef.fullPath, &canonicalContainsDef},
      {canonicalTryAtDef.fullPath, &canonicalTryAtDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  auto expectUnknownMethod = [&](const char *methodName, const char *expectedError) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverExpr, keyExpr};

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == nullptr);
    CHECK(error == std::string(expectedError));
  };

  expectUnknownMethod("/map/contains", "unknown method target for contains");
  expectUnknownMethod("/map/tryAt", "unknown method target for tryAt");
  expectUnknownMethod("/std/collections/map/contains", "unknown method target for contains");
  expectUnknownMethod("/std/collections/map/tryAt", "unknown method target for tryAt");
}

TEST_CASE("ir lowerer setup type helper rejects bare map contains and tryAt methods") {
  primec::Definition aliasContainsDef;
  aliasContainsDef.fullPath = "/map/contains";
  primec::Definition canonicalContainsDef;
  canonicalContainsDef.fullPath = "/std/collections/map/contains";
  primec::Definition aliasTryAtDef;
  aliasTryAtDef.fullPath = "/map/tryAt";
  primec::Definition canonicalTryAtDef;
  canonicalTryAtDef.fullPath = "/std/collections/map/tryAt";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {aliasContainsDef.fullPath, &aliasContainsDef},
      {canonicalContainsDef.fullPath, &canonicalContainsDef},
      {aliasTryAtDef.fullPath, &aliasTryAtDef},
      {canonicalTryAtDef.fullPath, &canonicalTryAtDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  auto expectDeferredMethod = [&](const char *methodName) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverExpr, keyExpr};

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == nullptr);
    CHECK(error.empty());
  };

  expectDeferredMethod("contains");
  expectDeferredMethod("tryAt");
}

TEST_CASE("ir lowerer setup type helper rejects explicit map contains and tryAt slash methods even when definitions exist") {
  primec::Definition aliasContainsDef;
  aliasContainsDef.fullPath = "/map/contains";
  primec::Definition canonicalContainsDef;
  canonicalContainsDef.fullPath = "/std/collections/map/contains";
  primec::Definition aliasTryAtDef;
  aliasTryAtDef.fullPath = "/map/tryAt";
  primec::Definition canonicalTryAtDef;
  canonicalTryAtDef.fullPath = "/std/collections/map/tryAt";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {aliasContainsDef.fullPath, &aliasContainsDef},
      {canonicalContainsDef.fullPath, &canonicalContainsDef},
      {aliasTryAtDef.fullPath, &aliasTryAtDef},
      {canonicalTryAtDef.fullPath, &canonicalTryAtDef},
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  auto expectUnknownMethod = [&](const char *methodName, const char *expectedError) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverExpr, keyExpr};

    std::string error;
    const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &) { return std::string(); },
        defMap,
        error);
    CHECK(resolved == nullptr);
    CHECK(error == std::string(expectedError));
  };

  expectUnknownMethod("/map/contains", "unknown method target for contains");
  expectUnknownMethod("/map/tryAt", "unknown method target for tryAt");
  expectUnknownMethod("/std/collections/map/contains", "unknown method target for contains");
  expectUnknownMethod("/std/collections/map/tryAt", "unknown method target for tryAt");
}

TEST_CASE("ir lowerer setup type helper resolves declared receiver aliases through slashless map imports") {
  primec::Definition wrapMapDef;
  wrapMapDef.fullPath = "/pkg/wrapMap";
  wrapMapDef.namespacePrefix = "/pkg";
  primec::Transform returnAlias;
  returnAlias.name = "return";
  returnAlias.templateArgs = {"MapAtAlias"};
  wrapMapDef.transforms.push_back(returnAlias);

  primec::Definition mapTagDef;
  mapTagDef.fullPath = "/std/collections/map/at/tag";

  const std::unordered_map<std::string, std::string> importAliases = {
      {"MapAtAlias", "std/collections/map/at"},
  };

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapMap");
  receiverCall.setNamespacePrefix("/pkg");

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  const auto resolveExprPath = [](const primec::Expr &expr) {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "wrapMap") {
      return std::string("/pkg/wrapMap");
    }
    if (!expr.name().empty() && expr.name().front() == '/') {
      return expr.name();
    }
    return std::string("/") + expr.name();
  };

  std::string error;
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {wrapMapDef.fullPath, &wrapMapDef},
      {mapTagDef.fullPath, &mapTagDef},
  };
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      importAliases,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      resolveExprPath,
      defMap,
      error);
  CHECK(resolved == &mapTagDef);
  CHECK(error.empty());

  const std::unordered_map<std::string, const primec::Definition *> missingMethodDefMap = {
      {wrapMapDef.fullPath, &wrapMapDef},
  };
  error.clear();
  CHECK(primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
            methodCall,
            {},
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
            importAliases,
            {},
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            resolveExprPath,
            missingMethodDefMap,
            error) == nullptr);
  CHECK(error == "unknown method: /std/collections/map/at/tag");
}

TEST_CASE("ir lowerer setup type helper resolves canonical map methods from slashless receiver call paths") {
  primec::Definition makeValuesDef;
  makeValuesDef.fullPath = "/makeValues";
  primec::Transform returnMap;
  returnMap.name = "return";
  returnMap.templateArgs = {"/std/collections/map<i32, i32>"};
  makeValuesDef.transforms.push_back(returnMap);

  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";

  primec::Definition canonicalContainsDef;
  canonicalContainsDef.fullPath = "/std/collections/map/contains";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalContainsDef.transforms.push_back(returnMarker);

  primec::Definition markerTagDef;
  markerTagDef.fullPath = "/Marker/tag";

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {makeValuesDef.fullPath, &makeValuesDef},
      {canonicalCountDef.fullPath, &canonicalCountDef},
      {canonicalContainsDef.fullPath, &canonicalContainsDef},
      {markerTagDef.fullPath, &markerTagDef},
  };

  const auto resolveExprPath = [](const primec::Expr &expr) {
    if (expr.kind() != primec::Expr::Kind::Call) {
      return expr.name();
    }
    if (expr.name() == "count" || expr.name() == "contains" || expr.name() == "tag") {
      return std::string();
    }
    return expr.name();
  };

  primec::Expr makeValuesCall;
  makeValuesCall.setKind(primec::Expr::Kind::Call);
  makeValuesCall.setName("makeValues");

  primec::Expr countMethod;
  countMethod.setKind(primec::Expr::Kind::Call);
  countMethod.setName("count");
  countMethod.isMethodCall = true;
  countMethod.mutableArgs() = {makeValuesCall};

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      countMethod,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      resolveExprPath,
      defMap,
      error);
  CHECK(resolved == &canonicalCountDef);
  CHECK(error.empty());

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr containsMethod;
  containsMethod.setKind(primec::Expr::Kind::Call);
  containsMethod.setName("contains");
  containsMethod.isMethodCall = true;
  containsMethod.mutableArgs() = {makeValuesCall, keyExpr};

  primec::Expr tagMethod;
  tagMethod.setKind(primec::Expr::Kind::Call);
  tagMethod.setName("tag");
  tagMethod.isMethodCall = true;
  tagMethod.mutableArgs() = {containsMethod};

  error.clear();
  resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      tagMethod,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      resolveExprPath,
      defMap,
      error);
  CHECK(resolved == &markerTagDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper resolves canonical map methods from generated receiver overload paths") {
  primec::Definition makeValuesDef;
  makeValuesDef.fullPath = "/makeValues__ov0";
  primec::Transform returnMap;
  returnMap.name = "return";
  returnMap.templateArgs = {"/std/collections/map<i32, i32>"};
  makeValuesDef.transforms.push_back(returnMap);

  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {makeValuesDef.fullPath, &makeValuesDef},
      {canonicalCountDef.fullPath, &canonicalCountDef},
  };

  primec::Expr makeValuesCall;
  makeValuesCall.setKind(primec::Expr::Kind::Call);
  makeValuesCall.setName("makeValues");

  primec::Expr countMethod;
  countMethod.setKind(primec::Expr::Kind::Call);
  countMethod.setName("count");
  countMethod.isMethodCall = true;
  countMethod.mutableArgs() = {makeValuesCall};

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      countMethod,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &expr) {
        if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "makeValues") {
          return std::string("makeValues");
        }
        return std::string();
      },
      defMap,
      error);
  CHECK(resolved == &canonicalCountDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper prefers direct helper-return soa mutator wrappers") {
  primec::Definition cloneDef;
  cloneDef.fullPath = "/cloneValues";
  primec::Transform returnSoaVector;
  returnSoaVector.name = "return";
  returnSoaVector.templateArgs = {
      "/std/collections/soa/SoaVector__Particle"};
  cloneDef.transforms.push_back(returnSoaVector);

  primec::Definition aliasPushDef;
  aliasPushDef.fullPath = "/soa/push";
  primec::Definition aliasReserveDef;
  aliasReserveDef.fullPath = "/soa/reserve";
  primec::Definition canonicalPushDef;
  canonicalPushDef.fullPath = "/std/collections/soa/push";
  primec::Definition canonicalReserveDef;
  canonicalReserveDef.fullPath = "/std/collections/soa/reserve";
  primec::Definition concretePushDef;
  concretePushDef.fullPath =
      "/std/collections/soa/SoaVector__Particle/push";
  primec::Definition concreteReserveDef;
  concreteReserveDef.fullPath =
      "/std/collections/soa/SoaVector__Particle/reserve";

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {cloneDef.fullPath, &cloneDef},
      {aliasPushDef.fullPath, &aliasPushDef},
      {aliasReserveDef.fullPath, &aliasReserveDef},
      {canonicalPushDef.fullPath, &canonicalPushDef},
      {canonicalReserveDef.fullPath, &canonicalReserveDef},
      {concretePushDef.fullPath, &concretePushDef},
      {concreteReserveDef.fullPath, &concreteReserveDef},
  };

  primec::Expr cloneCall;
  cloneCall.setKind(primec::Expr::Kind::Call);
  cloneCall.setName("cloneValues");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("value");

  primec::Expr capacityExpr;
  capacityExpr.setKind(primec::Expr::Kind::Literal);
  capacityExpr.intWidth = 32;
  capacityExpr.setLiteralValue(4);

  auto expectResolvedMethod = [&](const char *methodName,
                                  const std::vector<primec::Expr> &args,
                                  const primec::Definition *expectedDef) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = args;

    std::string error;
    const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
        methodCall,
        {},
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        {},
        {"/std/collections/soa/SoaVector__Particle"},
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &expr) {
          if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "cloneValues") {
            return std::string("/cloneValues");
          }
          return std::string();
        },
        defMap,
        error);
    CHECK(resolved == expectedDef);
    CHECK(error.empty());
  };

  expectResolvedMethod("push", {cloneCall, valueExpr}, &canonicalPushDef);
  expectResolvedMethod("reserve", {cloneCall, capacityExpr}, &canonicalReserveDef);
}

TEST_CASE("ir lowerer setup type helper prefers nested helper-return soa mutator wrappers") {
  primec::Definition holderCloneDef;
  holderCloneDef.fullPath = "/Holder/cloneValues";
  primec::Transform returnSoaVector;
  returnSoaVector.name = "return";
  returnSoaVector.templateArgs = {
      "/std/collections/soa/SoaVector__Particle"};
  holderCloneDef.transforms.push_back(returnSoaVector);

  primec::Definition aliasPushDef;
  aliasPushDef.fullPath = "/soa/push";
  primec::Definition aliasReserveDef;
  aliasReserveDef.fullPath = "/soa/reserve";
  primec::Definition canonicalPushDef;
  canonicalPushDef.fullPath = "/std/collections/soa/push";
  primec::Definition canonicalReserveDef;
  canonicalReserveDef.fullPath = "/std/collections/soa/reserve";
  primec::Definition concretePushDef;
  concretePushDef.fullPath =
      "/std/collections/soa/SoaVector__Particle/push";
  primec::Definition concreteReserveDef;
  concreteReserveDef.fullPath =
      "/std/collections/soa/SoaVector__Particle/reserve";

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {holderCloneDef.fullPath, &holderCloneDef},
      {aliasPushDef.fullPath, &aliasPushDef},
      {aliasReserveDef.fullPath, &aliasReserveDef},
      {canonicalPushDef.fullPath, &canonicalPushDef},
      {canonicalReserveDef.fullPath, &canonicalReserveDef},
      {concretePushDef.fullPath, &concretePushDef},
      {concreteReserveDef.fullPath, &concreteReserveDef},
  };

  primec::Expr holderExpr;
  holderExpr.setKind(primec::Expr::Kind::Name);
  holderExpr.setName("holder");

  primec::Expr cloneCall;
  cloneCall.setKind(primec::Expr::Kind::Call);
  cloneCall.setName("cloneValues");
  cloneCall.isMethodCall = true;
  cloneCall.mutableArgs() = {holderExpr};
  cloneCall.mutableArgNames() = {std::nullopt};

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("value");

  primec::Expr capacityExpr;
  capacityExpr.setKind(primec::Expr::Kind::Literal);
  capacityExpr.intWidth = 32;
  capacityExpr.setLiteralValue(4);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo holderLocal;
  holderLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  holderLocal.structTypeName = "/Holder";
  locals.emplace("holder", holderLocal);

  auto expectResolvedMethod = [&](const char *methodName,
                                  const std::vector<primec::Expr> &args,
                                  const primec::Definition *expectedDef) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = args;

    std::string error;
    const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
        methodCall,
        locals,
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        {},
        {"/Holder", "/std/collections/soa/SoaVector__Particle"},
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &expr) {
          if (expr.kind() == primec::Expr::Kind::Call && expr.isMethodCall &&
              expr.name() == "cloneValues") {
            return std::string("/Holder/cloneValues");
          }
          return std::string();
        },
        defMap,
        error);
    CHECK(resolved == expectedDef);
    CHECK(error.empty());
  };

  expectResolvedMethod("push", {cloneCall, valueExpr}, &canonicalPushDef);
  expectResolvedMethod("reserve", {cloneCall, capacityExpr}, &canonicalReserveDef);
}

TEST_CASE("ir lowerer setup type helper resolves struct receiver method definitions from expressions") {
  primec::Definition structMethodDef;
  structMethodDef.fullPath = "/pkg/Ctor/length";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/pkg/Ctor/length", &structMethodDef},
  };

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("Ctor");

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("length");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs().push_back(receiverCall);

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {"/pkg/Ctor"},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &) { return std::string("/pkg/Ctor"); },
      defMap,
      error);
  CHECK(resolved == &structMethodDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer resolveDefinitionFamilyByArity resolves deterministically by types and "
          "rejects ambiguity") {
  auto makeParam = [](const std::string &name,
                      const std::string &typeName,
                      std::vector<std::string> templateArgs = {}) {
    primec::Expr param;
    param.setKind(primec::Expr::Kind::Call);
    param.isBinding = true;
    param.setName(name);
    primec::Transform transform;
    transform.name = typeName;
    transform.templateArgs = std::move(templateArgs);
    param.mutableTransforms().push_back(std::move(transform));
    return param;
  };
  auto makeVectorStruct = [&](const std::string &path, const std::string &elemType) {
    primec::Definition def;
    def.fullPath = path;
    def.namespacePrefix = "/std/collections/vector";
    primec::Transform structTransform;
    structTransform.name = "struct";
    def.transforms.push_back(structTransform);
    def.statements.push_back(makeParam("data", "Pointer", {"uninitialized<" + elemType + ">"}));
    return def;
  };
  auto makeMapStruct = [&](const std::string &path,
                           const std::string &keysVecType,
                           const std::string &payloadsVecType) {
    primec::Definition def;
    def.fullPath = path;
    def.namespacePrefix = "/std/collections/map";
    primec::Transform structTransform;
    structTransform.name = "struct";
    def.transforms.push_back(structTransform);
    def.statements.push_back(makeParam("keys", keysVecType));
    def.statements.push_back(makeParam("payloads", payloadsVecType));
    return def;
  };

  const primec::Definition vecI32 = makeVectorStruct("/std/collections/vector/Vector__ti32", "i32");
  const primec::Definition vecStr =
      makeVectorStruct("/std/collections/vector/Vector__tstring", "string");
  const primec::Definition vecI64 = makeVectorStruct("/std/collections/vector/Vector__ti64", "i64");
  const primec::Definition mapInt =
      makeMapStruct("/std/collections/map/MapValue__tint", vecI32.fullPath, vecI32.fullPath);
  const primec::Definition mapStr =
      makeMapStruct("/std/collections/map/MapValue__tstr", vecStr.fullPath, vecI64.fullPath);

  primec::Definition countIntDef;
  countIntDef.fullPath = "/std/collections/map/count__ta_int";
  countIntDef.namespacePrefix = "/std/collections/map";
  countIntDef.parameters = {makeParam("entries", mapInt.fullPath)};

  primec::Definition countStrDef;
  countStrDef.fullPath = "/std/collections/map/count__tz_str";
  countStrDef.namespacePrefix = "/std/collections/map";
  countStrDef.parameters = {makeParam("entries", mapStr.fullPath)};

  primec::Definition atIntDef;
  atIntDef.fullPath = "/std/collections/map/at__ov2_a";
  atIntDef.namespacePrefix = "/std/collections/map";
  atIntDef.parameters = {makeParam("entries", mapInt.fullPath), makeParam("key", "i32")};

  primec::Definition atStrDef;
  atStrDef.fullPath = "/std/collections/map/at__ov2_b";
  atStrDef.namespacePrefix = "/std/collections/map";
  atStrDef.parameters = {makeParam("entries", mapStr.fullPath), makeParam("key", "string")};

  primec::Definition atWrongArityPrefixDef;
  atWrongArityPrefixDef.fullPath = "/std/collections/map/at__ov20";
  atWrongArityPrefixDef.namespacePrefix = "/std/collections/map";
  atWrongArityPrefixDef.parameters = {makeParam("entries", mapStr.fullPath),
                                      makeParam("key", "string")};

  primec::Definition insertIntA;
  insertIntA.fullPath = "/std/collections/map/insert__ov3_a";
  insertIntA.namespacePrefix = "/std/collections/map";
  insertIntA.parameters = {
      makeParam("entries", mapInt.fullPath), makeParam("key", "i32"), makeParam("val", "i32")};

  primec::Definition insertIntB;
  insertIntB.fullPath = "/std/collections/map/insert__ov3_b";
  insertIntB.namespacePrefix = "/std/collections/map";
  insertIntB.parameters = {
      makeParam("entries", mapInt.fullPath), makeParam("key", "i32"), makeParam("val", "i32")};

  auto runWithInsertionOrder = [&](bool reverseOrder) {
    std::unordered_map<std::string, const primec::Definition *> defMap;
    std::vector<const primec::Definition *> defs = {
        &vecI32,
        &vecStr,
        &vecI64,
        &mapInt,
        &mapStr,
        &countIntDef,
        &countStrDef,
        &atIntDef,
        &atStrDef,
        &atWrongArityPrefixDef,
        &insertIntA,
        &insertIntB,
    };
    if (reverseOrder) {
      std::reverse(defs.begin(), defs.end());
    }
    for (const primec::Definition *def : defs) {
      defMap.emplace(def->fullPath, def);
    }

    primec::ir_lowerer::LocalMap locals;
    primec::ir_lowerer::LocalInfo intMapLocal;
    intMapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
    intMapLocal.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    intMapLocal.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    locals.emplace("intMap", intMapLocal);

    primec::ir_lowerer::LocalInfo strMapLocal;
    strMapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
    strMapLocal.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
    strMapLocal.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
    locals.emplace("strMap", strMapLocal);

    auto inferKind = [&](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
      if (expr.kind() == primec::Expr::Kind::Literal) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      }
      if (expr.kind() == primec::Expr::Kind::StringLiteral) {
        return primec::ir_lowerer::LocalInfo::ValueKind::String;
      }
      return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    };

    auto makeReceiver = [](const std::string &name) {
      primec::Expr expr;
      expr.setKind(primec::Expr::Kind::Name);
      expr.setName(name);
      return expr;
    };

    std::string error;
    primec::Expr countStrCall;
    countStrCall.setKind(primec::Expr::Kind::Call);
    countStrCall.setName("count");
    countStrCall.isMethodCall = true;
    countStrCall.mutableArgs() = {makeReceiver("strMap")};
    CHECK(primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
              countStrCall,
              locals,
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              {},
              {mapInt.fullPath, mapStr.fullPath},
              inferKind,
              [](const primec::Expr &) { return std::string(); },
              defMap,
              error) == &countStrDef);
    CHECK(error.empty());

    primec::Expr countIntCall = countStrCall;
    countIntCall.mutableArgs() = {makeReceiver("intMap")};
    CHECK(primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
              countIntCall,
              locals,
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              {},
              {mapInt.fullPath, mapStr.fullPath},
              inferKind,
              [](const primec::Expr &) { return std::string(); },
              defMap,
              error) == &countIntDef);
    CHECK(error.empty());

    primec::Expr strKeyExpr;
    strKeyExpr.setKind(primec::Expr::Kind::StringLiteral);
    strKeyExpr.setStringValue("\"hello\"");
    primec::Expr atStrCall;
    atStrCall.setKind(primec::Expr::Kind::Call);
    atStrCall.setName("at");
    atStrCall.isMethodCall = true;
    atStrCall.mutableArgs() = {makeReceiver("strMap"), strKeyExpr};
    CHECK(primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
              atStrCall,
              locals,
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              {},
              {mapInt.fullPath, mapStr.fullPath},
              inferKind,
              [](const primec::Expr &) { return std::string(); },
              defMap,
              error) == &atStrDef);
    CHECK(error.empty());

    primec::Expr intLit;
    intLit.setKind(primec::Expr::Kind::Literal);
    intLit.setLiteralValue(7);
    intLit.intWidth = 32;
    primec::Expr ambiguousInsertCall;
    ambiguousInsertCall.setKind(primec::Expr::Kind::Call);
    ambiguousInsertCall.setName("insert");
    ambiguousInsertCall.isMethodCall = true;
    ambiguousInsertCall.mutableArgs() = {makeReceiver("intMap"), intLit, intLit};
    CHECK(primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
              ambiguousInsertCall,
              locals,
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
              {},
              {mapInt.fullPath, mapStr.fullPath},
              inferKind,
              [](const primec::Expr &) { return std::string(); },
              defMap,
              error) == nullptr);
    CHECK(error.find("ambiguous method overload") != std::string::npos);
  };

  runWithInsertionOrder(false);
  runWithInsertionOrder(true);
}

TEST_SUITE_END();
