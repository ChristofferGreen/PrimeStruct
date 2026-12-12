#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inference call-return setup resolves namespaced capacity definition directly") {
  primec::Definition receiverCapacityDef;
  receiverCapacityDef.fullPath = "/vector/capacity";
  primec::Definition canonicalCapacityDef;
  canonicalCapacityDef.fullPath = "/std/collections/vector/capacity";
  std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/std/collections/vector/capacity", &canonicalCapacityDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/vector/capacity") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/vector/capacity") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "capacity" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverCapacityDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/vector/capacity");
  callExpr.mutableArgs() = {receiverExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup resolves namespaced access definition directly") {
  primec::Definition receiverAtDef;
  receiverAtDef.fullPath = "/vector/at";
  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/vector/at";
  std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/std/collections/vector/at", &canonicalAtDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/vector/at") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/vector/at") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "at" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverAtDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/vector/at");
  callExpr.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup rejects bare semantic access receiver facts") {
  std::unordered_map<std::string, const primec::Definition *> defMap;

  primec::SemanticProgram semanticProgram;
  const primec::SymbolId vectorTypeId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "vector<f32>");
  primec::SemanticProgramBindingFact bindingFact;
  bindingFact.semanticNodeId = 9101;
  bindingFact.bindingTypeText = "map<i32,i64>";
  bindingFact.bindingTypeTextId = vectorTypeId;
  semanticProgram.bindingFacts.push_back(bindingFact);
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
      bindingFact.semanticNodeId, 0);
  const primec::ir_lowerer::SemanticProductIndex semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;
  state.getReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  state.resolveMethodCallDefinition =
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    return nullptr;
  };

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  receiverExpr.semanticNodeId = bindingFact.semanticNodeId;
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("at");
  callExpr.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo staleLocal;
  staleLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleLocal.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  staleLocal.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("values", staleLocal);

  primec::ir_lowerer::LocalInfo::ValueKind kindOut =
      primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer inference call-return setup rejects bare semantic access reorder facts") {
  std::unordered_map<std::string, const primec::Definition *> defMap;

  primec::SemanticProgram semanticProgram;
  const primec::SymbolId scalarTypeId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "i32");
  primec::SemanticProgramBindingFact scalarFact;
  scalarFact.semanticNodeId = 9601;
  scalarFact.bindingTypeText = "map<i32,i64>";
  scalarFact.bindingTypeTextId = scalarTypeId;
  semanticProgram.bindingFacts.push_back(scalarFact);
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
      scalarFact.semanticNodeId, 0);

  const primec::SymbolId mapTypeId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "map<i32,f32>");
  primec::SemanticProgramBindingFact mapFact;
  mapFact.semanticNodeId = 9602;
  mapFact.bindingTypeText = "i32";
  mapFact.bindingTypeTextId = mapTypeId;
  semanticProgram.bindingFacts.push_back(mapFact);
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
      mapFact.semanticNodeId, 1);

  const primec::ir_lowerer::SemanticProductIndex semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;
  state.getReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  state.resolveMethodCallDefinition =
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    return nullptr;
  };

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr candidateExpr;
  candidateExpr.setKind(primec::Expr::Kind::Name);
  candidateExpr.setName("candidate");
  candidateExpr.semanticNodeId = scalarFact.semanticNodeId;
  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");
  valuesExpr.semanticNodeId = mapFact.semanticNodeId;
  primec::Expr atExpr;
  atExpr.setKind(primec::Expr::Kind::Call);
  atExpr.setName("at");
  atExpr.mutableArgs() = {candidateExpr, valuesExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut =
      primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(atExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);
  atExpr.mutableArgs() = {candidateExpr, keyExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(atExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer inference call-return setup rejects bare semantic access stale facts") {
  primec::Definition staleAtDef;
  staleAtDef.fullPath = "/map/at";
  std::unordered_map<std::string, const primec::Definition *> defMap;

  primec::SemanticProgram semanticProgram;
  const primec::SymbolId scalarTypeId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "i32");
  primec::SemanticProgramBindingFact scalarFact;
  scalarFact.semanticNodeId = 9701;
  scalarFact.bindingTypeText = "map<i32,i64>";
  scalarFact.bindingTypeTextId = scalarTypeId;
  semanticProgram.bindingFacts.push_back(scalarFact);
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
      scalarFact.semanticNodeId, 0);

  const primec::SymbolId stringTypeId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "string");
  primec::SemanticProgramBindingFact stringFact;
  stringFact.semanticNodeId = 9702;
  stringFact.bindingTypeText = "map<i32,i64>";
  stringFact.bindingTypeTextId = stringTypeId;
  semanticProgram.bindingFacts.push_back(stringFact);
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
      stringFact.semanticNodeId, 1);

  const primec::ir_lowerer::SemanticProductIndex semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);

  int staleMapResolutions = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    if (path != "/map/at") {
      return false;
    }
    out.returnsVoid = false;
    out.returnsArray = false;
    out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
    return true;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &methodExpr,
          const primec::ir_lowerer::LocalMap &localsIn) -> const primec::Definition * {
    if (!methodExpr.isMethodCall || methodExpr.name() != "at" || methodExpr.args().empty() ||
        methodExpr.args().front().kind() != primec::Expr::Kind::Name) {
      return nullptr;
    }
    const auto localIt = localsIn.find(methodExpr.args().front().name());
    if (localIt == localsIn.end() ||
        localIt->second.kind != primec::ir_lowerer::LocalInfo::Kind::Value) {
      return nullptr;
    }
    ++staleMapResolutions;
    return &staleAtDef;
  };

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo staleMapLocal;
  staleMapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleMapLocal.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  staleMapLocal.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("candidate", staleMapLocal);
  locals.emplace("text", staleMapLocal);

  primec::Expr candidateExpr;
  candidateExpr.setKind(primec::Expr::Kind::Name);
  candidateExpr.setName("candidate");
  candidateExpr.semanticNodeId = scalarFact.semanticNodeId;
  primec::Expr atExpr;
  atExpr.setKind(primec::Expr::Kind::Call);
  atExpr.setName("at");
  atExpr.mutableArgs() = {candidateExpr, keyExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut =
      primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(atExpr, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::ir_lowerer::LocalInfo staleStringLocal;
  staleStringLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleStringLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  locals.insert_or_assign("candidate", staleStringLocal);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(atExpr, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr textExpr;
  textExpr.setKind(primec::Expr::Kind::Name);
  textExpr.setName("text");
  textExpr.semanticNodeId = stringFact.semanticNodeId;
  atExpr.mutableArgs() = {textExpr, keyExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(atExpr, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(staleMapResolutions == 0);
}

TEST_CASE("ir lowerer inference call-return setup uses semantic count tail facts before stale strings") {
  std::unordered_map<std::string, const primec::Definition *> defMap;

  primec::SemanticProgram semanticProgram;
  const primec::SymbolId scalarTypeId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "i32");
  primec::SemanticProgramBindingFact scalarFact;
  scalarFact.semanticNodeId = 9911;
  scalarFact.bindingTypeText = "string";
  scalarFact.bindingTypeTextId = scalarTypeId;
  semanticProgram.bindingFacts.push_back(scalarFact);
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
      scalarFact.semanticNodeId, 0);

  const primec::ir_lowerer::SemanticProductIndex semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;
  state.getReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  state.resolveMethodCallDefinition =
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    return nullptr;
  };

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr candidateExpr;
  candidateExpr.setKind(primec::Expr::Kind::Name);
  candidateExpr.setName("candidate");
  candidateExpr.semanticNodeId = scalarFact.semanticNodeId;
  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Call);
  countExpr.setName("count");
  countExpr.mutableArgs() = {candidateExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo staleStringLocal;
  staleStringLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleStringLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  locals.emplace("candidate", staleStringLocal);

  primec::ir_lowerer::LocalInfo::ValueKind kindOut =
      primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(countExpr, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer inference call-return setup rejects vector compatibility array access fallback") {
  primec::Definition receiverAtDef;
  receiverAtDef.fullPath = "/vector/at";
  primec::Definition arrayAtDef;
  arrayAtDef.fullPath = "/array/at";
  std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/array/at", &arrayAtDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/vector/at") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/array/at") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "at" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverAtDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/array/at");
  callExpr.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup resolves namespaced at unsafe definition directly") {
  primec::Definition receiverAtUnsafeDef;
  receiverAtUnsafeDef.fullPath = "/vector/at_unsafe";
  primec::Definition canonicalAtUnsafeDef;
  canonicalAtUnsafeDef.fullPath = "/std/collections/vector/at_unsafe";
  std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/std/collections/vector/at_unsafe", &canonicalAtUnsafeDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/vector/at_unsafe") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/vector/at_unsafe") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "at_unsafe" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverAtUnsafeDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/vector/at_unsafe");
  callExpr.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup resolves canonical namespaced map count directly") {
  primec::Definition receiverCountDef;
  receiverCountDef.fullPath = "/map/count";
  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";
  std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/std/collections/map/count", &canonicalCountDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/map/count") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/map/count") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "count" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverCountDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/map/count");
  callExpr.mutableArgs() = {receiverExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup keeps explicit compatibility map count on direct fallback") {
  primec::Definition receiverCountDef;
  receiverCountDef.fullPath = "/map/count";
  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";
  std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/std/collections/map/count", &canonicalCountDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/map/count") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/map/count") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "count" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverCountDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::Expr &expr) {
                if (expr.name() == "/map/count") {
                  return std::string("/std/collections/map/count");
                }
                return expr.name();
              },
          .isArrayCountCall = [](const primec::Expr &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::Expr &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/map/count");
  callExpr.mutableArgs() = {receiverExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup keeps unresolved compatibility map count without definitions") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; };
  state.resolveMethodCallDefinition =
      [&](const primec::Expr &, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    ++resolveMethodCalls;
    return nullptr;
  };

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/map/count");
  callExpr.mutableArgs() = {receiverExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup rejects explicit map aliases against canonical-only defs") {
  primec::Definition canonicalCountDef;
  canonicalCountDef.fullPath = "/std/collections/map/count";
  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/map/at";
  primec::Definition canonicalAtUnsafeDef;
  canonicalAtUnsafeDef.fullPath = "/std/collections/map/at_unsafe";
  std::unordered_map<std::string, const primec::Definition *> defMap = {
      {canonicalCountDef.fullPath, &canonicalCountDef},
      {canonicalAtDef.fullPath, &canonicalAtDef},
      {canonicalAtUnsafeDef.fullPath, &canonicalAtUnsafeDef},
  };

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/std/collections/map/count") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      return true;
    }
    if (path == "/std/collections/map/at" || path == "/std/collections/map/at_unsafe") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&defMap](const primec::Expr &methodExpr, const primec::ir_lowerer::LocalMap &localsIn)
      -> const primec::Definition * {
    std::string error;
    return primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
        methodExpr,
        localsIn,
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
        {},
        {},
        [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        },
        [](const primec::Expr &expr) { return expr.name(); },
        defMap,
        error);
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap),
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", valuesLocal);

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::Expr aliasCountCall;
  aliasCountCall.setKind(primec::Expr::Kind::Call);
  aliasCountCall.setName("/map/count");
  aliasCountCall.mutableArgs() = {receiverExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(aliasCountCall, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr aliasAtCall;
  aliasAtCall.setKind(primec::Expr::Kind::Call);
  aliasAtCall.setName("/map/at");
  aliasAtCall.mutableArgs() = {receiverExpr, keyExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(aliasAtCall, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr aliasAtUnsafeCall;
  aliasAtUnsafeCall.setKind(primec::Expr::Kind::Call);
  aliasAtUnsafeCall.setName("/map/at_unsafe");
  aliasAtUnsafeCall.mutableArgs() = {receiverExpr, keyExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(aliasAtUnsafeCall, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr canonicalCountCall;
  canonicalCountCall.setKind(primec::Expr::Kind::Call);
  canonicalCountCall.setName("/std/collections/map/count");
  canonicalCountCall.mutableArgs() = {receiverExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(canonicalCountCall, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  primec::Expr canonicalAtCall;
  canonicalAtCall.setKind(primec::Expr::Kind::Call);
  canonicalAtCall.setName("/std/collections/map/at");
  canonicalAtCall.mutableArgs() = {receiverExpr, keyExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(canonicalAtCall, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr canonicalAtUnsafeCall;
  canonicalAtUnsafeCall.setKind(primec::Expr::Kind::Call);
  canonicalAtUnsafeCall.setName("/std/collections/map/at_unsafe");
  canonicalAtUnsafeCall.mutableArgs() = {receiverExpr, keyExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(canonicalAtUnsafeCall, locals, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer inference call-return setup answers collection calls from the HIR in scope") {
  std::unordered_map<std::string, const primec::Definition *> defMap;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; };
  state.resolveMethodCallDefinition =
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) -> const primec::Definition * {
    return nullptr;
  };

  struct Entry {
    const char *name;
    const char *typeText;
    bool isMethod;
    bool resolves;
    primec::ir_lowerer::LocalInfo::ValueKind kind;
  };
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;
  const std::vector<Entry> entries = {
      {"contains", "bool", true, true, Kind::Bool},
      {"count", "i32", false, true, Kind::Int32},
      {"count", "i32", true, true, Kind::Int32},
      {"at", "Reference<f32>", true, true, Kind::Float32},
      {"capacity", "i32", true, true, Kind::Int32},
      {"tryAt", "Result<f32, ContainerError>", true, false, Kind::Unknown},
  };
  primec::HirModule module;
  std::vector<primec::Expr> calls;
  for (const Entry &entry : entries) {
    primec::HirBuiltinCallExpr builtin;
    builtin.builtinNameId = module.symbols.intern(entry.name);
    builtin.isMethodCall = entry.isMethod;
    primec::HirExpr expr;
    expr.semanticNodeId = calls.size() + 1;
    expr.typeId = module.types.internFromText(entry.typeText, module.symbols);
    expr.payload = std::move(builtin);
    module.exprs.push_back(expr);
    primec::Expr call;
    call.setKind(primec::Expr::Kind::Call);
    call.setName(entry.name);
    call.isMethodCall = entry.isMethod;
    call.semanticNodeId = expr.semanticNodeId;
    primec::Expr receiver;
    receiver.setKind(primec::Expr::Kind::Name);
    receiver.setName("values");
    call.mutableArgs() = {receiver};
    calls.push_back(std::move(call));
  }
  const primec::ir_lowerer::HirLoweringScope hirScope(&module);

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      primec::validation_test_support::defaultCallReturnSetupInput(defMap), state, error));
  CHECK(error.empty());
  for (size_t i = 0; i < entries.size(); ++i) {
    Kind kindOut = Kind::Unknown;
    const auto resolution = state.inferCallExprDirectReturnKind(calls[i], {}, kindOut);
    CHECK((resolution == primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved) ==
          entries[i].resolves);
    if (entries[i].resolves) {
      CHECK(kindOut == entries[i].kind);
    }
  }

  // A call the lowerer built itself has no HIR expression and is not answered.
  primec::Expr rewritten = calls[1];
  rewritten.semanticNodeId = 0;
  Kind kindOut = Kind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(rewritten, {}, kindOut) !=
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
}

TEST_SUITE_END();
