#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup type helper rejects canonical map access fallback to compatibility defs") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::Definition aliasAtDef;
  aliasAtDef.fullPath = "/map/at";
  primec::Definition aliasAtUnsafeDef;
  aliasAtUnsafeDef.fullPath = "/map/at_unsafe";
  defMap.emplace("/map/at", &aliasAtDef);
  defMap.emplace("/map/at_unsafe", &aliasAtUnsafeDef);

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo accessInfo;
  accessInfo.returnsVoid = false;
  accessInfo.returnsArray = false;
  accessInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/map/at", accessInfo);
  infoByPath.emplace("/map/at_unsafe", accessInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("/std/collections/map/at");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool definitionMatched = false;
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

  primec::Expr atUnsafeCall;
  atUnsafeCall.setKind(primec::Expr::Kind::Call);
  atUnsafeCall.setName("/std/collections/map/at_unsafe");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  definitionMatched = false;
  CHECK_FALSE(primec::ir_lowerer::resolveDefinitionCallReturnKind(
      atUnsafeCall,
      defMap,
      [](const primec::Expr &expr) { return expr.name(); },
      getReturnInfo,
      false,
      kindOut,
      &definitionMatched));
  CHECK_FALSE(definitionMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper rejects explicit map access aliases through canonical defs") {
  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";
  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/map/at";
  primec::Definition canonicalAtUnsafeDef;
  canonicalAtUnsafeDef.fullPath = "/std/collections/map/at_unsafe";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo countInfo;
  countInfo.returnsVoid = false;
  countInfo.returnsArray = false;
  countInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace(canonicalCountDef.fullPath, countInfo);

  primec::ir_lowerer::ReturnInfo accessInfo;
  accessInfo.returnsVoid = false;
  accessInfo.returnsArray = false;
  accessInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace(canonicalAtDef.fullPath, accessInfo);
  infoByPath.emplace(canonicalAtUnsafeDef.fullPath, accessInfo);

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

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;

  primec::Expr aliasCountCall;
  aliasCountCall.setKind(primec::Expr::Kind::Call);
  aliasCountCall.setName("/map/count");
  aliasCountCall.mutableArgs() = {receiverExpr};

  int aliasCountResolveCalls = 0;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      aliasCountCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++aliasCountResolveCalls;
        CHECK(methodExpr.isMethodCall);
        CHECK(methodExpr.name() == "/map/count");
        return &canonicalCountDef;
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(aliasCountResolveCalls == 0);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  methodResolved = false;
  primec::Expr aliasAtCall;
  aliasAtCall.setKind(primec::Expr::Kind::Call);
  aliasAtCall.setName("/map/at");
  aliasAtCall.mutableArgs() = {receiverExpr, keyExpr};

  int aliasAtResolveCalls = 0;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      aliasAtCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++aliasAtResolveCalls;
        CHECK(methodExpr.isMethodCall);
        CHECK(methodExpr.name() == "/map/at");
        return &canonicalAtDef;
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(aliasAtResolveCalls == 0);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  methodResolved = false;
  primec::Expr aliasAtUnsafeCall;
  aliasAtUnsafeCall.setKind(primec::Expr::Kind::Call);
  aliasAtUnsafeCall.setName("/map/at_unsafe");
  aliasAtUnsafeCall.mutableArgs() = {receiverExpr, keyExpr};

  int aliasAtUnsafeResolveCalls = 0;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      aliasAtUnsafeCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++aliasAtUnsafeResolveCalls;
        CHECK(methodExpr.isMethodCall);
        CHECK(methodExpr.name() == "/map/at_unsafe");
        return &canonicalAtUnsafeDef;
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(aliasAtUnsafeResolveCalls == 0);
}

TEST_CASE("ir lowerer setup type helper defers reordered positional bare access calls") {
  primec::Definition atUnsafeDef;
  atUnsafeDef.fullPath = "/map/at_unsafe";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/map/at_unsafe", scalarInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::StringLiteral);
  keyExpr.setStringValue("only");
  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr atUnsafeCall;
  atUnsafeCall.setKind(primec::Expr::Kind::Call);
  atUnsafeCall.setName("at_unsafe");
  atUnsafeCall.mutableArgs() = {keyExpr, receiverExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapLocal;
  mapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("items", mapLocal);

  int resolveCalls = 0;
  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atUnsafeCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++resolveCalls;
        if (!methodExpr.isMethodCall || methodExpr.args().empty()) {
          return static_cast<const primec::Definition *>(nullptr);
        }
        if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
            methodExpr.args().front().name() == "items") {
          return &atUnsafeDef;
        }
        return static_cast<const primec::Definition *>(nullptr);
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(resolveCalls == 0);
}

TEST_CASE("ir lowerer setup type helper defers reordered bare access graph facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Definition atUnsafeDef;
  atUnsafeDef.fullPath = "/map/at_unsafe";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = ValueKind::Int64;
  infoByPath.emplace("/map/at_unsafe", scalarInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Name);
  keyExpr.setName("key");
  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr atUnsafeCall;
  atUnsafeCall.setKind(primec::Expr::Kind::Call);
  atUnsafeCall.setName("at_unsafe");
  atUnsafeCall.mutableArgs() = {keyExpr, receiverExpr};

  primec::ir_lowerer::LocalMap staleLocals;
  primec::ir_lowerer::LocalInfo staleStringInfo;
  staleStringInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleStringInfo.valueKind = ValueKind::String;
  staleLocals.emplace("key", staleStringInfo);
  primec::ir_lowerer::LocalInfo mapLocal;
  mapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleLocals.emplace("items", mapLocal);

  const auto noCountClassifier = [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
    return false;
  };

  int resolveCalls = 0;
  ValueKind kindOut = ValueKind::Unknown;
  bool methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atUnsafeCall,
      staleLocals,
      noCountClassifier,
      noCountClassifier,
      [&](const primec::Expr &methodExpr,
          const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++resolveCalls;
        if (!methodExpr.isMethodCall || methodExpr.args().empty()) {
          return nullptr;
        }
        if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
            methodExpr.args().front().name() == "items") {
          return &atUnsafeDef;
        }
        return nullptr;
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved,
      [](const primec::Expr &candidate, const primec::ir_lowerer::LocalMap &) {
        return candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "key"
                   ? ValueKind::Int64
                   : ValueKind::Unknown;
      }));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == ValueKind::Unknown);
  CHECK(resolveCalls == 0);

  kindOut = ValueKind::Unknown;
  methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atUnsafeCall,
      staleLocals,
      noCountClassifier,
      noCountClassifier,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        return nullptr;
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved,
      [](const primec::Expr &candidate, const primec::ir_lowerer::LocalMap &) {
        return candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "key"
                   ? ValueKind::String
                   : ValueKind::Unknown;
      }));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == ValueKind::Unknown);

  kindOut = ValueKind::Unknown;
  methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atUnsafeCall,
      staleLocals,
      noCountClassifier,
      noCountClassifier,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        return nullptr;
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return ValueKind::Unknown;
      }));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper defers positional bare access calls") {
  primec::Definition atDef;
  atDef.fullPath = "/map/at";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/map/at", scalarInfo);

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
  primec::Expr fallbackReceiverExpr;
  fallbackReceiverExpr.setKind(primec::Expr::Kind::Name);
  fallbackReceiverExpr.setName("fallback");

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("at");
  atCall.mutableArgs() = {receiverExpr, fallbackReceiverExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapLocal;
  mapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("items", mapLocal);
  locals.emplace("fallback", mapLocal);

  int resolveCalls = 0;
  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++resolveCalls;
        if (!methodExpr.isMethodCall || methodExpr.args().empty()) {
          return static_cast<const primec::Definition *>(nullptr);
        }
        if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
            methodExpr.args().front().name() == "fallback") {
          return &atDef;
        }
        return static_cast<const primec::Definition *>(nullptr);
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(resolveCalls == 0);
}

TEST_CASE("ir lowerer setup type helper defers reordered named bare access calls") {
  primec::Definition atUnsafeDef;
  atUnsafeDef.fullPath = "/map/at_unsafe";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/map/at_unsafe", scalarInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::StringLiteral);
  keyExpr.setStringValue("only");
  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("items");

  primec::Expr atUnsafeCall;
  atUnsafeCall.setKind(primec::Expr::Kind::Call);
  atUnsafeCall.setName("at_unsafe");
  atUnsafeCall.mutableArgs() = {keyExpr, receiverExpr};
  atUnsafeCall.mutableArgNames() = {std::string("key"), std::string("values")};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapLocal;
  mapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("items", mapLocal);

  int resolveCalls = 0;
  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atUnsafeCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++resolveCalls;
        if (!methodExpr.isMethodCall || methodExpr.args().empty()) {
          return static_cast<const primec::Definition *>(nullptr);
        }
        if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
            methodExpr.args().front().name() == "items") {
          return &atUnsafeDef;
        }
        return static_cast<const primec::Definition *>(nullptr);
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(resolveCalls == 0);
}

TEST_CASE("ir lowerer setup type helper defers labeled named bare access calls") {
  primec::Definition atDef;
  atDef.fullPath = "/map/at";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/map/at", scalarInfo);

  auto getReturnInfo = [&infoByPath](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    auto it = infoByPath.find(path);
    if (it == infoByPath.end()) {
      return false;
    }
    out = it->second;
    return true;
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");
  primec::Expr fallbackExpr;
  fallbackExpr.setKind(primec::Expr::Kind::Name);
  fallbackExpr.setName("fallback");

  primec::Expr atCall;
  atCall.setKind(primec::Expr::Kind::Call);
  atCall.setName("at");
  atCall.mutableArgs() = {valuesExpr, fallbackExpr};
  atCall.mutableArgNames() = {std::string("values"), std::string("index")};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo leadingMapInfo;
  leadingMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  leadingMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("values", leadingMapInfo);

  primec::ir_lowerer::LocalInfo fallbackMapInfo;
  fallbackMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  fallbackMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("fallback", fallbackMapInfo);

  int resolveCalls = 0;
  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      atCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
        ++resolveCalls;
        if (!methodExpr.isMethodCall || methodExpr.args().empty()) {
          return static_cast<const primec::Definition *>(nullptr);
        }
        if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
            methodExpr.args().front().name() == "fallback") {
          return &atDef;
        }
        return static_cast<const primec::Definition *>(nullptr);
      },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(resolveCalls == 0);
}

TEST_CASE("ir lowerer setup type helper resolves canonical soa get/ref call method return kinds") {
  primec::Definition getDef;
  getDef.fullPath = "/std/collections/soa/get";
  primec::Definition refDef;
  refDef.fullPath = "/std/collections/soa/ref";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  infoByPath.emplace("/std/collections/soa/get", scalarInfo);
  infoByPath.emplace("/std/collections/soa/ref", scalarInfo);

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
  receiverExpr.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);

  primec::Expr getCall;
  getCall.setKind(primec::Expr::Kind::Call);
  getCall.setName("get");
  getCall.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      getCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&getDef](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return &getDef; },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr refCall = getCall;
  refCall.setName("ref");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  methodResolved = false;
  CHECK(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      refCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&refDef](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return &refDef; },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer setup type helper resolves soa field call method return kinds") {
  primec::Definition fieldDef;
  fieldDef.fullPath = "/soa/x";

  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> infoByPath;
  primec::ir_lowerer::ReturnInfo scalarInfo;
  scalarInfo.returnsVoid = false;
  scalarInfo.returnsArray = false;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  infoByPath.emplace("/soa/x", scalarInfo);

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
  receiverExpr.setName("values");

  primec::Expr fieldCall;
  fieldCall.setKind(primec::Expr::Kind::Call);
  fieldCall.setName("x");
  fieldCall.mutableArgs() = {receiverExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  valuesLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  valuesLocal.isSoaVector = true;
  locals.emplace("values", valuesLocal);

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  bool methodResolved = false;
  CHECK(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      fieldCall,
      locals,
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [&fieldDef](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return &fieldDef; },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  methodResolved = true;
  CHECK_FALSE(primec::ir_lowerer::resolveCountMethodCallReturnKind(
      fieldCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return nullptr; },
      getReturnInfo,
      false,
      kindOut,
      &methodResolved));
  CHECK_FALSE(methodResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}


TEST_SUITE_END();
