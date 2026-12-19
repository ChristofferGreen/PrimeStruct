#include "test_ir_pipeline_validation_helpers.h"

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

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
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
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> noMathDefMap = {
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
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> badDefMap = {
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

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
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
      [](const primec::ir_lowerer::HirExprView &expr) { return std::string("/") + expr.name(); },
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
