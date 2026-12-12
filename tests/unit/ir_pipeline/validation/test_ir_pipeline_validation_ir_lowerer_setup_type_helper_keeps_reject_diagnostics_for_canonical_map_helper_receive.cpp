#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup type helper keeps reject diagnostics for canonical map helper receiver calls") {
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

  std::string error;
  CHECK(primec::validation_test_support::resolveMethodCallNoClassifiers(
            methodCall,
            locals,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::Expr &expr) { return expr.name(); },
            defMap,
            error) == nullptr);
  CHECK(error == "unknown method target for tag");
}

TEST_CASE("ir lowerer setup type helper prefers semantic map receiver probe facts") {
  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {i32TagDef.fullPath, &i32TagDef},
  };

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
  auto addCollectionFact = [&](uint64_t semanticNodeId,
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
  addBindingFact(7401, "i32");
  addCollectionFact(7402, "i32", "i32");

  primec::Expr scalarTarget;
  scalarTarget.setKind(primec::Expr::Kind::Name);
  scalarTarget.setName("target");
  scalarTarget.semanticNodeId = 7401;

  primec::Expr mapTarget = scalarTarget;
  mapTarget.semanticNodeId = 7402;

  primec::Expr keyExpr;
  keyExpr.setKind(primec::Expr::Kind::Literal);
  keyExpr.intWidth = 32;
  keyExpr.setLiteralValue(1);

  primec::ir_lowerer::LocalMap staleMapLocals;
  primec::ir_lowerer::LocalInfo staleMapInfo;
  staleMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleMapInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  staleMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  staleMapLocals.emplace("target", staleMapInfo);

  primec::ir_lowerer::LocalMap staleScalarLocals;
  primec::ir_lowerer::LocalInfo staleScalarInfo;
  staleScalarInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleScalarInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  staleScalarLocals.emplace("target", staleScalarInfo);

  auto inferExprKind = [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  };
  auto resolveExprPath = [](const primec::Expr &expr) { return expr.name(); };

  auto makeMethodCall = [&](const primec::Expr &targetExpr,
                            const char *accessName) {
    primec::Expr receiverCall;
    receiverCall.setKind(primec::Expr::Kind::Call);
    receiverCall.setName(accessName);
    receiverCall.mutableArgs() = {targetExpr, keyExpr};

    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName("tag");
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverCall};
    return methodCall;
  };

  auto resolveMethod = [&](const primec::Expr &methodCall,
                           const primec::ir_lowerer::LocalMap &locals,
                           std::string &error) {
    return primec::validation_test_support::resolveMethodCallNoClassifiers(
      methodCall,
      locals,
      inferExprKind,
        resolveExprPath,
        &semanticProgram,
        defMap,
        error);
  };

  for (const char *accessName : {"at", "tryAt"}) {
    std::string error;
    const primec::Definition *resolved =
        resolveMethod(makeMethodCall(scalarTarget, accessName), staleMapLocals, error);
    CHECK(resolved == nullptr);
    CHECK(error == "semantic-product method-call target missing lowered definition: tag");

    error.clear();
    resolved = resolveMethod(makeMethodCall(mapTarget, accessName), staleScalarLocals, error);
    CHECK(resolved == nullptr);
    CHECK(error == "semantic-product method-call target missing lowered definition: tag");
  }
}

TEST_CASE("ir lowerer setup type helper rejects alias receiver fallback when expr path is unavailable") {
  primec::Definition aliasAtDef;
  aliasAtDef.fullPath = "/vector/at";
  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/vector/at";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAtDef.transforms.push_back(returnMarker);

  primec::Definition markerTagDef;
  markerTagDef.fullPath = "/Marker/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {aliasAtDef.fullPath, &aliasAtDef},
      {canonicalAtDef.fullPath, &canonicalAtDef},
      {markerTagDef.fullPath, &markerTagDef},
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
  receiverCall.setName("at");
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

  std::string error;
  const primec::Definition *resolved =
      primec::validation_test_support::resolveMethodCallNoClassifiers(
          methodCall,
          locals,
          [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::Expr &expr) {
            if (expr.kind() == primec::Expr::Kind::Call) {
              return std::string();
            }
            return expr.name();
          },
          defMap,
          error);
  CHECK(resolved == &markerTagDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper keeps reject diagnostics when expr path is unavailable") {
  primec::Definition aliasAtDef;
  aliasAtDef.fullPath = "/vector/at";
  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/vector/at";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAtDef.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {aliasAtDef.fullPath, &aliasAtDef},
      {canonicalAtDef.fullPath, &canonicalAtDef},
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
  receiverCall.setName("at");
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

  std::string error;
  CHECK(primec::validation_test_support::resolveMethodCallNoClassifiers(
            methodCall,
            locals,
            [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::Expr &expr) {
              if (expr.kind() == primec::Expr::Kind::Call) {
                return std::string();
              }
              return expr.name();
            },
            defMap,
            error) == nullptr);
  CHECK(error == "unknown method: /Marker/tag");
}

TEST_CASE("ir lowerer setup type helper keeps auto-wrapper primitive diagnostics for vector alias receiver calls") {
  primec::Definition projectDef;
  projectDef.fullPath = "/project";
  primec::Transform returnAuto;
  returnAuto.name = "return";
  returnAuto.templateArgs = {"auto"};
  projectDef.transforms.push_back(returnAuto);

  primec::Definition i32TagDef;
  i32TagDef.fullPath = "/i32/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {projectDef.fullPath, &projectDef},
      {i32TagDef.fullPath, &i32TagDef},
  };

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("project");
  receiverCall.mutableArgs() = {valuesExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesLocal;
  valuesLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("values", valuesLocal);

  std::string error;
  const primec::Definition *resolved =
      primec::validation_test_support::resolveMethodCallNoClassifiers(
          methodCall,
          locals,
          [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::Expr &expr) {
            if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "project") {
              return std::string("/project");
            }
            return expr.name();
          },
          [&](const std::string &path, primec::ir_lowerer::ReturnInfo &infoOut) {
            if (path != "/project") {
              return false;
            }
            infoOut.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            return true;
          },
          defMap,
          error);
  CHECK(resolved == &i32TagDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper accepts direct alias primitive fallback from inferred receiver kinds") {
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
  receiverCall.setName("/vector/at");
  receiverCall.mutableArgs() = {valuesExpr, indexExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
        if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "/vector/at") {
          return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &expr) { return expr.name(); },
      {},
      defMap,
      error);
  CHECK(resolved == &i32TagDef);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer setup type helper rejects slash-method alias primitive fallback from inferred receiver kinds") {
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
  receiverCall.setName("/vector/at");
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

  std::string error;
  const primec::Definition *resolved =
      primec::validation_test_support::resolveMethodCallNoClassifiers(
          methodCall,
          locals,
          [](const primec::Expr &expr, const primec::ir_lowerer::LocalMap &) {
            if (expr.kind() == primec::Expr::Kind::Call && expr.isMethodCall &&
                expr.name() == "/vector/at") {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::Expr &expr) { return expr.name(); },
          {},
          defMap,
          error);
  CHECK(resolved == nullptr);
  CHECK(error == "unknown method target for tag");
}

TEST_CASE("ir lowerer setup type helper keeps explicit vector access receiver same-path precedence") {
  primec::Definition aliasAtDef;
  aliasAtDef.fullPath = "/vector/at";
  primec::Transform returnAliasMarker;
  returnAliasMarker.name = "return";
  returnAliasMarker.templateArgs = {"/pkg/AliasMarker"};
  aliasAtDef.transforms.push_back(returnAliasMarker);

  primec::Definition aliasAtUnsafeDef;
  aliasAtUnsafeDef.fullPath = "/vector/at_unsafe";
  aliasAtUnsafeDef.transforms.push_back(returnAliasMarker);

  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/vector/at";
  primec::Transform returnCanonicalMarker;
  returnCanonicalMarker.name = "return";
  returnCanonicalMarker.templateArgs = {"/pkg/CanonicalMarker"};
  canonicalAtDef.transforms.push_back(returnCanonicalMarker);

  primec::Definition canonicalAtUnsafeDef;
  canonicalAtUnsafeDef.fullPath = "/std/collections/vector/at_unsafe";
  canonicalAtUnsafeDef.transforms.push_back(returnCanonicalMarker);

  primec::Definition aliasTagDef;
  aliasTagDef.fullPath = "/pkg/AliasMarker/tag";
  primec::Definition canonicalTagDef;
  canonicalTagDef.fullPath = "/pkg/CanonicalMarker/tag";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {aliasAtDef.fullPath, &aliasAtDef},
      {aliasAtUnsafeDef.fullPath, &aliasAtUnsafeDef},
      {canonicalAtDef.fullPath, &canonicalAtDef},
      {canonicalAtUnsafeDef.fullPath, &canonicalAtUnsafeDef},
      {aliasTagDef.fullPath, &aliasTagDef},
      {canonicalTagDef.fullPath, &canonicalTagDef},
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
  receiverCall.setName("/vector/at");
  receiverCall.isMethodCall = false;
  receiverCall.mutableArgs() = {valuesExpr, indexExpr};

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("tag");
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiverCall};

  std::string error;
  const primec::Definition *resolved = primec::ir_lowerer::resolveMethodCallDefinitionFromExpr(
      methodCall,
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) { return false; },
      {},
      {},
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &expr) { return expr.name(); },
      {},
      defMap,
      error);
  CHECK(resolved == &aliasTagDef);
  CHECK(error.empty());

  receiverCall.setName("/std/collections/vector/at");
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
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &expr) { return expr.name(); },
      {},
      defMap,
      error);
  CHECK(resolved == &canonicalTagDef);
  CHECK(error.empty());

  receiverCall.setName("/vector/at_unsafe");
  receiverCall.isMethodCall = true;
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
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &expr) { return expr.name(); },
      {},
      defMap,
      error);
  CHECK(resolved == &aliasTagDef);
  CHECK(error.empty());

  receiverCall.setName("/std/collections/vector/at_unsafe");
  receiverCall.isMethodCall = true;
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
      [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::Expr &expr) { return expr.name(); },
      {},
      defMap,
      error);
  CHECK(resolved == &canonicalTagDef);
  CHECK(error.empty());
}

TEST_SUITE_END();
