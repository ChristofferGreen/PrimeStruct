#include "test_ir_pipeline_validation_helpers.h"

namespace {
// Step 1c (docs/ReceiverTargetResolutionConsolidation.md): resolveReceiverType
// is now the production RT2 implementation (resolveMethodReceiverTypeFromLocalInfo
// has been removed). This adapter re-exposes the old (typeNameOut,
// resolvedTypePathOut) output-parameter shape these tests were written
// against, translating from CanonicalReceiverType's collectionBaseName/
// resolvedTypePath fields, which map onto it 1:1.
bool resolveReceiverTypeAsLegacyOutParams(const primec::ir_lowerer::LocalInfo &localInfo,
                                          std::string &typeNameOut,
                                          std::string &resolvedTypePathOut) {
  primec::CanonicalReceiverType canonical;
  const bool result = primec::ir_lowerer::resolveReceiverType(localInfo, canonical);
  typeNameOut = canonical.collectionBaseName;
  resolvedTypePathOut = canonical.resolvedTypePath;
  return result;
}
} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE(
    "ir lowerer uninitialized type helpers build bundled program entry return runtime and setup resolution") {
  primec::Program program;
  program.imports.push_back("/std/math/*");

  primec::Definition handlerDef;
  handlerDef.fullPath = "/handler";
  handlerDef.namespacePrefix = "";
  program.definitions.push_back(handlerDef);

  primec::Definition calleeDef;
  calleeDef.fullPath = "/callee";
  calleeDef.namespacePrefix = "";
  program.definitions.push_back(calleeDef);

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  program.definitions.push_back(containerDef);

  primec::Definition myStructDef;
  myStructDef.fullPath = "/pkg/MyStruct";
  myStructDef.namespacePrefix = "/pkg";
  program.definitions.push_back(myStructDef);

  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  entryDef.namespacePrefix = "";
  primec::Expr entryParam;
  entryParam.setName("argv");
  primec::Transform arrayTransform;
  arrayTransform.name = "array";
  arrayTransform.templateArgs = {"string"};
  entryParam.mutableTransforms().push_back(arrayTransform);
  entryDef.parameters.push_back(entryParam);
  program.definitions.push_back(entryDef);

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/handler", &program.definitions[0]},
      {"/callee", &program.definitions[1]},
      {"/pkg/Container", &program.definitions[2]},
      {"/pkg/MyStruct", &program.definitions[3]},
      {"/main", &program.definitions[4]},
  };
  const std::unordered_map<std::string, std::string> importAliases = {{"MyStruct", "/pkg/MyStruct"}};
  const std::unordered_set<std::string> structNames = {"/pkg/Container", "/pkg/MyStruct"};

  primec::IrFunction function;
  std::vector<std::string> stringTable;
  std::string error;
  primec::ir_lowerer::EntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup setupWithMath;
  REQUIRE(primec::ir_lowerer::buildProgramEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
      stringTable,
      function,
      program,
      program.definitions[4],
      "/main",
      defMap,
      importAliases,
      structNames,
      2,
      [](const primec::ir_lowerer::AppendStructLayoutFieldFn &appendStructLayoutField) {
        appendStructLayoutField("/pkg/MyStruct", {"value", "i32", "", false});
        appendStructLayoutField("/pkg/Container", {"slot", "uninitialized", "MyStruct", false});
      },
      setupWithMath,
      error));
  CHECK(error.empty());
  CHECK(setupWithMath.entryReturnConfig.returnsVoid);

  primec::Expr mathCall;
  mathCall.setKind(primec::Expr::Kind::Call);
  mathCall.setName("sin");
  std::string builtinName;
  CHECK(setupWithMath.runtimeEntrySetupMathTypeStructAndUninitializedResolutionSetup
            .entrySetupMathTypeStructAndUninitializedResolutionSetup
            .setupMathTypeStructAndUninitializedResolutionSetup
            .setupMathAndBindingAdapters.setupMathResolvers.getMathBuiltinName(mathCall, builtinName));
  CHECK(builtinName == "sin");

  primec::Program noMathProgram = program;
  noMathProgram.imports.clear();
  const std::unordered_map<std::string, const primec::Definition *> noMathDefMap = {
      {"/handler", &noMathProgram.definitions[0]},
      {"/callee", &noMathProgram.definitions[1]},
      {"/pkg/Container", &noMathProgram.definitions[2]},
      {"/pkg/MyStruct", &noMathProgram.definitions[3]},
      {"/main", &noMathProgram.definitions[4]},
  };
  primec::ir_lowerer::EntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup setupNoMath;
  REQUIRE(primec::ir_lowerer::buildProgramEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
      stringTable,
      function,
      noMathProgram,
      noMathProgram.definitions[4],
      "/main",
      noMathDefMap,
      importAliases,
      structNames,
      2,
      [](const primec::ir_lowerer::AppendStructLayoutFieldFn &appendStructLayoutField) {
        appendStructLayoutField("/pkg/MyStruct", {"value", "i32", "", false});
        appendStructLayoutField("/pkg/Container", {"slot", "uninitialized", "MyStruct", false});
      },
      setupNoMath,
      error));
  CHECK_FALSE(setupNoMath.runtimeEntrySetupMathTypeStructAndUninitializedResolutionSetup
                  .entrySetupMathTypeStructAndUninitializedResolutionSetup
                  .setupMathTypeStructAndUninitializedResolutionSetup
                  .setupMathAndBindingAdapters.setupMathResolvers.getMathBuiltinName(mathCall, builtinName));

  primec::Program badProgram = program;
  primec::Transform badReturn;
  badReturn.name = "return";
  badReturn.templateArgs = {"array<string>"};
  badProgram.definitions[4].transforms.push_back(badReturn);
  const std::unordered_map<std::string, const primec::Definition *> badDefMap = {
      {"/handler", &badProgram.definitions[0]},
      {"/callee", &badProgram.definitions[1]},
      {"/pkg/Container", &badProgram.definitions[2]},
      {"/pkg/MyStruct", &badProgram.definitions[3]},
      {"/main", &badProgram.definitions[4]},
  };
  CHECK_FALSE(primec::ir_lowerer::buildProgramEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
      stringTable,
      function,
      badProgram,
      badProgram.definitions[4],
      "/main",
      badDefMap,
      importAliases,
      structNames,
      2,
      [](const primec::ir_lowerer::AppendStructLayoutFieldFn &appendStructLayoutField) {
        appendStructLayoutField("/pkg/MyStruct", {"value", "i32", "", false});
        appendStructLayoutField("/pkg/Container", {"slot", "uninitialized", "MyStruct", false});
      },
      setupWithMath,
      error));
  CHECK(error == "native backend does not support string array return types on /main");
}

TEST_CASE("ir lowerer setup locals helper unpacks orchestration adapters") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;
  primec::Program program;
  program.imports.push_back("/std/math/*");

  primec::Definition handlerDef;
  handlerDef.fullPath = "/handler";
  handlerDef.namespacePrefix = "";
  program.definitions.push_back(handlerDef);

  primec::Definition calleeDef;
  calleeDef.fullPath = "/callee";
  calleeDef.namespacePrefix = "";
  program.definitions.push_back(calleeDef);

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  program.definitions.push_back(containerDef);

  primec::Definition myStructDef;
  myStructDef.fullPath = "/pkg/MyStruct";
  myStructDef.namespacePrefix = "/pkg";
  program.definitions.push_back(myStructDef);

  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  entryDef.namespacePrefix = "";
  primec::Expr entryParam;
  entryParam.setName("argv");
  primec::Transform arrayTransform;
  arrayTransform.name = "array";
  arrayTransform.templateArgs = {"string"};
  entryParam.mutableTransforms().push_back(arrayTransform);
  entryDef.parameters.push_back(entryParam);
  program.definitions.push_back(entryDef);

  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/handler", &program.definitions[0]},
      {"/callee", &program.definitions[1]},
      {"/pkg/Container", &program.definitions[2]},
      {"/pkg/MyStruct", &program.definitions[3]},
      {"/main", &program.definitions[4]},
  };
  const std::unordered_map<std::string, std::string> importAliases = {{"MyStruct", "/pkg/MyStruct"}};
  const std::unordered_set<std::string> structNames = {"/pkg/Container", "/pkg/MyStruct"};

  primec::IrFunction function;
  std::vector<std::string> stringTable;
  std::string error;
  primec::ir_lowerer::EntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup setup;
  REQUIRE(primec::ir_lowerer::buildProgramEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
      stringTable,
      function,
      program,
      program.definitions[4],
      "/main",
      defMap,
      importAliases,
      structNames,
      2,
      [](const primec::ir_lowerer::AppendStructLayoutFieldFn &appendStructLayoutField) {
        appendStructLayoutField("/pkg/MyStruct", {"value", "i32", "", false});
        appendStructLayoutField("/pkg/Container", {"slot", "uninitialized", "MyStruct", false});
      },
      setup,
      error));
  CHECK(error.empty());

  primec::ir_lowerer::SetupLocalsOrchestration unpacked;
  primec::ir_lowerer::populateSetupLocalsOrchestration(setup, unpacked);
  CHECK(unpacked.entryReturnConfig.returnsVoid);
  CHECK(unpacked.entryCountAccessSetup.hasEntryArgs);
  CHECK(unpacked.entryCountAccessSetup.entryArgsName == "argv");
  CHECK(unpacked.entryCallOnErrorSetup.onErrorByDefinition.count("/main") == 1u);
  CHECK_FALSE(unpacked.entryCallOnErrorSetup.hasTailExecution);

  primec::Expr mathCall;
  mathCall.setKind(primec::Expr::Kind::Call);
  mathCall.setName("sin");
  std::string builtinName;
  CHECK(unpacked.setupMathResolvers.getMathBuiltinName(mathCall, builtinName));
  CHECK(builtinName == "sin");

  CHECK(unpacked.setupTypeAndStructTypeAdapters.valueKindFromTypeName("i32") == ValueKind::Int32);
  primec::ir_lowerer::StructSlotLayoutInfo slotLayout;
  CHECK(unpacked.structSlotResolutionAdapters.resolveStructSlotLayout("/pkg/MyStruct", slotLayout));
  CHECK(slotLayout.fields.size() == 1u);

  primec::ir_lowerer::StructArrayTypeInfo arrayInfo;
  CHECK(unpacked.structArrayInfoAdapters.resolveStructArrayTypeInfoFromPath("/pkg/MyStruct", arrayInfo));
  CHECK(arrayInfo.elementKind == ValueKind::Int32);

  const size_t instructionBefore = function.instructions.size();
  unpacked.runtimeErrorAndStringLiteralSetup.runtimeErrorEmitters.emitArrayIndexOutOfBounds();
  CHECK(function.instructions.size() > instructionBefore);
}

TEST_CASE("ir lowerer on_error helpers reject unknown handler") {
  primec::Transform onError;
  onError.name = "on_error";
  onError.templateArgs = {"FileError", "missing"};
  const std::vector<primec::Transform> transforms = {onError};

  std::optional<primec::ir_lowerer::OnErrorHandler> out;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::parseOnErrorTransform(
      transforms,
      "",
      "/main",
      [](const primec::Expr &expr) { return std::string("/") + expr.name(); },
      [](const std::string &) { return false; },
      out,
      error));
  CHECK(error == "unknown on_error handler: /missing");
}

TEST_CASE("ir lowerer setup type helper maps primitive aliases") {
  CHECK(primec::ir_lowerer::valueKindFromTypeName("int") == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("i32") == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("float") == primec::ir_lowerer::LocalInfo::ValueKind::Float32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("f64") == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("bool") == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("string") == primec::ir_lowerer::LocalInfo::ValueKind::String);
}

TEST_CASE("ir lowerer setup type helper maps file and packed error types") {
  CHECK(primec::ir_lowerer::valueKindFromTypeName("FileError") == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("/std/file/FileError") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("ImageError") == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("/std/image/ImageError") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("ContainerError") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("/std/collections/ContainerError") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("GfxError") == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("/std/gfx/GfxError") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("File<Read>") == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("/std/file/File<Read>") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("File<Write>") == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer setup type helper returns unknown for unsupported names") {
  CHECK(primec::ir_lowerer::valueKindFromTypeName("Vec3") == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("Result<FileError>") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup type helper maps value kinds to type names") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::Int32) == "i32");
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::Int64) == "i64");
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::UInt64) == "u64");
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::Float32) == "f32");
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::Float64) == "f64");
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::Bool) == "bool");
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::String) == "string");
}

TEST_CASE("ir lowerer setup type helper returns empty name for unknown kind") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;
  CHECK(primec::ir_lowerer::typeNameForValueKind(ValueKind::Unknown).empty());
}

TEST_CASE("ir lowerer setup type helper resolves method receiver local targets") {
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  std::string typeName;
  std::string resolvedTypePath;

  LocalInfo arrayLocal;
  arrayLocal.kind = LocalInfo::Kind::Array;
  CHECK(resolveReceiverTypeAsLegacyOutParams(arrayLocal, typeName, resolvedTypePath));
  CHECK(typeName == "array");
  CHECK(resolvedTypePath.empty());

  LocalInfo structArrayLocal;
  structArrayLocal.kind = LocalInfo::Kind::Array;
  structArrayLocal.structTypeName = "/pkg/Vec3";
  CHECK(resolveReceiverTypeAsLegacyOutParams(structArrayLocal, typeName, resolvedTypePath));
  CHECK(typeName.empty());
  CHECK(resolvedTypePath == "/pkg/Vec3");

  LocalInfo vectorLocal;
  vectorLocal.kind = LocalInfo::Kind::Vector;
  CHECK(resolveReceiverTypeAsLegacyOutParams(vectorLocal, typeName, resolvedTypePath));
  CHECK(typeName == "vector");
  CHECK(resolvedTypePath.empty());

  // hasKeyValueKinds (IrLowererSharedTypes.h) requires both key and value
  // kinds to be set (not Unknown) to recognize a map local - a bare
  // kind=Value LocalInfo with neither set is not a real map-local shape,
  // so it no longer routes through the map branch. Set both to match the
  // real invariant a map local always carries.
  LocalInfo mapLocal;
  mapLocal.kind = LocalInfo::Kind::Value;
  mapLocal.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  mapLocal.keyValueValueKind = LocalInfo::ValueKind::Int32;
  CHECK(resolveReceiverTypeAsLegacyOutParams(mapLocal, typeName, resolvedTypePath));
  CHECK(typeName == "map");
  CHECK(resolvedTypePath.empty());

  LocalInfo bufferLocal;
  bufferLocal.kind = LocalInfo::Kind::Buffer;
  CHECK(resolveReceiverTypeAsLegacyOutParams(bufferLocal, typeName, resolvedTypePath));
  CHECK(typeName == "Buffer");
  CHECK(resolvedTypePath.empty());

  LocalInfo soaVectorLocal;
  soaVectorLocal.kind = LocalInfo::Kind::Value;
  soaVectorLocal.valueKind = LocalInfo::ValueKind::Unknown;
  soaVectorLocal.isSoaVector = true;
  CHECK(resolveReceiverTypeAsLegacyOutParams(soaVectorLocal, typeName, resolvedTypePath));
  CHECK(typeName == "soa");
  CHECK(resolvedTypePath.empty());

  LocalInfo referenceArrayLocal;
  referenceArrayLocal.kind = LocalInfo::Kind::Reference;
  referenceArrayLocal.referenceToArray = true;
  CHECK(resolveReceiverTypeAsLegacyOutParams(referenceArrayLocal, typeName, resolvedTypePath));
  CHECK(typeName == "array");
  CHECK(resolvedTypePath.empty());

  LocalInfo referenceBufferLocal;
  referenceBufferLocal.kind = LocalInfo::Kind::Reference;
  referenceBufferLocal.referenceToBuffer = true;
  CHECK(resolveReceiverTypeAsLegacyOutParams(referenceBufferLocal, typeName, resolvedTypePath));
  CHECK(typeName == "Buffer");
  CHECK(resolvedTypePath.empty());

  LocalInfo pointerBufferLocal;
  pointerBufferLocal.kind = LocalInfo::Kind::Pointer;
  pointerBufferLocal.pointerToBuffer = true;
  CHECK(resolveReceiverTypeAsLegacyOutParams(pointerBufferLocal, typeName, resolvedTypePath));
  CHECK(typeName == "Buffer");
  CHECK(resolvedTypePath.empty());

  LocalInfo valueLocal;
  valueLocal.kind = LocalInfo::Kind::Value;
  valueLocal.valueKind = LocalInfo::ValueKind::Int64;
  CHECK(resolveReceiverTypeAsLegacyOutParams(valueLocal, typeName, resolvedTypePath));
  CHECK(typeName == "i64");
  CHECK(resolvedTypePath.empty());

  LocalInfo fileLocal;
  fileLocal.kind = LocalInfo::Kind::Value;
  fileLocal.valueKind = LocalInfo::ValueKind::Int64;
  fileLocal.isFileHandle = true;
  fileLocal.structTypeName = "/std/file/File<Read>";
  CHECK(resolveReceiverTypeAsLegacyOutParams(fileLocal, typeName, resolvedTypePath));
  CHECK(typeName == "File");
  CHECK(resolvedTypePath.empty());

  LocalInfo unknownValueLocal;
  unknownValueLocal.kind = LocalInfo::Kind::Value;
  unknownValueLocal.valueKind = LocalInfo::ValueKind::Unknown;
  CHECK(resolveReceiverTypeAsLegacyOutParams(
      unknownValueLocal, typeName, resolvedTypePath));
  CHECK(typeName.empty());
  CHECK(resolvedTypePath.empty());
}

TEST_CASE("ir lowerer setup type helper rejects pointer and non-array reference receivers") {
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  std::string typeName = "stale";
  std::string resolvedTypePath = "stale";

  LocalInfo pointerLocal;
  pointerLocal.kind = LocalInfo::Kind::Pointer;
  CHECK_FALSE(resolveReceiverTypeAsLegacyOutParams(
      pointerLocal, typeName, resolvedTypePath));
  CHECK(typeName.empty());
  CHECK(resolvedTypePath.empty());

  typeName = "stale";
  resolvedTypePath = "stale";
  LocalInfo referenceLocal;
  referenceLocal.kind = LocalInfo::Kind::Reference;
  CHECK_FALSE(resolveReceiverTypeAsLegacyOutParams(
      referenceLocal, typeName, resolvedTypePath));
  CHECK(typeName.empty());
  CHECK(resolvedTypePath.empty());
}

TEST_CASE("ir lowerer setup type helper resolves method receiver call targets") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr arrayCall;
  arrayCall.setKind(primec::Expr::Kind::Call);
  arrayCall.setName("array");
  arrayCall.mutableTemplateArgs() = {"i32"};
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(arrayCall, ValueKind::Unknown) == "array");

  primec::Expr vectorCall;
  vectorCall.setKind(primec::Expr::Kind::Call);
  vectorCall.setName("vector");
  vectorCall.mutableTemplateArgs() = {"i32"};
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(vectorCall, ValueKind::Unknown) ==
        "vector");

  primec::Expr mapCall;
  mapCall.setKind(primec::Expr::Kind::Call);
  mapCall.setName("map");
  mapCall.mutableTemplateArgs() = {"i32", "i64"};
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(mapCall, ValueKind::Unknown) == "map");

  // resolveMethodReceiverTypeNameFromCallExpr's Buffer-constructor
  // detection is gated on the (optional, defaults to unset) resolveExprPath
  // callback resolving the call's scoped spelling - without one supplied,
  // there is no way to recognize a bare "Buffer" call name as the Buffer
  // constructor (getBuiltinCollectionName does not classify "Buffer" as a
  // builtin collection name at all). Supply a minimal realistic
  // resolveExprPath mock, matching how a real caller's scope-aware path
  // resolver would answer for these two specific call shapes.
  auto resolveBufferExprPath = [](const primec::Expr &expr) -> std::string {
    if (expr.name() != "Buffer") {
      return "";
    }
    if (expr.namespacePrefix().empty()) {
      return "Buffer";
    }
    return expr.namespacePrefix() + "/Buffer";
  };

  primec::Expr bufferCall;
  bufferCall.setKind(primec::Expr::Kind::Call);
  bufferCall.setName("Buffer");
  bufferCall.mutableTemplateArgs() = {"i32"};
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(
            bufferCall, ValueKind::Unknown, resolveBufferExprPath) == "Buffer");

  primec::Expr scopedBufferCall = bufferCall;
  scopedBufferCall.setNamespacePrefix("/std/gfx");
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(
            scopedBufferCall, ValueKind::Unknown, resolveBufferExprPath) == "Buffer");

  primec::Expr soaVectorCall;
  soaVectorCall.setKind(primec::Expr::Kind::Call);
  soaVectorCall.setName("soa");
  soaVectorCall.mutableTemplateArgs() = {"Particle"};
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(soaVectorCall, ValueKind::Unknown) ==
        "soa");
}

TEST_CASE("ir lowerer setup type helper falls back for method receiver call targets") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr invalidArrayCall;
  invalidArrayCall.setKind(primec::Expr::Kind::Call);
  invalidArrayCall.setName("array");
  invalidArrayCall.mutableTemplateArgs() = {};
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(invalidArrayCall, ValueKind::Int64) ==
        "i64");

  primec::Expr userCall;
  userCall.setKind(primec::Expr::Kind::Call);
  userCall.setName("/pkg/make");
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(userCall, ValueKind::Float32) == "f32");
  CHECK(primec::ir_lowerer::resolveMethodReceiverTypeNameFromCallExpr(userCall, ValueKind::Unknown).empty());
}

TEST_CASE("ir lowerer setup type helper resolves method receiver struct paths from call expressions") {
  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("Ctor");

  const std::unordered_set<std::string> structNames = {
      "/pkg/Ctor",
      "/imports/Ctor",
      "/std/collections/map/at",
      "/map/at",
  };
  const std::unordered_map<std::string, std::string> importAliases = {
      {"Ctor", "/imports/Ctor"},
      {"MapCanonicalAlias", "std/collections/map/at"},
      {"MapCompatAlias", "map/at"},
      {"MapCanonicalCountRefAlias", "std/collections/map/count_ref"},
      {"MapCompatCountRefAlias", "map/count_ref"},
  };

  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/pkg/Ctor", importAliases, structNames) == "/pkg/Ctor");

  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/Ctor", importAliases, structNames) == "/imports/Ctor");

  receiverCall.setName("MapCanonicalAlias");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCanonicalAlias", importAliases, structNames) == "/std/collections/map/at");

  receiverCall.setName("MapCompatAlias");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCompatAlias", importAliases, structNames) == "/map/at");

  receiverCall.setName("Ctor");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "std/collections/map/at", importAliases, structNames) == "/std/collections/map/at");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "map/at", importAliases, structNames) == "/map/at");

  const std::unordered_set<std::string> canonicalOnlyStructNames = {
      "/std/collections/map/at",
  };
  receiverCall.setName("MapCompatAlias");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCompatAlias", importAliases, canonicalOnlyStructNames)
        .empty());

  const std::unordered_set<std::string> compatOnlyStructNames = {
      "/map/at",
  };
  receiverCall.setName("MapCanonicalAlias");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCanonicalAlias", importAliases, compatOnlyStructNames)
        .empty());

  const std::unordered_set<std::string> canonicalOnlyCountRefStructNames = {
      "/std/collections/map/count_ref",
  };
  receiverCall.setName("MapCompatCountRefAlias");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCompatCountRefAlias", importAliases, canonicalOnlyCountRefStructNames)
        .empty());

  const std::unordered_set<std::string> compatOnlyCountRefStructNames = {
      "/map/count_ref",
  };
  receiverCall.setName("MapCanonicalCountRefAlias");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCanonicalCountRefAlias", importAliases, compatOnlyCountRefStructNames)
        .empty());
}

TEST_CASE("ir lowerer setup type helper keeps direct map access unsafe receiver paths separated") {
  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("MapCompatAlias");

  const std::unordered_map<std::string, std::string> importAliases = {
      {"MapCanonicalAlias", "std/collections/map/at_unsafe"},
      {"MapCompatAlias", "map/at_unsafe"},
  };

  const std::unordered_set<std::string> canonicalOnlyStructNames = {
      "/std/collections/map/at_unsafe",
  };
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCompatAlias", importAliases, canonicalOnlyStructNames)
        .empty());

  const std::unordered_set<std::string> compatOnlyStructNames = {
      "/map/at_unsafe",
  };
  receiverCall.setName("MapCanonicalAlias");
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/MapCanonicalAlias", importAliases, compatOnlyStructNames)
        .empty());
}

TEST_CASE("ir lowerer setup type helper rejects non-struct method receiver call paths") {
  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("Ctor");

  const std::unordered_set<std::string> structNames = {"/pkg/Ctor"};
  const std::unordered_map<std::string, std::string> importAliases = {{"Ctor", "/imports/Ctor"}};

  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/not-struct/Ctor", importAliases, structNames)
        .empty());

  receiverCall.isBinding = true;
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/pkg/Ctor", importAliases, structNames)
        .empty());

  receiverCall.isBinding = false;
  receiverCall.isMethodCall = true;
  CHECK(primec::ir_lowerer::resolveMethodReceiverStructTypePathFromCallExpr(
            receiverCall, "/pkg/Ctor", importAliases, structNames)
        .empty());
}

TEST_SUITE_END();
