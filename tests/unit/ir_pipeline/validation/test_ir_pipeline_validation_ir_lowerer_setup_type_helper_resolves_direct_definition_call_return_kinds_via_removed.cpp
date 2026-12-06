#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup type helper rejects removed map alias return-kind fallback") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";
  primec::Definition canonicalContainsDef;
  canonicalContainsDef.fullPath = "/std/collections/map/contains";
  primec::Definition canonicalTryAtDef;
  canonicalTryAtDef.fullPath = "/std/collections/map/tryAt";
  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/map/at";
  defMap.emplace("/std/collections/map/count", &canonicalCountDef);
  defMap.emplace("/std/collections/map/contains", &canonicalContainsDef);
  defMap.emplace("/std/collections/map/tryAt", &canonicalTryAtDef);
  defMap.emplace("/std/collections/map/at", &canonicalAtDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo countInfo;
  countInfo.returnsVoid = false;
  countInfo.returnsArray = false;
  countInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
  infoByPath.emplace("/std/collections/map/count", countInfo);

  primec::ir_lowerer::ReturnInfo containsInfo;
  containsInfo.returnsVoid = false;
  containsInfo.returnsArray = false;
  containsInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
  infoByPath.emplace("/std/collections/map/contains", containsInfo);

  primec::ir_lowerer::ReturnInfo tryAtInfo;
  tryAtInfo.returnsVoid = false;
  tryAtInfo.returnsArray = false;
  tryAtInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/std/collections/map/tryAt", tryAtInfo);

  primec::ir_lowerer::ReturnInfo accessInfo;
  accessInfo.returnsVoid = false;
  accessInfo.returnsArray = false;
  accessInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/std/collections/map/at", accessInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("/map/count");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      countCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr containsCall;
  containsCall.setKind(primec::Expr::Kind::Call);
  containsCall.setName("/map/contains");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      containsCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr tryAtCall;
  tryAtCall.setKind(primec::Expr::Kind::Call);
  tryAtCall.setName("/map/tryAt");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      tryAtCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("/map/at");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      atCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper rejects canonical map count fallback while keeping direct access defs") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition aliasCountDef;
  aliasCountDef.fullPath = "/map/count";
  primec::Definition aliasAtUnsafeDef;
  aliasAtUnsafeDef.fullPath = "/map/at_unsafe";
  defMap.emplace("/map/count", &aliasCountDef);
  defMap.emplace("/map/at_unsafe", &aliasAtUnsafeDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo countInfo;
  countInfo.returnsVoid = false;
  countInfo.returnsArray = false;
  countInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/map/count", countInfo);

  primec::ir_lowerer::ReturnInfo accessInfo;
  accessInfo.returnsVoid = false;
  accessInfo.returnsArray = false;
  accessInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/map/at_unsafe", accessInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("/std/collections/map/count");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      countCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr atUnsafeCall;
  atUnsafeCall.setKind(primec::Expr::Kind::Call);
  atUnsafeCall.setName("/map/at_unsafe");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      atUnsafeCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer setup type helper rejects canonical map contains fallback while keeping direct access defs") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition aliasContainsDef;
  aliasContainsDef.fullPath = "/map/contains";
  primec::Definition aliasAtUnsafeDef;
  aliasAtUnsafeDef.fullPath = "/map/at_unsafe";
  defMap.emplace("/map/contains", &aliasContainsDef);
  defMap.emplace("/map/at_unsafe", &aliasAtUnsafeDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo containsInfo;
  containsInfo.returnsVoid = false;
  containsInfo.returnsArray = false;
  containsInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
  infoByPath.emplace("/map/contains", containsInfo);

  primec::ir_lowerer::ReturnInfo accessInfo;
  accessInfo.returnsVoid = false;
  accessInfo.returnsArray = false;
  accessInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/map/at_unsafe", accessInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr containsCall;
  containsCall.setKind(primec::Expr::Kind::Call);
  containsCall.setName("/std/collections/map/contains");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      containsCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr atUnsafeCall;
  atUnsafeCall.setKind(primec::Expr::Kind::Call);
  atUnsafeCall.setName("/map/at_unsafe");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      atUnsafeCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer setup type helper rejects canonical map tryAt fallback while keeping direct access defs") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition aliasTryAtDef;
  aliasTryAtDef.fullPath = "/map/tryAt";
  primec::Definition aliasAtUnsafeDef;
  aliasAtUnsafeDef.fullPath = "/map/at_unsafe";
  defMap.emplace("/map/tryAt", &aliasTryAtDef);
  defMap.emplace("/map/at_unsafe", &aliasAtUnsafeDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo tryAtInfo;
  tryAtInfo.returnsVoid = false;
  tryAtInfo.returnsArray = false;
  tryAtInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/map/tryAt", tryAtInfo);

  primec::ir_lowerer::ReturnInfo accessInfo;
  accessInfo.returnsVoid = false;
  accessInfo.returnsArray = false;
  accessInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/map/at_unsafe", accessInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr tryAtCall;
  tryAtCall.setKind(primec::Expr::Kind::Call);
  tryAtCall.setName("/std/collections/map/tryAt");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      tryAtCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr atUnsafeCall;
  atUnsafeCall.setKind(primec::Expr::Kind::Call);
  atUnsafeCall.setName("/map/at_unsafe");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      atUnsafeCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer setup type helper prefers canonical direct map count-like return info") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition aliasCountDef;
  aliasCountDef.fullPath = "/map/count";
  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";
  primec::Definition aliasContainsDef;
  aliasContainsDef.fullPath = "/map/contains";
  primec::Definition canonicalContainsDef;
  canonicalContainsDef.fullPath = "/std/collections/map/contains";
  primec::Definition aliasTryAtDef;
  aliasTryAtDef.fullPath = "/map/tryAt";
  primec::Definition canonicalTryAtDef;
  canonicalTryAtDef.fullPath = "/std/collections/map/tryAt";
  defMap.emplace(aliasCountDef.fullPath, &aliasCountDef);
  defMap.emplace(canonicalCountDef.fullPath, &canonicalCountDef);
  defMap.emplace(aliasContainsDef.fullPath, &aliasContainsDef);
  defMap.emplace(canonicalContainsDef.fullPath, &canonicalContainsDef);
  defMap.emplace(aliasTryAtDef.fullPath, &aliasTryAtDef);
  defMap.emplace(canonicalTryAtDef.fullPath, &canonicalTryAtDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  auto makeReturnInfo = [](primec::ir_lowerer::LocalInfo::ValueKind kind) {
    primec::ir_lowerer::ReturnInfo info;
    info.returnsVoid = false;
    info.returnsArray = false;
    info.kind = kind;
    return info;
  };
  infoByPath.emplace(
      "/map/count",
      makeReturnInfo(primec::ir_lowerer::LocalInfo::ValueKind::UInt64));
  infoByPath.emplace(
      "/std/collections/map/count",
      makeReturnInfo(primec::ir_lowerer::LocalInfo::ValueKind::Int32));
  infoByPath.emplace(
      "/map/contains",
      makeReturnInfo(primec::ir_lowerer::LocalInfo::ValueKind::UInt64));
  infoByPath.emplace(
      "/std/collections/map/contains",
      makeReturnInfo(primec::ir_lowerer::LocalInfo::ValueKind::Bool));
  infoByPath.emplace(
      "/map/tryAt",
      makeReturnInfo(primec::ir_lowerer::LocalInfo::ValueKind::Int64));
  infoByPath.emplace(
      "/std/collections/map/tryAt",
      makeReturnInfo(primec::ir_lowerer::LocalInfo::ValueKind::Int32));

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  auto expectExactPathWins = [&](const std::string &callName,
                                 primec::ir_lowerer::LocalInfo::ValueKind expectedKind,
                                 const std::string &resolvedPath) {
    primec::Expr callExpr;
    callExpr.setKind(primec::Expr::Kind::Call);
    callExpr.setName(callName);

    primec::ir_lowerer::LocalInfo::ValueKind kindOut =
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    bool definitionMatched = false;
    CHECK(primec::ir_lowerer::resolveDefinitionCallReturnKind(
        callExpr,
        defMap,
        [&](const primec::Expr &) { return resolvedPath; },
        getReturnInfo,
        false,
        kindOut,
        &definitionMatched));
    CHECK(definitionMatched);
    CHECK(kindOut == expectedKind);
  };

  expectExactPathWins("/map/count",
                      primec::ir_lowerer::LocalInfo::ValueKind::Int32,
                      "/std/collections/map/count");
  expectExactPathWins("/map/contains",
                      primec::ir_lowerer::LocalInfo::ValueKind::Bool,
                      "/std/collections/map/contains");
  expectExactPathWins("/map/tryAt",
                      primec::ir_lowerer::LocalInfo::ValueKind::Int32,
                      "/std/collections/map/tryAt");
}

TEST_CASE("ir lowerer setup type helper rejects canonical map constructor fallback to compatibility defs") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition aliasCtorDef;
  aliasCtorDef.fullPath = "/map/map";
  defMap.emplace("/map/map", &aliasCtorDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo ctorInfo;
  ctorInfo.returnsVoid = false;
  ctorInfo.returnsArray = false;
  ctorInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/map/map", ctorInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr ctorCall;
  ctorCall.setKind(primec::Expr::Kind::Call);
  ctorCall.setName("/std/collections/map/map");
  ctorCall.mutableTemplateArgs() = {"i32", "i32"};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      ctorCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper rejects canonical return-info forwarding when compatibility defs lack return info") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition aliasCountDef;
  aliasCountDef.fullPath = "/vector/count";
  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/vector/count";
  defMap.emplace("/vector/count", &aliasCountDef);
  defMap.emplace("/std/collections/vector/count", &canonicalCountDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
  infoByPath.emplace("/std/collections/vector/count", scalarInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/vector/count");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      callExpr,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      callExpr,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      true,
      kindOut,
      &definitionMatched));
  CHECK(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper skips unmatched direct definition call return kinds") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition directDef;
  directDef.fullPath = "/pkg/value";
  defMap.emplace("/pkg/value", &directDef);

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("value");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  bool definitionMatched = true;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      callExpr,
      defMap,
      [](const primec::Expr &) { return std::string("/pkg/missing"); },
      {},
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  callExpr.isMethodCall = true;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  definitionMatched = true;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      callExpr,
      defMap,
      [](const primec::Expr &) { return std::string("/pkg/value"); },
      {},
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper resolves count call method return kinds") {
  primec::Definition methodDef;
  methodDef.fullPath = "/array/count";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/array/count", scalarInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("count");
  countCall.mutableArgs().push_back(receiverExpr);

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      countCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&methodDef](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return &methodDef; },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      countCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&methodDef](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return &methodDef; },
      getReturnInfo,
      true,
      kindOut,
      &methodResolved));
  CHECK(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper defers bare access call method return kinds") {
  primec::Definition atDef;
  atDef.fullPath = "/array/at";
  primec::Definition atUnsafeDef;
  atUnsafeDef.fullPath = "/array/at_unsafe";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/array/at", scalarInfo);
  infoByPath.emplace("/array/at_unsafe", scalarInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("at");
  atCall.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&atDef](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return &atDef; },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr atUnsafeCall = atCall;
  atUnsafeCall.setName("at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atUnsafeCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&atUnsafeDef](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return &atUnsafeDef; },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_SUITE_END();
