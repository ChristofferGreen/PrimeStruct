#include "test_ir_pipeline_validation_callback_factories.h"
#include "tests/support/ir_lowerer/IrLowererMadeStructNames.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

// The expression struct inferer of the lowerer, called with the lowerer's callbacks.
std::string inferStructExprPathViaInferer(
    const primec::Expr &expr,
    const primec::ir_lowerer::LocalMap &locals,
    const std::unordered_map<std::string, const primec::Definition *> &defMap,
    const primec::ir_lowerer::ResolveStructTypeNameFn &resolveStructTypeName,
    const primec::ExprStringFn &resolveExprPath,
    const primec::ir_lowerer::UninitializedFieldBindingIndex &fieldIndex,
    const primec::ir_lowerer::ResolveStructFieldSlotFn &resolveStructFieldSlot) {
  return primec::ir_lowerer::makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
      defMap, resolveStructTypeName, resolveExprPath, fieldIndex, resolveStructFieldSlot)(expr,
                                                                                          locals);
}

} // namespace

TEST_CASE("ir lowerer uninitialized type helpers unwrap HIR pointer-like struct query types") {
  primec::Expr queryExpr;
  queryExpr.setKind(primec::Expr::Kind::Call);
  queryExpr.setName("at");
  queryExpr.setNamespacePrefix("/pkg");
  queryExpr.semanticNodeId = 4401;

  // The HIR types the query as a reference to the pair.
  primec::HirModule module;
  primec::HirExpr queryHir;
  queryHir.semanticNodeId = 4401;
  queryHir.typeId = module.types.internFromText("Reference<Pair>", module.symbols);
  module.exprs.push_back(queryHir);
  const primec::ir_lowerer::HirLoweringScope hirScope(&module);

  auto resolveStructTypeName = [](const std::string &typeName,
                                  const std::string &namespacePrefix,
                                  std::string &resolvedOut) {
    if (typeName == "Pair" && namespacePrefix == "/pkg") {
      resolvedOut = "/pkg/Pair";
      return true;
    }
    return false;
  };
  auto resolveExprPath = [](const primec::Expr &) { return std::string(); };
  const primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;

  CHECK(inferStructExprPathViaInferer(
            queryExpr, {}, {}, resolveStructTypeName, resolveExprPath, fieldIndex, {}) ==
        "/pkg/Pair");
}

TEST_CASE("ir lowerer uninitialized type helpers infer dereference expression struct paths") {
  const std::unordered_map<std::string, const primec::Definition *> defMap;
  const primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;

  auto resolveStructTypeName = [](const std::string &, const std::string &, std::string &) { return false; };
  auto resolveExprPath = [](const primec::Expr &) { return std::string(); };
  auto resolveStructFieldSlot = [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.structTypeName = "/pkg/Ctor";
  locals.emplace("ptr", pointerInfo);

  primec::Expr ptrExpr;
  ptrExpr.setKind(primec::Expr::Kind::Name);
  ptrExpr.setName("ptr");
  primec::ir_lowerer::markLowererMadeLocalName(ptrExpr, locals);

  primec::Expr dereferenceExpr;
  dereferenceExpr.setKind(primec::Expr::Kind::Call);
  dereferenceExpr.setName("dereference");
  dereferenceExpr.mutableArgs() = {ptrExpr};

  CHECK(inferStructExprPathViaInferer(dereferenceExpr,
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot) == "/pkg/Ctor");
}

TEST_CASE("ir lowerer uninitialized type helpers only infer namespaced internal SoA helper struct paths for location-style probes") {
  primec::Definition soaVectorDef;
  soaVectorDef.fullPath = "/std/collections/soa/SoaVector__tc123";
  soaVectorDef.namespacePrefix = "/std/collections/experimental_soa";
  primec::Expr storageBinding = primec::validation_test_support::makeBindingNameExpr("storage");
  primec::Transform storageType;
  storageType.name = "/std/collections/soa_storage/SoaColumn__tc999";
  storageBinding.mutableTransforms() = {storageType};
  soaVectorDef.statements = {storageBinding};

  primec::Definition soaColumnDef;
  soaColumnDef.fullPath = "/std/collections/soa_storage/SoaColumn__tc999";
  soaColumnDef.namespacePrefix = "/std/collections/soa_storage";
  primec::Expr dataBinding = primec::validation_test_support::makeBindingNameExpr("data");
  primec::Transform dataType;
  dataType.name = "Pointer";
  dataType.templateArgs = {"/pkg/Ctor"};
  dataBinding.mutableTransforms() = {dataType};
  soaColumnDef.statements = {dataBinding};

  primec::Definition ctorDef;
  ctorDef.fullPath = "/pkg/Ctor";
  ctorDef.namespacePrefix = "/pkg";

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {soaVectorDef.fullPath, &soaVectorDef},
      {soaColumnDef.fullPath, &soaColumnDef},
      {ctorDef.fullPath, &ctorDef},
  };
  const primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;

  auto resolveStructTypeName = [](const std::string &, const std::string &, std::string &) { return false; };
  auto resolveExprPath = [](const primec::Expr &) { return std::string(); };
  auto resolveStructFieldSlot = [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.structTypeName = "/pkg/Ctor";
  locals.emplace("ptr", pointerInfo);
  primec::ir_lowerer::LocalInfo soaInfo;
  soaInfo.structTypeName = soaVectorDef.fullPath;
  locals.emplace("columns", soaInfo);

  primec::Expr ptrExpr;
  ptrExpr.setKind(primec::Expr::Kind::Name);
  ptrExpr.setName("ptr");
  primec::ir_lowerer::markLowererMadeLocalName(ptrExpr, locals);
  primec::Expr locationExpr;
  locationExpr.setKind(primec::Expr::Kind::Call);
  locationExpr.setName("location");
  locationExpr.setNamespacePrefix("/std/collections/soa_storage");
  locationExpr.mutableArgs() = {ptrExpr};
  CHECK(inferStructExprPathViaInferer(locationExpr,
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot) == "/pkg/Ctor");

  primec::Expr columnsExpr;
  columnsExpr.setKind(primec::Expr::Kind::Name);
  columnsExpr.setName("columns");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);
  primec::Expr refExpr;
  refExpr.setKind(primec::Expr::Kind::Call);
  refExpr.setName("ref");
  refExpr.setNamespacePrefix("/std/collections/soa_storage");
  refExpr.mutableArgs() = {columnsExpr, indexExpr};
  CHECK(inferStructExprPathViaInferer(refExpr,
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());
}

TEST_CASE("ir lowerer uninitialized type helpers find field template args") {
  std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> fields;
  fields.push_back({"skip_static", "uninitialized", "i64", true});
  fields.push_back({"wrong_type", "i64", "", false});
  fields.push_back({"slot", "uninitialized", "map<i32, f64>", false});

  std::string typeTemplateArg;
  REQUIRE(primec::ir_lowerer::findUninitializedFieldTemplateArg(fields, "slot", typeTemplateArg));
  CHECK(typeTemplateArg == "map<i32, f64>");

  CHECK_FALSE(primec::ir_lowerer::findUninitializedFieldTemplateArg(fields, "missing", typeTemplateArg));
  CHECK_FALSE(primec::ir_lowerer::findUninitializedFieldTemplateArg(fields, "wrong_type", typeTemplateArg));
  CHECK_FALSE(primec::ir_lowerer::findUninitializedFieldTemplateArg(fields, "skip_static", typeTemplateArg));
}

TEST_CASE("ir lowerer uninitialized type helpers resolve field storage candidates") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);
  const auto receiverIt = locals.find("self");
  REQUIRE(receiverIt != locals.end());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("self");

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Call);
  storageExpr.isFieldAccess = true;
  storageExpr.setName("slot");
  storageExpr.mutableArgs().push_back(receiverExpr);

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/pkg/Container", &containerDef},
  };
  auto collectFields =
      [](const std::string &structPath,
         std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> &fieldsOut) {
        if (structPath != "/pkg/Container") {
          return false;
        }
        fieldsOut.clear();
        fieldsOut.push_back({"slot", "uninitialized", "i64", false});
        return true;
      };
  auto resolveTypeInfo = [](const std::string &typeText,
                            const std::string &namespacePrefix,
                            primec::ir_lowerer::UninitializedTypeInfo &out) {
    const auto resolveStruct = [](const std::string &, const std::string &, std::string &) {
      return false;
    };
    std::string error;
    return primec::ir_lowerer::resolveUninitializedTypeInfo(
        typeText, namespacePrefix, resolveStruct, out, error);
  };
  auto resolveSlot = [](const std::string &structPath,
                        const std::string &fieldName,
                        primec::ir_lowerer::StructSlotFieldInfo &out) {
    if (structPath == "/pkg/Container" && fieldName == "slot") {
      out.name = "slot";
      out.slotOffset = 4;
      out.slotCount = 1;
      return true;
    }
    return false;
  };

  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(storageExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Field);
  CHECK(out.receiver == &receiverIt->second);
  CHECK(out.typeInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  storageExpr.setName("missing");
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(storageExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK_FALSE(resolved);

  storageExpr.setName("slot");
  storageExpr.isFieldAccess = false;
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(storageExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK_FALSE(resolved);
}

TEST_CASE("ir lowerer uninitialized type helpers resolve field storage type info") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("self");

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Call);
  storageExpr.isFieldAccess = true;
  storageExpr.setName("slot");
  storageExpr.mutableArgs().push_back(receiverExpr);

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/pkg/Container", &containerDef},
  };
  auto collectUnsupportedField =
      [](const std::string &structPath,
         std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> &fieldsOut) {
        if (structPath != "/pkg/Container") {
          return false;
        }
        fieldsOut.clear();
        fieldsOut.push_back({"slot", "uninitialized", "Thing<i32>", false});
        return true;
      };
  auto resolveTypeInfoFail = [](const std::string &,
                                const std::string &,
                                primec::ir_lowerer::UninitializedTypeInfo &) { return false; };
  auto resolveSlot =
      [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &out) {
        out.slotCount = 1;
        return true;
      };

  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;
  CHECK_FALSE(
      primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(storageExpr,
                                                                           locals,
                                                                           collectUnsupportedField,
                                                                           defMap,
                                                                           resolveTypeInfoFail,
                                                                           resolveSlot,
                                                                           out,
                                                                           resolved,
                                                                           error));
  CHECK(error == "native backend does not support uninitialized storage for type: Thing<i32>");
}

TEST_CASE("ir lowerer uninitialized type helpers use HIR try value types") {
  const std::unordered_map<std::string, const primec::Definition *> defMap;
  auto resolveStructTypeName = [](const std::string &typeName,
                                  const std::string &,
                                  std::string &resolvedPath) {
    if (typeName == "Pair") {
      resolvedPath = "/pkg/Pair";
      return true;
    }
    if (typeName == "StalePair") {
      resolvedPath = "/pkg/StalePair";
      return true;
    }
    return false;
  };
  auto resolveExprPath = [](const primec::Expr &) {
    return std::string();
  };
  const primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;
  auto resolveStructFieldSlot = [](const std::string &,
                                   const std::string &,
                                   primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };

  primec::ir_lowerer::LocalInfo staleResult;
  staleResult.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleResult.resultValueStructType = "/pkg/StalePair";
  primec::ir_lowerer::LocalMap locals = {{"status", staleResult}};

  auto makeTryExpr = [](uint64_t semanticNodeId) {
    primec::Expr status;
    status.setKind(primec::Expr::Kind::Name);
    status.setName("status");

    primec::Expr tryExpr;
    tryExpr.setKind(primec::Expr::Kind::Call);
    tryExpr.setName("try");
    tryExpr.semanticNodeId = semanticNodeId;
    tryExpr.mutableArgs().push_back(status);
    return tryExpr;
  };

  // The HIR types the try as the value it unwraps; the lowerer's own result local is stale beside it.
  primec::HirModule module;
  auto addHirTry = [&](uint64_t semanticNodeId, const std::string &valueTypeText) {
    primec::HirExpr hirExpr;
    hirExpr.semanticNodeId = semanticNodeId;
    hirExpr.typeId = module.types.internFromText(valueTypeText, module.symbols);
    module.exprs.push_back(hirExpr);
  };
  addHirTry(3101, "Pair");
  addHirTry(3102, "i32");
  const primec::ir_lowerer::HirLoweringScope hirScope(&module);

  const primec::Expr semanticTry = makeTryExpr(3101);
  CHECK(inferStructExprPathViaInferer(semanticTry,
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot) == "/pkg/Pair");

  const primec::Expr nonStructTry = makeTryExpr(3102);
  CHECK(inferStructExprPathViaInferer(nonStructTry,
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());

  const primec::Expr syntaxOnlyTry = makeTryExpr(0);
  // A try the lowerer made has no HIR node and is not read from its result local any more.
  CHECK(inferStructExprPathViaInferer(syntaxOnlyTry,
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());
}

TEST_CASE("ir lowerer uninitialized type helpers use HIR source types") {
  primec::Definition makePairDef;
  makePairDef.fullPath = "/pkg/makePair";
  makePairDef.namespacePrefix = "/pkg";
  primec::Transform staleReturnTransform;
  staleReturnTransform.name = "return";
  staleReturnTransform.templateArgs.push_back("StalePair");
  makePairDef.transforms.push_back(staleReturnTransform);

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {makePairDef.fullPath, &makePairDef},
  };
  auto resolveStructTypeName = [](const std::string &typeName,
                                  const std::string &,
                                  std::string &resolvedPath) {
    if (typeName == "Pair") {
      resolvedPath = "/pkg/Pair";
      return true;
    }
    if (typeName == "AutoPair") {
      resolvedPath = "/pkg/AutoPair";
      return true;
    }
    if (typeName == "QueryPair") {
      resolvedPath = "/pkg/QueryPair";
      return true;
    }
    if (typeName == "StalePair") {
      resolvedPath = "/pkg/StalePair";
      return true;
    }
    return false;
  };
  auto resolveExprPath = [](const primec::Expr &expr) {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "makePair") {
      return std::string("/pkg/makePair");
    }
    return std::string();
  };
  const primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;
  auto resolveStructFieldSlot = [](const std::string &,
                                   const std::string &,
                                   primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };

  primec::ir_lowerer::LocalInfo stalePair;
  stalePair.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  stalePair.structTypeName = "/pkg/StalePair";
  primec::ir_lowerer::LocalMap locals = {
      {"value", stalePair},
      {"autoValue", stalePair},
  };

  auto makeNameExpr = [](std::string name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto makeCallExpr = [](uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("makePair");
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  // The HIR types each expression; the lowerer's own locals and the return transform are stale beside it.
  primec::HirModule module;
  auto addHirExpr = [&](uint64_t semanticNodeId, const std::string &typeText) {
    primec::HirExpr hirExpr;
    hirExpr.semanticNodeId = semanticNodeId;
    hirExpr.typeId = module.types.internFromText(typeText, module.symbols);
    module.exprs.push_back(hirExpr);
  };
  addHirExpr(3201, "Pair");
  addHirExpr(3202, "i32");
  addHirExpr(3203, "AutoPair");
  addHirExpr(3204, "i32");
  addHirExpr(3205, "QueryPair");
  addHirExpr(3206, "i32");
  const primec::ir_lowerer::HirLoweringScope hirScope(&module);

  CHECK(inferStructExprPathViaInferer(makeNameExpr("value", 3201),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot) == "/pkg/Pair");
  CHECK(inferStructExprPathViaInferer(makeNameExpr("value", 3202),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());
  CHECK(inferStructExprPathViaInferer(makeNameExpr("autoValue", 3203),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot) == "/pkg/AutoPair");
  CHECK(inferStructExprPathViaInferer(makeNameExpr("autoValue", 3204),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());
  CHECK(inferStructExprPathViaInferer(makeCallExpr(3205),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot) == "/pkg/QueryPair");
  CHECK(inferStructExprPathViaInferer(makeCallExpr(3206),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());
  // A name the lowerer made for a local of its own carries the mark of that local's struct path.
  primec::Expr lowererMadeName = makeNameExpr("value", 0);
  primec::ir_lowerer::markLowererMadeLocalName(lowererMadeName, locals);
  CHECK(inferStructExprPathViaInferer(lowererMadeName,
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot) == "/pkg/StalePair");
  // A name with neither an HIR node nor a mark has no struct path.
  CHECK(inferStructExprPathViaInferer(makeNameExpr("value", 0),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());
  // A call with no node id is not read from the stale return transform any more.
  CHECK(inferStructExprPathViaInferer(makeCallExpr(0),
                                      locals,
                                      defMap,
                                      resolveStructTypeName,
                                      resolveExprPath,
                                      fieldIndex,
                                      resolveStructFieldSlot)
            .empty());
}

TEST_SUITE_END();
