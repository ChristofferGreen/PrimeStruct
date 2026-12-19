#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer uninitialized type helpers resolve field storage access") {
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
  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/Container", &containerDef},
  };
  auto resolveTypeInfo = [](const std::string &typeText,
                            const std::string &namespacePrefix,
                            primec::ir_lowerer::UninitializedTypeInfo &out) {
    const auto resolveStruct = [](const std::string &, const std::string &, std::string &) { return false; };
    std::string error;
    return primec::ir_lowerer::resolveUninitializedTypeInfo(typeText, namespacePrefix, resolveStruct, out, error);
  };
  auto resolveSlot = [](const std::string &structPath,
                        const std::string &fieldName,
                        primec::ir_lowerer::StructSlotFieldInfo &out) {
    if (structPath == "/pkg/Container" && fieldName == "slot") {
      out.name = "slot";
      out.slotOffset = 4;
      out.slotCount = 1;
      out.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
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
  CHECK(error.empty());
  CHECK(out.receiver == &receiverIt->second);
  CHECK(out.fieldSlot.slotOffset == 4);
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
  auto resolveMissingSlot = [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };
  CHECK_FALSE(
      primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(storageExpr,
                                                                           locals,
                                                                           collectFields,
                                                                           defMap,
                                                                           resolveTypeInfo,
                                                                           resolveMissingSlot,
                                                                           out,
                                                                           resolved,
                                                                           error));
}

TEST_CASE("ir lowerer uninitialized type helpers resolve unified storage access") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo localStorage;
  localStorage.isUninitializedStorage = true;
  localStorage.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  localStorage.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("slot", localStorage);
  const auto localIt = locals.find("slot");
  REQUIRE(localIt != locals.end());

  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);
  const auto receiverIt = locals.find("self");
  REQUIRE(receiverIt != locals.end());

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
  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/Container", &containerDef},
  };
  auto resolveTypeInfo = [](const std::string &typeText,
                            const std::string &namespacePrefix,
                            primec::ir_lowerer::UninitializedTypeInfo &out) {
    const auto resolveStruct = [](const std::string &, const std::string &, std::string &) { return false; };
    std::string error;
    return primec::ir_lowerer::resolveUninitializedTypeInfo(typeText, namespacePrefix, resolveStruct, out, error);
  };
  auto resolveSlot = [](const std::string &structPath,
                        const std::string &fieldName,
                        primec::ir_lowerer::StructSlotFieldInfo &out) {
    if (structPath == "/pkg/Container" && fieldName == "slot") {
      out.name = "slot";
      out.slotOffset = 4;
      out.slotCount = 1;
      out.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    return false;
  };

  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;

  primec::Expr localExpr;
  localExpr.setKind(primec::Expr::Kind::Name);
  localExpr.setName("slot");
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(localExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local);
  CHECK(out.local == &localIt->second);
  CHECK(out.typeInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("self");
  primec::Expr fieldExpr;
  fieldExpr.setKind(primec::Expr::Kind::Call);
  fieldExpr.isFieldAccess = true;
  fieldExpr.setName("slot");
  fieldExpr.mutableArgs().push_back(receiverExpr);
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(fieldExpr,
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
  CHECK(out.fieldSlot.slotOffset == 4);

  localExpr.setName("missing");
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(localExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK_FALSE(resolved);

  auto resolveMissingSlot = [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };
  CHECK_FALSE(
      primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(fieldExpr,
                                                                           locals,
                                                                           collectFields,
                                                                           defMap,
                                                                           resolveTypeInfo,
                                                                           resolveMissingSlot,
                                                                           out,
                                                                           resolved,
                                                                           error));
}

TEST_CASE("ir lowerer uninitialized type helpers resolve indirect storage access") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 7;
  pointerInfo.targetsUninitializedStorage = true;
  pointerInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("ptr", pointerInfo);
  const auto pointerIt = locals.find("ptr");
  REQUIRE(pointerIt != locals.end());

  primec::ir_lowerer::LocalInfo structRefInfo;
  structRefInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  structRefInfo.index = 8;
  structRefInfo.targetsUninitializedStorage = true;
  structRefInfo.structTypeName = "/pkg/Pair";
  locals.emplace("ref", structRefInfo);
  const auto refIt = locals.find("ref");
  REQUIRE(refIt != locals.end());

  primec::ir_lowerer::LocalInfo localStorage;
  localStorage.index = 9;
  localStorage.isUninitializedStorage = true;
  localStorage.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("slot", localStorage);
  const auto slotIt = locals.find("slot");
  REQUIRE(slotIt != locals.end());

  auto collectFields = [](const std::string &,
                          std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> &) {
    return false;
  };
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  auto resolveTypeInfo = [](const std::string &,
                            const std::string &,
                            primec::ir_lowerer::UninitializedTypeInfo &) { return false; };
  auto resolveSlot = [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };

  primec::Expr pointerName;
  pointerName.setKind(primec::Expr::Kind::Name);
  pointerName.setName("ptr");
  primec::Expr derefPointer;
  derefPointer.setKind(primec::Expr::Kind::Call);
  derefPointer.setName("dereference");
  derefPointer.mutableArgs() = {pointerName};

  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(derefPointer,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect);
  CHECK(out.pointer == &pointerIt->second);
  REQUIRE(out.pointerExpr != nullptr);
  CHECK(out.pointerExpr->kind() == primec::Expr::Kind::Name);
  CHECK(out.typeInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  primec::Expr refName;
  refName.setKind(primec::Expr::Kind::Name);
  refName.setName("ref");
  primec::Expr derefRef;
  derefRef.setKind(primec::Expr::Kind::Call);
  derefRef.setName("dereference");
  derefRef.mutableArgs() = {refName};
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(
      derefRef, locals, collectFields, defMap, resolveTypeInfo, resolveSlot, out, resolved, error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect);
  CHECK(out.pointer == &refIt->second);
  CHECK(out.typeInfo.structPath == "/pkg/Pair");

  primec::Expr slotName;
  slotName.setKind(primec::Expr::Kind::Name);
  slotName.setName("slot");
  primec::Expr locationExpr;
  locationExpr.setKind(primec::Expr::Kind::Call);
  locationExpr.setName("location");
  locationExpr.mutableArgs() = {slotName};
  primec::Expr derefLocation;
  derefLocation.setKind(primec::Expr::Kind::Call);
  derefLocation.setName("dereference");
  derefLocation.mutableArgs() = {locationExpr};
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(derefLocation,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local);
  CHECK(out.local == &slotIt->second);

  locationExpr.setNamespacePrefix("/std/collections/soa_storage");
  derefLocation.setNamespacePrefix("/std/collections/soa_storage");
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(derefLocation,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local);
  CHECK(out.local == &slotIt->second);
}

TEST_CASE("ir lowerer uninitialized type helpers resolve indexed args-pack pointer storage access") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo argsInfo;
  argsInfo.index = 12;
  argsInfo.isArgsPack = true;
  argsInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  argsInfo.targetsUninitializedStorage = true;
  argsInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("values", argsInfo);
  const auto valuesIt = locals.find("values");
  REQUIRE(valuesIt != locals.end());

  auto collectFields = [](const std::string &,
                          std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> &) {
    return false;
  };
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  auto resolveTypeInfo = [](const std::string &,
                            const std::string &,
                            primec::ir_lowerer::UninitializedTypeInfo &) { return false; };
  auto resolveSlot = [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(0);

  primec::Expr atExpr;
  atExpr.setKind(primec::Expr::Kind::Call);
  atExpr.setName("at");
  atExpr.mutableArgs() = {valuesName, indexExpr};

  primec::Expr derefExpr;
  derefExpr.setKind(primec::Expr::Kind::Call);
  derefExpr.setName("dereference");
  derefExpr.mutableArgs() = {atExpr};

  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(derefExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect);
  CHECK(out.pointer == &valuesIt->second);
  REQUIRE(out.pointerExpr != nullptr);
  CHECK(out.pointerExpr->kind() == primec::Expr::Kind::Call);
  CHECK(out.pointerExpr->name() == "at");
  CHECK(out.typeInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  derefExpr.mutableArgs().front().setName("/array/at");
  out = {};
  resolved = false;
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(derefExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect);
  CHECK(out.pointer == &valuesIt->second);
  REQUIRE(out.pointerExpr != nullptr);
  CHECK(out.pointerExpr->kind() == primec::Expr::Kind::Call);
  CHECK(out.pointerExpr->name() == "/array/at");
  CHECK(out.typeInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer uninitialized type helpers resolve pointer helper storage access") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo ptrInfo;
  ptrInfo.index = 9;
  ptrInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  ptrInfo.targetsUninitializedStorage = true;
  ptrInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("ptr", ptrInfo);
  const auto ptrIt = locals.find("ptr");
  REQUIRE(ptrIt != locals.end());

  auto collectFields = [](const std::string &,
                          std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> &) {
    return false;
  };
  auto resolveTypeInfo = [](const std::string &typeText,
                            const std::string &namespacePrefix,
                            primec::ir_lowerer::UninitializedTypeInfo &out) {
    const auto resolveStruct = [](const std::string &, const std::string &, std::string &) { return false; };
    std::string error;
    return primec::ir_lowerer::resolveUninitializedTypeInfo(typeText, namespacePrefix, resolveStruct, out, error);
  };
  auto resolveSlot = [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) {
    return false;
  };

  primec::Expr ptrName;
  ptrName.setKind(primec::Expr::Kind::Name);
  ptrName.setName("ptr");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(0);

  primec::Expr bufferOffset;
  bufferOffset.setKind(primec::Expr::Kind::Call);
  bufferOffset.setName("/std/collections/buffer_unchecked/bufferOffsetUnsafe");
  bufferOffset.mutableArgs() = {ptrName, indexExpr};
  primec::Expr derefOffset;
  derefOffset.setKind(primec::Expr::Kind::Call);
  derefOffset.setName("dereference");
  derefOffset.mutableArgs() = {bufferOffset};

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(
      derefOffset, locals, collectFields, defMap, resolveTypeInfo, resolveSlot, out, resolved, error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect);
  CHECK(out.pointer == &ptrIt->second);
  REQUIRE(out.pointerExpr != nullptr);
  CHECK(out.pointerExpr->kind() == primec::Expr::Kind::Call);
  CHECK(out.typeInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  primec::Definition slotDef;
  slotDef.name = "/slot";
  primec::Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs = {"Pointer<uninitialized<i32>>"};
  slotDef.transforms.push_back(returnTransform);
  defMap.emplace("/slot", &slotDef);

  primec::Expr slotCall;
  slotCall.setKind(primec::Expr::Kind::Call);
  slotCall.setName("slot");
  slotCall.mutableArgs() = {ptrName, indexExpr};
  primec::Expr derefSlot;
  derefSlot.setKind(primec::Expr::Kind::Call);
  derefSlot.setName("dereference");
  derefSlot.mutableArgs() = {slotCall};

  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(
      derefSlot, locals, collectFields, defMap, resolveTypeInfo, resolveSlot, out, resolved, error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect);
  CHECK(out.pointer == nullptr);
  REQUIRE(out.pointerExpr != nullptr);
  CHECK(out.pointerExpr->kind() == primec::Expr::Kind::Call);
  CHECK(out.pointerExpr->name() == "slot");
  CHECK(out.typeInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer uninitialized type helpers resolve unified storage with field bindings") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo localStorage;
  localStorage.isUninitializedStorage = true;
  localStorage.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  localStorage.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("slot", localStorage);
  const auto localIt = locals.find("slot");
  REQUIRE(localIt != locals.end());

  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);
  const auto receiverIt = locals.find("self");
  REQUIRE(receiverIt != locals.end());

  auto collectFields = [](const std::string &structPath,
                          std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> &fieldsOut) {
    if (structPath != "/pkg/Container") {
      return false;
    }
    fieldsOut.clear();
    fieldsOut.push_back({"slot", "uninitialized", "i64", false});
    return true;
  };
  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/Container", &containerDef},
  };
  auto resolveTypeInfo = [](const std::string &typeText,
                            const std::string &namespacePrefix,
                            primec::ir_lowerer::UninitializedTypeInfo &out) {
    const auto resolveStruct = [](const std::string &, const std::string &, std::string &) { return false; };
    std::string error;
    return primec::ir_lowerer::resolveUninitializedTypeInfo(typeText, namespacePrefix, resolveStruct, out, error);
  };
  auto resolveSlot = [](const std::string &structPath,
                        const std::string &fieldName,
                        primec::ir_lowerer::StructSlotFieldInfo &out) {
    if (structPath == "/pkg/Container" && fieldName == "slot") {
      out.name = "slot";
      out.slotOffset = 4;
      out.slotCount = 1;
      out.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    return false;
  };

  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;

  primec::Expr localExpr;
  localExpr.setKind(primec::Expr::Kind::Name);
  localExpr.setName("slot");
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(localExpr,
                                                                               locals,
                                                                               collectFields,
                                                                               defMap,
                                                                               resolveTypeInfo,
                                                                               resolveSlot,
                                                                               out,
                                                                               resolved,
                                                                               error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local);
  CHECK(out.local == &localIt->second);

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("self");
  primec::Expr fieldExpr;
  fieldExpr.setKind(primec::Expr::Kind::Call);
  fieldExpr.isFieldAccess = true;
  fieldExpr.setName("slot");
  fieldExpr.mutableArgs().push_back(receiverExpr);
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(fieldExpr,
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
  CHECK(out.fieldSlot.slotOffset == 4);

  localExpr.setName("missing");
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(localExpr,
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

TEST_CASE("ir lowerer uninitialized type helpers resolve unified storage from definitions") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo localStorage;
  localStorage.isUninitializedStorage = true;
  localStorage.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  localStorage.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("slot", localStorage);
  const auto localIt = locals.find("slot");
  REQUIRE(localIt != locals.end());

  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);
  const auto receiverIt = locals.find("self");
  REQUIRE(receiverIt != locals.end());

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/Container", &containerDef},
  };

  auto collectFields = [](const std::string &structPath,
                          std::vector<primec::ir_lowerer::UninitializedFieldBindingInfo> &fieldsOut) {
    if (structPath != "/pkg/Container") {
      return false;
    }
    fieldsOut.clear();
    fieldsOut.push_back({"slot", "uninitialized", "MyStruct", false});
    return true;
  };
  auto resolveTypeInfo = [](const std::string &typeText,
                            const std::string &namespacePrefix,
                            primec::ir_lowerer::UninitializedTypeInfo &out) {
    out = primec::ir_lowerer::UninitializedTypeInfo{};
    if (typeText == "MyStruct" && namespacePrefix == "/pkg") {
      out.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
      out.structPath = "/pkg/MyStruct";
      return true;
    }
    return false;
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

  primec::Expr localExpr;
  localExpr.setKind(primec::Expr::Kind::Name);
  localExpr.setName("slot");
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(localExpr,
                                                                                locals,
                                                                                collectFields,
                                                                                defMap,
                                                                                resolveTypeInfo,
                                                                                resolveSlot,
                                                                                out,
                                                                                resolved,
                                                                                error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local);
  CHECK(out.local == &localIt->second);

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("self");
  primec::Expr fieldExpr;
  fieldExpr.setKind(primec::Expr::Kind::Call);
  fieldExpr.isFieldAccess = true;
  fieldExpr.setName("slot");
  fieldExpr.mutableArgs().push_back(receiverExpr);
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitions(fieldExpr,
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
  CHECK(out.typeInfo.structPath == "/pkg/MyStruct");
}

TEST_CASE("ir lowerer uninitialized type helpers resolve unified storage from definition field index") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo localStorage;
  localStorage.isUninitializedStorage = true;
  localStorage.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  localStorage.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("slot", localStorage);

  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);
  const auto receiverIt = locals.find("self");
  REQUIRE(receiverIt != locals.end());

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/Container", &containerDef},
  };
  primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;
  fieldIndex["/pkg/Container"] = {
      {"slot", "uninitialized", "MyStruct", false},
  };

  auto resolveTypeInfo = [](const std::string &typeText,
                            const std::string &namespacePrefix,
                            primec::ir_lowerer::UninitializedTypeInfo &out) {
    out = primec::ir_lowerer::UninitializedTypeInfo{};
    if (typeText == "MyStruct" && namespacePrefix == "/pkg") {
      out.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
      out.structPath = "/pkg/MyStruct";
      return true;
    }
    return false;
  };
  auto resolveSlot = [](const std::string &structPath,
                        const std::string &fieldName,
                        primec::ir_lowerer::StructSlotFieldInfo &out) {
    if (structPath == "/pkg/Container" && fieldName == "slot") {
      out.name = "slot";
      out.slotOffset = 3;
      out.slotCount = 1;
      return true;
    }
    return false;
  };

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("self");
  primec::Expr fieldExpr;
  fieldExpr.setKind(primec::Expr::Kind::Call);
  fieldExpr.isFieldAccess = true;
  fieldExpr.setName("slot");
  fieldExpr.mutableArgs().push_back(receiverExpr);

  primec::ir_lowerer::UninitializedStorageAccessInfo out;
  bool resolved = false;
  std::string error;
  REQUIRE(primec::ir_lowerer::resolveUninitializedStorageAccessFromDefinitionFieldIndex(fieldExpr,
                                                                                         locals,
                                                                                         fieldIndex,
                                                                                         defMap,
                                                                                         resolveTypeInfo,
                                                                                         resolveSlot,
                                                                                         out,
                                                                                         resolved,
                                                                                         error));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Field);
  CHECK(out.receiver == &receiverIt->second);
  CHECK(out.fieldSlot.slotOffset == 3);
  CHECK(out.typeInfo.structPath == "/pkg/MyStruct");
}


TEST_SUITE_END();
