#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup type helper rejects wrapper string slash-method access primitive fallback") {
  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr wrapTextCall;
  wrapTextCall.setKind(primec::Expr::Kind::Call);
  wrapTextCall.setName("wrapText");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.isMethodCall = true;
  receiverCall.setName("/std/collections/vector/at");
  receiverCall.mutableArgs() = {wrapTextCall, indexExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  auto inferExprKind = [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "wrapText") {
      return primec::ir_lowerer::LocalInfo::ValueKind::String;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  auto resolveExprPath = [](const primec::Expr &expr) {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "wrapText") {
      return std::string("/wrapText");
    }
    return expr.name();
  };

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      inferExprKind,
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method: /string/at");

  receiverCall.setName("/vector/at_unsafe");
  methodCall.mutableArgs() = {receiverCall};
  error.clear();
  resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      inferExprKind,
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK_FALSE(error.empty());
}

TEST_CASE("ir lowerer setup type helper prefers graph facts for indexed string receivers") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr textExpr;
  textExpr.setKind(primec::Expr::Kind::Name);
  textExpr.setName("text");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("at");
  receiverCall.mutableArgs() = {textExpr, indexExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  primec::ir_lowerer::LocalMap staleLocals;
  primec::ir_lowerer::LocalInfo staleStringInfo;
  staleStringInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleStringInfo.valueKind = ValueKind::String;
  staleLocals.emplace("text", staleStringInfo);

  const auto noMethodClassifier = [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
    return false;
  };
  const auto resolveExprPath = [](const primec::Expr &expr) { return expr.name(); };

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      staleLocals,
      noMethodClassifier,
      noMethodClassifier,
      noMethodClassifier,
      {},
      {},
      [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
        return expr.kind() == primec::Expr::Kind::Name && expr.name() == "text"
                   ? ValueKind::Int64
                   : ValueKind::Unknown;
      },
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK_FALSE(error.empty());

  error.clear();
  resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      noMethodClassifier,
      noMethodClassifier,
      noMethodClassifier,
      {},
      {},
      [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
        return expr.kind() == primec::Expr::Kind::Name && expr.name() == "text"
                   ? ValueKind::String
                   : ValueKind::Unknown;
      },
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == &i32TagDef);
  CHECK(error.empty());

  error.clear();
  resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      staleLocals,
      noMethodClassifier,
      noMethodClassifier,
      noMethodClassifier,
      {},
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return ValueKind::Unknown;
      },
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == &i32TagDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper keeps parser-shaped canonical vector receiver routed diagnostics") {
  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  valuesLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("values", valuesLocal);

  auto inferExprKind = [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &localsIn) {
    primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (primec::ir_lowerer::resolveMethodCallReturnKind(
            expr,
            localsIn,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return nullptr; },
            {},
            {},
            false,
            kindOut,
            nullptr)) {
      return kindOut;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  auto resolveExprPath = [](const primec::Expr &expr) {
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return expr.name();
  };

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("at");
  receiverCall.setNamespacePrefix("/std/collections/vector");
  receiverCall.isMethodCall = true;
  receiverCall.mutableArgs() = {valuesExpr, indexExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  std::string error;
  const primec::Definition *resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      inferExprKind,
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method: /std/collections/vector/at");

  receiverCall.setName("capacity");
  receiverCall.mutableArgs() = {valuesExpr};
  methodCall.mutableArgs() = {receiverCall};
  error.clear();
  resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      inferExprKind,
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method: /std/collections/vector/capacity");
}

TEST_CASE("ir lowerer setup type helper keeps reject diagnostics for explicit slash-method map access receivers") {
  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("/std/collections/map/at");
  receiverCall.isMethodCall = true;
  receiverCall.mutableArgs() = {valuesExpr, keyExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  valuesLocal.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("values", valuesLocal);

  auto inferExprKind = [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &localsIn) {
    primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (primec::ir_lowerer::resolveMethodCallReturnKind(
            expr,
            localsIn,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return nullptr; },
            {},
            {},
            false,
            kindOut,
            nullptr)) {
      return kindOut;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  std::string error;
  const primec::Definition *resolved =
      primec::validation_test_support::resolveMethodCallNoClassifiers(
          methodCall,
          locals,
          inferExprKind,
          [](const primec::Expr &expr) { return expr.name(); },
          {},
          defMap,
          error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method target for tag");
}

TEST_CASE("ir lowerer setup type helper rejects array compatibility slash-method vector access primitive fallback") {
  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("/array/at");
  receiverCall.isMethodCall = true;
  receiverCall.mutableArgs() = {valuesExpr, indexExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("values", valuesLocal);

  auto inferExprKind = [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &localsIn) {
    primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (primec::ir_lowerer::resolveMethodCallReturnKind(
            expr,
            localsIn,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return nullptr; },
            {},
            {},
            false,
            kindOut,
            nullptr)) {
      return kindOut;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  std::string error;
  const primec::Definition *resolved =
      primec::validation_test_support::resolveMethodCallNoClassifiers(
          methodCall,
          locals,
          inferExprKind,
          [](const primec::Expr &expr) { return expr.name(); },
          {},
          defMap,
          error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method target for tag");

  receiverCall.setName("/array/at_unsafe");
  methodCall.mutableArgs() = {receiverCall};
  error.clear();
  resolved = primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      inferExprKind,
      [](const primec::Expr &expr) { return expr.name(); },
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method target for tag");
}

TEST_CASE("ir lowerer setup type helper preserves wrapper vector slash-method count diagnostics") {
  primec::Definition wrapVectorDef;
  wrapVectorDef.fullPath = "/wrapVector";
  primec::Transform returnVector;
  returnVector.name = "return";
  returnVector.templateArgs = {"vector<i32>"};
  wrapVectorDef.transforms.push_back(returnVector);

  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {wrapVectorDef.fullPath, &wrapVectorDef},
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr wrapVectorCall;
  wrapVectorCall.setKind(primec::Expr::Kind::Call);
  wrapVectorCall.setName("wrapVector");

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("/vector/count");
  receiverCall.isMethodCall = true;
  receiverCall.mutableArgs() = {wrapVectorCall};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  auto resolveExprPath = [](const primec::Expr &expr) {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "wrapVector") {
      return std::string("/wrapVector");
    }
    return expr.name();
  };

  auto inferExprKind = [&](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &localsIn) {
    primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (primec::ir_lowerer::resolveMethodCallReturnKind(
            expr,
            localsIn,
            [&](const primec::Expr &candidate, const primec::ir_lowerer::LocalMap &candidateLocals) {
              std::string nestedError;
              return primec::validation_test_support::resolveMethodCallNoClassifiers(
      candidate,
      candidateLocals,
      {},
                  resolveExprPath,
                  {},
                  defMap,
                  nestedError);
            },
            {},
            {},
            false,
            kindOut,
            nullptr)) {
      return kindOut;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      inferExprKind,
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method target for tag");
}

TEST_CASE("ir lowerer setup type helper keeps reject diagnostics for wrapper-returned explicit slash-method map access") {
  primec::Definition wrapMapDef;
  wrapMapDef.fullPath = "/wrapMap";
  primec::Transform returnMap;
  returnMap.name = "return";
  returnMap.templateArgs = {"map<i32, i32>"};
  wrapMapDef.transforms.push_back(returnMap);

  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {wrapMapDef.fullPath, &wrapMapDef},
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr wrapMapCall;
  wrapMapCall.setKind(primec::Expr::Kind::Call);
  wrapMapCall.setName("wrapMap");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("/std/collections/map/at");
  receiverCall.isMethodCall = true;
  receiverCall.mutableArgs() = {wrapMapCall, keyExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  auto resolveExprPath = [](const primec::Expr &expr) {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "wrapMap") {
      return std::string("/wrapMap");
    }
    return expr.name();
  };

  auto inferExprKind = [&](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &localsIn) {
    primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (primec::ir_lowerer::resolveMethodCallReturnKind(
            expr,
            localsIn,
            [&](const primec::Expr &candidate, const primec::ir_lowerer::LocalMap &candidateLocals) {
              std::string nestedError;
              return primec::validation_test_support::resolveMethodCallNoClassifiers(
      candidate,
      candidateLocals,
      {},
                  resolveExprPath,
                  {},
                  defMap,
                  nestedError);
            },
            {},
            {},
            false,
            kindOut,
            nullptr)) {
      return kindOut;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      inferExprKind,
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method target for tag");
}

TEST_CASE("ir lowerer setup type helper keeps reject diagnostics for explicit map tryAt receivers") {
  primec::Definition canonicalTryAtDef;
  canonicalTryAtDef.fullPath = "/std/collections/map/tryAt";
  canonicalTryAtDef.namespacePrefix = "/std/collections/map";
  primec::Transform returnResult;
  returnResult.name = "return";
  returnResult.templateArgs = {"/pkg/CanonicalResult"};
  canonicalTryAtDef.transforms.push_back(returnResult);

  primec::Definition resultTagDef;
  resultTagDef.fullPath = "/pkg/CanonicalResult/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {canonicalTryAtDef.fullPath, &canonicalTryAtDef},
      {resultTagDef.fullPath, &resultTagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("/map/tryAt");
  receiverCall.mutableArgs() = {valuesExpr, keyExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  std::string error;
  const primec::Definition *resolved =
      primec::validation_test_support::resolveMethodCallNoClassifiers(
          methodCall,
          locals,
          [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::Expr &expr) { return expr.name(); },
          {},
          defMap,
          error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method target for tag");
}

TEST_CASE("ir lowerer setup type helper resolves explicit map count and contains receivers by inferred kind") {
  primec::Definition intTagDef;
  intTagDef.fullPath = "/i32/tag";
  primec::Definition boolTagDef;
  boolTagDef.fullPath = "/bool/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {intTagDef.fullPath, &intTagDef},
      {boolTagDef.fullPath, &boolTagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  valuesLocal.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("values", valuesLocal);

  auto expectCurrentBehavior = [&](const char *receiverName, primec::ir_lowerer::LocalInfo::ValueKind inferredKind) {
    const std::string receiverNameStr = receiverName;
    primec::Expr receiverCall;
    receiverCall.setKind(primec::Expr::Kind::Call);
    receiverCall.setName(receiverName);
    receiverCall.mutableArgs() = {valuesExpr};
    if (receiverNameStr.find("contains") != std::string::npos) {
      receiverCall.mutableArgs().push_back(keyExpr);
    }

    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName("tag");
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverCall};

    std::string error;
    const primec::Definition *resolved =
        primec::validation_test_support::resolveMethodCallNoClassifiers(
            methodCall,
            locals,
            [&](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
              return expr.kind() == primec::Expr::Kind::Call && expr.name() == receiverName
                         ? inferredKind
                         : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::Expr &expr) { return expr.name(); },
            {},
            defMap,
            error);
    const primec::Definition *expected =
        inferredKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool ? &boolTagDef : &intTagDef;
    INFO(receiverNameStr);
    CHECK(resolved == expected);
    CHECK(error.empty());
  };

  expectCurrentBehavior("/map/count", primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  expectCurrentBehavior("/std/collections/map/count", primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  expectCurrentBehavior("/map/contains", primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  expectCurrentBehavior("/std/collections/map/contains", primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer setup type helper keeps explicit map count and contains receiver same-path precedence") {
  primec::Definition aliasCountDef;
  aliasCountDef.fullPath = "/map/count";
  aliasCountDef.namespacePrefix = "/map";
  primec::Transform returnAliasCount;
  returnAliasCount.name = "return";
  returnAliasCount.templateArgs = {"/pkg/AliasCountResult"};
  aliasCountDef.transforms.push_back(returnAliasCount);

  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";
  canonicalCountDef.namespacePrefix = "/std/collections/map";
  primec::Transform returnCanonicalCount;
  returnCanonicalCount.name = "return";
  returnCanonicalCount.templateArgs = {"/pkg/CanonicalCountResult"};
  canonicalCountDef.transforms.push_back(returnCanonicalCount);

  primec::Definition aliasContainsDef;
  aliasContainsDef.fullPath = "/map/contains";
  aliasContainsDef.namespacePrefix = "/map";
  primec::Transform returnAliasContains;
  returnAliasContains.name = "return";
  returnAliasContains.templateArgs = {"/pkg/AliasContainsResult"};
  aliasContainsDef.transforms.push_back(returnAliasContains);

  primec::Definition canonicalContainsDef;
  canonicalContainsDef.fullPath = "/std/collections/map/contains";
  canonicalContainsDef.namespacePrefix = "/std/collections/map";
  primec::Transform returnCanonicalContains;
  returnCanonicalContains.name = "return";
  returnCanonicalContains.templateArgs = {"/pkg/CanonicalContainsResult"};
  canonicalContainsDef.transforms.push_back(returnCanonicalContains);

  primec::Definition aliasCountTagDef;
  aliasCountTagDef.fullPath = "/pkg/AliasCountResult/tag";
  primec::Definition canonicalCountTagDef;
  canonicalCountTagDef.fullPath = "/pkg/CanonicalCountResult/tag";
  primec::Definition aliasContainsTagDef;
  aliasContainsTagDef.fullPath = "/pkg/AliasContainsResult/tag";
  primec::Definition canonicalContainsTagDef;
  canonicalContainsTagDef.fullPath = "/pkg/CanonicalContainsResult/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {aliasCountDef.fullPath, &aliasCountDef},
      {canonicalCountDef.fullPath, &canonicalCountDef},
      {aliasContainsDef.fullPath, &aliasContainsDef},
      {canonicalContainsDef.fullPath, &canonicalContainsDef},
      {aliasCountTagDef.fullPath, &aliasCountTagDef},
      {canonicalCountTagDef.fullPath, &canonicalCountTagDef},
      {aliasContainsTagDef.fullPath, &aliasContainsTagDef},
      {canonicalContainsTagDef.fullPath, &canonicalContainsTagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  auto expectResolvedTag = [&](const char *receiverName, const primec::Definition *expectedTagDef) {
    const std::string receiverNameStr = receiverName;
    primec::Expr receiverCall;
    receiverCall.setKind(primec::Expr::Kind::Call);
    receiverCall.setName(receiverName);
    receiverCall.mutableArgs() = {valuesExpr};
    if (receiverNameStr.find("contains") != std::string::npos) {
      receiverCall.mutableArgs().push_back(keyExpr);
    }

    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName("tag");
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverCall};

    std::string error;
    const primec::Definition *resolved =
        primec::validation_test_support::resolveMethodCallNoClassifiers(
            methodCall,
            locals,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::Expr &expr) { return expr.name(); },
            {},
            defMap,
            error);
    CHECK(resolved == expectedTagDef);
    CHECK(error.empty());
  };

  expectResolvedTag("/map/count", &aliasCountTagDef);
  expectResolvedTag("/std/collections/map/count", &canonicalCountTagDef);
  expectResolvedTag("/map/contains", &aliasContainsTagDef);
  expectResolvedTag("/std/collections/map/contains", &canonicalContainsTagDef);
}

TEST_CASE("ir lowerer setup type helper rejects bare map method receiver canonical fallback") {
  auto expectReject = [](const std::string &methodName) {
    primec::Definition aliasDef;
    aliasDef.fullPath = "/map/" + methodName;
    aliasDef.namespacePrefix = "/map";
    primec::Transform returnAliasResult;
    returnAliasResult.name = "return";
    returnAliasResult.templateArgs = {"/pkg/AliasResult"};
    aliasDef.transforms.push_back(returnAliasResult);

    primec::Definition canonicalDef;
    canonicalDef.fullPath = "/std/collections/map/" + methodName;
    canonicalDef.namespacePrefix = "/std/collections/map";
    primec::Transform returnCanonicalResult;
    returnCanonicalResult.name = "return";
    returnCanonicalResult.templateArgs = {"/pkg/CanonicalResult"};
    canonicalDef.transforms.push_back(returnCanonicalResult);

    primec::Definition aliasTagDef;
    aliasTagDef.fullPath = "/pkg/AliasResult/tag";
    primec::Definition canonicalTagDef;
    canonicalTagDef.fullPath = "/pkg/CanonicalResult/tag";
    const std::unordered_map<std::string, const primec::Definition *> defMap = {
        {aliasDef.fullPath, &aliasDef},
        {canonicalDef.fullPath, &canonicalDef},
        {aliasTagDef.fullPath, &aliasTagDef},
        {canonicalTagDef.fullPath, &canonicalTagDef},
    };

    primec::Expr valuesExpr;
    valuesExpr.setKind(primec::Expr::Kind::Name);
    valuesExpr.setName("values");

    primec::Expr keyExpr;
    keyExpr.setKind(primec::Expr::Kind::Literal);
    keyExpr.intWidth = 32;
    keyExpr.setLiteralValue(1);

    primec::Expr receiverCall;
    receiverCall.setKind(primec::Expr::Kind::Call);
    receiverCall.setName(methodName);
    receiverCall.isMethodCall = true;
    receiverCall.mutableArgs() = {valuesExpr, keyExpr};

    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName("tag");
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverCall};

    primec::ir_lowerer::LocalMap locals;
    primec::ir_lowerer::LocalInfo valuesLocal;
    valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
    locals.emplace("values", valuesLocal);

    std::string error;
    const primec::Definition *resolved =
        primec::validation_test_support::resolveMethodCallNoClassifiers(
            methodCall,
            locals,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::Expr &expr) { return expr.name(); },
            {},
            defMap,
            error);
    CHECK(resolved == nullptr);
    CHECK(error == "unknown method target for tag");
  };

  expectReject("contains");
  expectReject("tryAt");
}

TEST_CASE("ir lowerer setup type helper rejects bare map method receiver alias fallback") {
  auto expectReject = [](const std::string &methodName) {
    primec::Definition aliasDef;
    aliasDef.fullPath = "/map/" + methodName;
    aliasDef.namespacePrefix = "/map";
    primec::Transform returnAliasResult;
    returnAliasResult.name = "return";
    returnAliasResult.templateArgs = {"/pkg/AliasResult"};
    aliasDef.transforms.push_back(returnAliasResult);

    primec::Definition aliasTagDef;
    aliasTagDef.fullPath = "/pkg/AliasResult/tag";
    const std::unordered_map<std::string, const primec::Definition *> defMap = {
        {aliasDef.fullPath, &aliasDef},
        {aliasTagDef.fullPath, &aliasTagDef},
    };

    primec::Expr valuesExpr;
    valuesExpr.setKind(primec::Expr::Kind::Name);
    valuesExpr.setName("values");

    primec::Expr keyExpr;
    keyExpr.setKind(primec::Expr::Kind::Literal);
    keyExpr.intWidth = 32;
    keyExpr.setLiteralValue(1);

    primec::Expr receiverCall;
    receiverCall.setKind(primec::Expr::Kind::Call);
    receiverCall.setName(methodName);
    receiverCall.isMethodCall = true;
    receiverCall.mutableArgs() = {valuesExpr, keyExpr};

    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName("tag");
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverCall};

    primec::ir_lowerer::LocalMap locals;
    primec::ir_lowerer::LocalInfo valuesLocal;
    valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
    locals.emplace("values", valuesLocal);

    std::string error;
    const primec::Definition *resolved =
        primec::validation_test_support::resolveMethodCallNoClassifiers(
            methodCall,
            locals,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::Expr &expr) { return expr.name(); },
            {},
            defMap,
            error);
    CHECK(resolved == nullptr);
    CHECK(error == "unknown method target for tag");
  };

  expectReject("contains");
  expectReject("tryAt");
}

TEST_CASE("ir lowerer setup type helper keeps explicit map tryAt receiver alias precedence") {
  primec::Definition aliasTryAtDef;
  aliasTryAtDef.fullPath = "/map/tryAt";
  aliasTryAtDef.namespacePrefix = "/map";
  primec::Transform returnAliasResult;
  returnAliasResult.name = "return";
  returnAliasResult.templateArgs = {"/pkg/AliasResult"};
  aliasTryAtDef.transforms.push_back(returnAliasResult);

  primec::Definition canonicalTryAtDef;
  canonicalTryAtDef.fullPath = "/std/collections/map/tryAt";
  canonicalTryAtDef.namespacePrefix = "/std/collections/map";
  primec::Transform returnCanonicalResult;
  returnCanonicalResult.name = "return";
  returnCanonicalResult.templateArgs = {"/pkg/CanonicalResult"};
  canonicalTryAtDef.transforms.push_back(returnCanonicalResult);

  primec::Definition aliasTagDef;
  aliasTagDef.fullPath = "/pkg/AliasResult/tag";
  primec::Definition canonicalTagDef;
  canonicalTagDef.fullPath = "/pkg/CanonicalResult/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {aliasTryAtDef.fullPath, &aliasTryAtDef},
      {canonicalTryAtDef.fullPath, &canonicalTryAtDef},
      {aliasTagDef.fullPath, &aliasTagDef},
      {canonicalTagDef.fullPath, &canonicalTagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("/map/tryAt");
  receiverCall.mutableArgs() = {valuesExpr, keyExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  std::string error;
  const primec::Definition *resolved =
      primec::validation_test_support::resolveMethodCallNoClassifiers(
          methodCall,
          locals,
          [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::Expr &expr) { return expr.name(); },
          {},
          defMap,
          error);
  CHECK(resolved == &aliasTagDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper resolves dereferenced indexed variadic map receivers") {
  primec::Definition containsDef;
  containsDef.fullPath = "/std/collections/map/contains";
  primec::Definition atUnsafeDef;
  atUnsafeDef.fullPath = "/std/collections/map/at_unsafe";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {containsDef.fullPath, &containsDef},
      {atUnsafeDef.fullPath, &atUnsafeDef},
  };

  auto makeMethodCall = [](const std::string &packName,
                           const std::string &methodName,
                           int64_t keyValue) {
    primec::Expr packNameExpr;
    packNameExpr.setKind(primec::Expr::Kind::Name);
    packNameExpr.setName(packName);

    primec::Expr indexExpr;
    indexExpr.setKind(primec::Expr::Kind::Literal);
    indexExpr.intWidth = 32;
    indexExpr.setLiteralValue(0);

    primec::Expr accessExpr;
    accessExpr.setKind(primec::Expr::Kind::Call);
    accessExpr.setName("at");
    accessExpr.mutableArgs() = {packNameExpr, indexExpr};

    primec::Expr derefExpr;
    derefExpr.setKind(primec::Expr::Kind::Call);
    derefExpr.setName("dereference");
    derefExpr.mutableArgs() = {accessExpr};

    primec::Expr keyExpr;
    keyExpr.setKind(primec::Expr::Kind::Literal);
    keyExpr.intWidth = 32;
    keyExpr.setLiteralValue(keyValue);

    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {derefExpr, keyExpr};
    return methodCall;
  };

  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo borrowedPackInfo;
  borrowedPackInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  borrowedPackInfo.isArgsPack = true;
  borrowedPackInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  borrowedPackInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  borrowedPackInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("mapRefs", borrowedPackInfo);

  primec::ir_lowerer::LocalInfo pointerPackInfo;
  pointerPackInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  pointerPackInfo.isArgsPack = true;
  pointerPackInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerPackInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  pointerPackInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("mapPtrs", pointerPackInfo);

  auto resolveExprPath = [](const primec::Expr &expr) { return expr.name(); };
  auto isNever = [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; };

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      makeMethodCall("mapRefs", "contains", 11),
      locals,
      isNever,
      isNever,
      isNever,
      {},
      {},
      {},
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == &containsDef);
  CHECK(error.empty());

  error.clear();
  resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      makeMethodCall("mapPtrs", "at_unsafe", 11),
      locals,
      isNever,
      isNever,
      isNever,
      {},
      {},
      {},
      resolveExprPath,
      {},
      defMap,
      error);
  CHECK(resolved == &atUnsafeDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup inference helper ignores wrapper-returned slash-method map access kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::Expr wrapMapCall;
  wrapMapCall.setKind(primec::Expr::Kind::Call);
  wrapMapCall.setName("wrapMap");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.isMethodCall = true;
  accessExpr.setName("/std/collections/map/at");
  accessExpr.mutableArgs() = {wrapMapCall, keyExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  auto resolveWrapMapKind = [](const primec::Expr &candidate,
                               const primec::ir_lowerer::LocalMap &,
                               primec::ir_lowerer::LocalInfo::ValueKind &candidateKindOut) {
    if (candidate.kind() != primec::Expr::Kind::Call || candidate.name() != "wrapMap") {
      return false;
    }
    candidateKindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    return true;
  };

  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
            kindOut,
            resolveWrapMapKind) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("/std/collections/map/at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
            kindOut,
            resolveWrapMapKind) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper ignores wrapper-returned canonical map access int32 kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::Expr wrapMapCall;
  wrapMapCall.setKind(primec::Expr::Kind::Call);
  wrapMapCall.setName("wrapMap");

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("/std/collections/map/at");
  accessExpr.mutableArgs() = {wrapMapCall, keyExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  auto resolveWrapMapKind = [](const primec::Expr &candidate,
                               const primec::ir_lowerer::LocalMap &,
                               primec::ir_lowerer::LocalInfo::ValueKind &candidateKindOut) {
    if (candidate.kind() != primec::Expr::Kind::Call || candidate.name() != "wrapMap") {
      return false;
    }
    candidateKindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    return true;
  };

  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
            kindOut,
            resolveWrapMapKind) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("/std/collections/map/at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
            kindOut,
            resolveWrapMapKind) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_SUITE_END();
