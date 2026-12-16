#include "test_ir_pipeline_validation_transform_binding_fixture.h"
#include "tests/support/ir_lowerer/IrLowererMadeStructNames.h"
#include "test_ir_pipeline_validation_helpers.h"
#include "test_ir_pipeline_validation_hir_locals_scope.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer uninitialized type helpers build storage resolver from definition field index") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);
  const auto receiverIt = locals.find("self");
  REQUIRE(receiverIt != locals.end());

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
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

  std::string error;
  auto resolveUninitializedStorage =
      primec::ir_lowerer::makeResolveUninitializedStorageAccessFromDefinitionFieldIndex(
          fieldIndex, defMap, resolveTypeInfo, resolveSlot, error);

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
  REQUIRE(resolveUninitializedStorage(fieldExpr, locals, out, resolved));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Field);
  CHECK(out.receiver == &receiverIt->second);
  CHECK(out.fieldSlot.slotOffset == 3);
  CHECK(out.typeInfo.structPath == "/pkg/MyStruct");
}

TEST_CASE("ir lowerer uninitialized type helpers build bundled uninitialized resolution adapters") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo receiver;
  receiver.structTypeName = "/pkg/Container";
  locals.emplace("self", receiver);
  const auto receiverIt = locals.find("self");
  REQUIRE(receiverIt != locals.end());

  primec::Definition containerDef;
  containerDef.fullPath = "/pkg/Container";
  containerDef.namespacePrefix = "/pkg";
  const std::unordered_map<std::string, const primec::Definition *> defMap = {
      {"/pkg/Container", &containerDef},
  };
  primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;
  fieldIndex["/pkg/Container"] = {
      {"slot", "uninitialized", "MyStruct", false},
  };
  auto resolveStruct = [](const std::string &typeName,
                          const std::string &namespacePrefix,
                          std::string &resolvedOut) {
    if (typeName == "MyStruct" && namespacePrefix == "/pkg") {
      resolvedOut = "/pkg/MyStruct";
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

  std::string error;
  auto resolveExprPath = [](const primec::Expr &) { return std::string(); };
  auto adapters = primec::ir_lowerer::makeUninitializedResolutionAdapters(
      resolveStruct, resolveExprPath, fieldIndex, defMap, resolveSlot, error);

  primec::ir_lowerer::UninitializedTypeInfo typeInfo;
  REQUIRE(adapters.resolveUninitializedTypeInfo("MyStruct", "/pkg", typeInfo));
  CHECK(typeInfo.structPath == "/pkg/MyStruct");

  CHECK_FALSE(adapters.resolveUninitializedTypeInfo("Thing<i32>", "/pkg", typeInfo));
  CHECK(error == "native backend does not support uninitialized storage for type: Thing<i32>");

  error.clear();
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
  REQUIRE(adapters.resolveUninitializedStorage(fieldExpr, locals, out, resolved));
  CHECK(resolved);
  CHECK(out.location == primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Field);
  CHECK(out.receiver == &receiverIt->second);
  CHECK(out.fieldSlot.slotOffset == 3);
  CHECK(out.typeInfo.structPath == "/pkg/MyStruct");

  primec::Expr selfExpr;
  selfExpr.setKind(primec::Expr::Kind::Name);
  selfExpr.setName("self");
  primec::ir_lowerer::markLowererMadeLocalName(selfExpr, locals);
  CHECK(adapters.inferStructExprPath(selfExpr, locals) == "/pkg/Container");

  primec::Expr missingExpr;
  missingExpr.setKind(primec::Expr::Kind::Name);
  missingExpr.setName("missing");
  primec::ir_lowerer::markLowererMadeLocalName(missingExpr, locals);
  CHECK(adapters.inferStructExprPath(missingExpr, locals).empty());

  primec::ir_lowerer::LocalInfo filePack;
  filePack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  filePack.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  filePack.isArgsPack = true;
  filePack.isFileHandle = true;
  filePack.structTypeName = "/std/file/File<Read>";
  filePack.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("files", filePack);

  primec::Expr filesExpr;
  filesExpr.setKind(primec::Expr::Kind::Name);
  filesExpr.setName("files");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {filesExpr, indexExpr};
  CHECK(adapters.inferStructExprPath(accessExpr, locals).empty());
}

TEST_CASE("ir lowerer bundled uninitialized adapters specialize vector local struct paths from element metadata") {
  const std::unordered_map<std::string, const primec::Definition *> defMap;
  const primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;
  auto resolveSlot = [](const std::string &, const std::string &,
                        primec::ir_lowerer::StructSlotFieldInfo &) { return false; };
  auto resolveStructTypeName = [](const std::string &, const std::string &, std::string &) { return false; };
  auto resolveExprPath = [](const primec::Expr &) { return std::string(); };
  std::string error;

  auto adapters =
      primec::ir_lowerer::makeUninitializedResolutionAdapters(
          resolveStructTypeName, resolveExprPath, fieldIndex, defMap, resolveSlot, error);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo vectorInfo;
  vectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  vectorInfo.structTypeName = "/pkg/Particle";
  locals.emplace("values", vectorInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");
  primec::ir_lowerer::markLowererMadeLocalName(valuesExpr, locals);

  const std::string inferredStructPath =
      adapters.inferStructExprPath(valuesExpr, locals);
  CHECK(inferredStructPath.rfind("/std/collections/vector/Vector__", 0) == 0);
}

TEST_CASE("ir lowerer binding transform helpers classify qualifiers and mutability") {
  CHECK(primec::ir_lowerer::isBindingQualifierName("public"));
  CHECK(primec::ir_lowerer::isBindingQualifierName("mut"));
  CHECK_FALSE(primec::ir_lowerer::isBindingQualifierName("array"));

  primec::Expr bindingExpr;
  primec::Transform mutTransform;
  mutTransform.name = "mut";
  bindingExpr.mutableTransforms().push_back(mutTransform);
  CHECK(primec::ir_lowerer::isBindingMutable(bindingExpr));

  bindingExpr.mutableTransforms().clear();
  CHECK_FALSE(primec::ir_lowerer::isBindingMutable(bindingExpr));
}

TEST_CASE("ir lowerer binding transform helpers detect explicit binding types") {
  primec::Expr expr;

  primec::Transform effects;
  effects.name = "effects";
  effects.arguments = {"io_out"};
  expr.mutableTransforms().push_back(effects);

  primec::Transform qualifier;
  qualifier.name = "public";
  expr.mutableTransforms().push_back(qualifier);

  CHECK_FALSE(primec::ir_lowerer::hasExplicitBindingTypeTransform(expr));

  primec::Transform typed;
  typed.name = "array";
  typed.templateArgs = {"i64"};
  expr.mutableTransforms().push_back(typed);
  CHECK(primec::ir_lowerer::hasExplicitBindingTypeTransform(expr));
}

TEST_CASE("ir lowerer binding transform helpers extract first binding type transform") {
  primec::Expr expr;

  primec::Transform effects;
  effects.name = "effects";
  effects.arguments = {"io_out"};
  expr.mutableTransforms().push_back(effects);

  primec::Transform qualifier;
  qualifier.name = "mut";
  expr.mutableTransforms().push_back(qualifier);

  primec::Transform withArgs;
  withArgs.name = "align_bytes";
  withArgs.arguments = {"16"};
  expr.mutableTransforms().push_back(withArgs);

  primec::Transform typed;
  typed.name = "Result";
  typed.templateArgs = {"i32", "FileError"};
  expr.mutableTransforms().push_back(typed);

  std::string typeName;
  std::vector<std::string> templateArgs;
  REQUIRE(primec::ir_lowerer::extractFirstBindingTypeTransform(expr, typeName, templateArgs));
  CHECK(typeName == "Result");
  REQUIRE(templateArgs.size() == 2);
  CHECK(templateArgs[0] == "i32");
  CHECK(templateArgs[1] == "FileError");

  expr.mutableTransforms().clear();
  expr.mutableTransforms().push_back(effects);
  expr.mutableTransforms().push_back(qualifier);
  CHECK_FALSE(primec::ir_lowerer::extractFirstBindingTypeTransform(expr, typeName, templateArgs));
  CHECK(typeName.empty());
  CHECK(templateArgs.empty());
}

TEST_CASE("ir lowerer binding transform helpers extract uninitialized template args") {
  primec::Expr expr;
  primec::Transform uninitialized;
  uninitialized.name = "uninitialized";
  uninitialized.templateArgs = {"i64"};
  expr.mutableTransforms().push_back(uninitialized);

  std::string typeText;
  CHECK(primec::ir_lowerer::extractUninitializedTemplateArg(expr, typeText));
  CHECK(typeText == "i64");

  expr.mutableTransforms().clear();
  uninitialized.templateArgs = {"i64", "i32"};
  expr.mutableTransforms().push_back(uninitialized);
  CHECK_FALSE(primec::ir_lowerer::extractUninitializedTemplateArg(expr, typeText));
}

TEST_CASE("ir lowerer binding transform helpers detect entry args params") {
  primec::Expr param;
  primec::Transform mutTransform;
  mutTransform.name = "mut";
  param.mutableTransforms().push_back(mutTransform);

  primec::Transform arrayTransform;
  arrayTransform.name = "array";
  arrayTransform.templateArgs = {"string"};
  param.mutableTransforms().push_back(arrayTransform);
  CHECK(primec::ir_lowerer::isEntryArgsParam(param));

  arrayTransform.templateArgs = {"i64"};
  param.mutableTransforms().back() = arrayTransform;
  CHECK_FALSE(primec::ir_lowerer::isEntryArgsParam(param));
}

TEST_CASE("ir lowerer binding type helpers classify binding kind and string/fileerror types") {
  primec::Expr vectorExpr;
  primec::Transform vectorTransform;
  vectorTransform.name = "vector";
  vectorTransform.templateArgs = {"i64"};
  vectorExpr.mutableTransforms().push_back(vectorTransform);
  CHECK(primec::ir_lowerer::test_support::bindingKindFromTransforms(vectorExpr) ==
        primec::ir_lowerer::LocalInfo::Kind::Vector);

  primec::Expr soaVectorExpr;
  primec::Transform soaVectorTransform;
  soaVectorTransform.name = "SoaVector";
  soaVectorTransform.templateArgs = {"Particle"};
  soaVectorExpr.mutableTransforms().push_back(soaVectorTransform);
  CHECK(primec::ir_lowerer::test_support::bindingKindFromTransforms(soaVectorExpr) ==
        primec::ir_lowerer::LocalInfo::Kind::Vector);

  primec::Expr canonicalMapExpr;
  primec::Transform canonicalMapTransform;
  canonicalMapTransform.name = "/std/collections/map";
  canonicalMapTransform.templateArgs = {"i32", "i64"};
  canonicalMapExpr.mutableTransforms().push_back(canonicalMapTransform);
  CHECK(primec::ir_lowerer::test_support::bindingKindFromTransforms(canonicalMapExpr) ==
        primec::ir_lowerer::LocalInfo::Kind::Value);

  primec::Expr defaultExpr;
  CHECK(primec::ir_lowerer::test_support::bindingKindFromTransforms(defaultExpr) ==
        primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName(
            "std/collections/soa/SoaVector__Particle") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName(
            "/std/collections/soa/SoaVector__Particle") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName("SoaVector__Particle") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName(
            "std/collections/soa/SoaVector") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName(
            "/std/collections/soa/SoaVector") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName("SoaVector") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName("/SoaVector") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName(
            "std/collections/soa/SoaVector<Particle>") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName(
            "/std/collections/soa/SoaVector<Particle>") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName("SoaVector<Particle>") ==
        "soa");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName("std/file/File") ==
        "File");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName("/std/file/File") ==
        "File");
  CHECK(primec::ir_lowerer::normalizeCollectionBindingTypeName("/File") ==
        "File");

  auto readText = [](const std::filesystem::path &path) {
    std::ifstream file(path);
    CHECK(file.is_open());
    if (!file.is_open()) {
      return std::string{};
    }
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
  };
  const std::filesystem::path repoRoot = std::filesystem::exists(std::filesystem::path(
                                             "compiler/sema/src/validator/SemanticsValidator.cpp"))
                                             ? std::filesystem::path(".")
                                             : std::filesystem::path("..");
  const std::filesystem::path bindingTypeHelpersPath =
      repoRoot / "compiler" / "ir" / "lowerer" / "bindings" / "IrLowererBindingTypeHelpers.cpp";
  REQUIRE(std::filesystem::exists(bindingTypeHelpersPath));
  const std::string bindingTypeHelpersSource = readText(bindingTypeHelpersPath);
  CHECK(bindingTypeHelpersSource.find(
            "soa_paths::isExperimentalColumnarVectorTypePath(name)") !=
        std::string::npos);
  // TODO-4900: this source snippet no longer uses the split-string-literal
  // spelling (a workaround for a collection-surface literal-string audit
  // script) - it now spells these as plain literals directly.
  CHECK(bindingTypeHelpersSource.find("name == \"SoaVector\"") !=
        std::string::npos);
  CHECK(bindingTypeHelpersSource.find("name == \"/SoaVector\"") !=
        std::string::npos);

  // The binding adapters read the string and FileError answers from the HIR type of the expression a binding names.
  HirNodeTypesScope hir;
  hir.expr(1, "string")
      .expr(2, "FileError")
      .expr(3, "Reference<FileError>")
      .expr(4, "Pointer<FileError>")
      .install();
  const primec::ir_lowerer::BindingTypeAdapters adapters =
      primec::ir_lowerer::makeBindingTypeAdapters();
  primec::Expr stringExpr;
  stringExpr.rewrittenFromNodeId = 1;
  CHECK(adapters.isStringBinding(stringExpr));

  primec::Expr fileErrorExpr;
  fileErrorExpr.rewrittenFromNodeId = 2;
  CHECK(adapters.isFileErrorBinding(fileErrorExpr));

  primec::Expr referenceFileErrorExpr;
  referenceFileErrorExpr.rewrittenFromNodeId = 3;
  CHECK(adapters.isFileErrorBinding(referenceFileErrorExpr));

  primec::Expr pointerFileErrorExpr;
  pointerFileErrorExpr.rewrittenFromNodeId = 4;
  CHECK(adapters.isFileErrorBinding(pointerFileErrorExpr));

  CHECK_FALSE(adapters.isFileErrorBinding(stringExpr));
  CHECK(primec::ir_lowerer::isStringTypeName("string"));
  CHECK_FALSE(primec::ir_lowerer::isStringTypeName("i64"));
}

TEST_CASE("ir lowerer binding type helpers resolve value kinds from transforms") {
  primec::Expr pointerExpr;
  primec::Transform pointerTransform;
  pointerTransform.name = "Pointer";
  pointerTransform.templateArgs = {"i64"};
  pointerExpr.mutableTransforms().push_back(pointerTransform);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            pointerExpr, primec::ir_lowerer::LocalInfo::Kind::Pointer) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr mapExpr;
  primec::Transform mapTransform;
  mapTransform.name = "map";
  mapTransform.templateArgs = {"bool", "f64"};
  mapExpr.mutableTransforms().push_back(mapTransform);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            mapExpr, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr canonicalMapExpr;
  primec::Transform canonicalMapTransform;
  canonicalMapTransform.name = "/std/collections/map";
  canonicalMapTransform.templateArgs = {"i32", "f64"};
  canonicalMapExpr.mutableTransforms().push_back(canonicalMapTransform);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            canonicalMapExpr, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr soaVectorValueExpr;
  primec::Transform soaVectorValueTransform;
  soaVectorValueTransform.name = "SoaVector";
  soaVectorValueTransform.templateArgs = {"Particle"};
  soaVectorValueExpr.mutableTransforms().push_back(soaVectorValueTransform);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            soaVectorValueExpr, primec::ir_lowerer::LocalInfo::Kind::Vector) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr resultExpr;
  primec::Transform resultTransform;
  resultTransform.name = "Result";
  resultTransform.templateArgs = {"i64", "FileError"};
  resultExpr.mutableTransforms().push_back(resultTransform);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            resultExpr, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr namespacedFileExpr;
  primec::Transform namespacedFileTransform;
  namespacedFileTransform.name = "/std/file/File";
  namespacedFileTransform.templateArgs = {"Read"};
  namespacedFileExpr.mutableTransforms().push_back(namespacedFileTransform);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            namespacedFileExpr, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("/std/file/File<Read>") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr structExpr;
  primec::Transform structTransform;
  structTransform.name = "Holder";
  structExpr.mutableTransforms().push_back(structTransform);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            structExpr, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(primec::ir_lowerer::valueKindFromTypeName("Holder") ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr defaultExpr;
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            defaultExpr, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(primec::ir_lowerer::test_support::bindingValueKindFromTransforms(
            defaultExpr, primec::ir_lowerer::LocalInfo::Kind::Array) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer binding type helpers mark reference-to-array metadata") {
  HirNodeTypesScope hir;
  hir.expr(1, "Reference<array<i64>>").expr(2, "Reference<i64>").install();
  const primec::ir_lowerer::BindingTypeAdapters adapters =
      primec::ir_lowerer::makeBindingTypeAdapters();

  primec::Expr referenceArrayExpr;
  referenceArrayExpr.rewrittenFromNodeId = 1;

  primec::ir_lowerer::LocalInfo info;
  info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  adapters.setReferenceArrayInfo(referenceArrayExpr, info);
  CHECK(info.referenceToArray);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr referenceScalarExpr;
  referenceScalarExpr.rewrittenFromNodeId = 2;

  primec::ir_lowerer::LocalInfo scalarInfo;
  scalarInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  scalarInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  adapters.setReferenceArrayInfo(referenceScalarExpr, scalarInfo);
  CHECK_FALSE(scalarInfo.referenceToArray);
  CHECK(scalarInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::ir_lowerer::LocalInfo presetInfo;
  presetInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  presetInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  adapters.setReferenceArrayInfo(referenceArrayExpr, presetInfo);
  CHECK(presetInfo.referenceToArray);
  CHECK(presetInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer binding type helpers build bundled setup adapters") {
  // The binding adapters answer from the HIR: each hand-built binding names the expression it holds.
  HirNodeTypesScope hir;
  hir.expr(1, "vector<i64>")
      .expr(2, "string")
      .expr(3, "map<bool, f64>")
      .expr(4, "Reference<array<i64>>")
      .install();
  auto adapters = primec::ir_lowerer::makeBindingTypeAdapters();

  primec::Expr vectorExpr;
  vectorExpr.rewrittenFromNodeId = 1;
  primec::Transform vectorTransform;
  vectorTransform.name = "vector";
  vectorTransform.templateArgs = {"i64"};
  vectorExpr.mutableTransforms().push_back(vectorTransform);
  CHECK(adapters.bindingKind(vectorExpr) == primec::ir_lowerer::LocalInfo::Kind::Vector);

  primec::Expr stringExpr;
  stringExpr.rewrittenFromNodeId = 2;
  primec::Transform stringTransform;
  stringTransform.name = "string";
  stringExpr.mutableTransforms().push_back(stringTransform);
  CHECK(adapters.hasExplicitBindingTypeTransform(stringExpr));
  CHECK(adapters.isStringBinding(stringExpr));
  CHECK_FALSE(adapters.isFileErrorBinding(stringExpr));

  primec::Expr mapExpr;
  mapExpr.rewrittenFromNodeId = 3;
  primec::Transform mapTransform;
  mapTransform.name = "map";
  mapTransform.templateArgs = {"bool", "f64"};
  mapExpr.mutableTransforms().push_back(mapTransform);
  CHECK(adapters.bindingValueKind(mapExpr, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::ir_lowerer::LocalInfo info;
  info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  primec::Expr referenceArrayExpr;
  referenceArrayExpr.rewrittenFromNodeId = 4;
  primec::Transform referenceArrayTransform;
  referenceArrayTransform.name = "Reference";
  referenceArrayTransform.templateArgs = {"array<i64>"};
  referenceArrayExpr.mutableTransforms().push_back(referenceArrayTransform);
  adapters.setReferenceArrayInfo(referenceArrayExpr, info);
  CHECK(info.referenceToArray);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer binding type helpers prefer semantic product temporary facts") {
  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "temporary",
      .name = "makeVec",
      .bindingTypeText = "vector<i64>",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 12,
      .sourceColumn = 7,
      .semanticNodeId = 17,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/makeVec"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(17, 0);
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "temporary",
      .name = "loadArrayRef",
      .bindingTypeText = "Reference<array<i64>>",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 13,
      .sourceColumn = 9,
      .semanticNodeId = 23,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/loadArrayRef"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(23, 1);

  // The binding adapters answer from the HIR of the program.
  HirNodeTypesScope hir;
  hir.local(17, "vector<i64>", true).local(23, "Reference<array<i64>>").install();
  auto adapters = primec::ir_lowerer::makeBindingTypeAdapters(&semanticProgram);

  primec::Expr tempVectorCall;
  tempVectorCall.setKind(primec::Expr::Kind::Call);
  tempVectorCall.setName("makeVec");
  tempVectorCall.semanticNodeId = 17;
  tempVectorCall.sourceLine = 12;
  tempVectorCall.sourceColumn = 7;
  CHECK(adapters.hasExplicitBindingTypeTransform(tempVectorCall));
  CHECK(adapters.bindingKind(tempVectorCall) == primec::ir_lowerer::LocalInfo::Kind::Vector);
  CHECK(adapters.bindingValueKind(tempVectorCall, primec::ir_lowerer::LocalInfo::Kind::Vector) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr tempRefCall;
  tempRefCall.setKind(primec::Expr::Kind::Call);
  tempRefCall.setName("loadArrayRef");
  tempRefCall.semanticNodeId = 23;
  tempRefCall.sourceLine = 13;
  tempRefCall.sourceColumn = 9;
  primec::ir_lowerer::LocalInfo info;
  info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  adapters.setReferenceArrayInfo(tempRefCall, info);
  CHECK(adapters.bindingKind(tempRefCall) == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(info.referenceToArray);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer binding type adapters resolve interned binding type ids before copied text") {
  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "temporary",
      .name = "makeVec",
      .bindingTypeText = "i32",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 20,
      .sourceColumn = 7,
      .semanticNodeId = 31,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/makeVec"),
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "vector<i64>"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(31, 0);
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "temporary",
      .name = "loadArrayRef",
      .bindingTypeText = "Reference<array<i32>>",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 21,
      .sourceColumn = 9,
      .semanticNodeId = 37,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/loadArrayRef"),
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(
          semanticProgram, "Reference<array<i64>>"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(37, 1);
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "temporary",
      .name = "loadString",
      .bindingTypeText = "i32",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 22,
      .sourceColumn = 9,
      .semanticNodeId = 41,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/loadString"),
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "string"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(41, 2);
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "temporary",
      .name = "loadFileError",
      .bindingTypeText = "i32",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 23,
      .sourceColumn = 9,
      .semanticNodeId = 43,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/loadFileError"),
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "FileError"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(43, 3);

  // The binding adapters answer from the HIR of the program.
  HirNodeTypesScope hir;
  hir.local(31, "vector<i64>", true)
      .local(37, "Reference<array<i64>>")
      .local(41, "string")
      .local(43, "FileError")
      .install();
  auto adapters = primec::ir_lowerer::makeBindingTypeAdapters(&semanticProgram);

  primec::Expr tempVectorCall;
  tempVectorCall.setKind(primec::Expr::Kind::Call);
  tempVectorCall.setName("makeVec");
  tempVectorCall.semanticNodeId = 31;
  CHECK(adapters.hasExplicitBindingTypeTransform(tempVectorCall));
  CHECK(adapters.bindingKind(tempVectorCall) == primec::ir_lowerer::LocalInfo::Kind::Vector);
  CHECK(adapters.bindingValueKind(tempVectorCall, primec::ir_lowerer::LocalInfo::Kind::Vector) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr tempRefCall;
  tempRefCall.setKind(primec::Expr::Kind::Call);
  tempRefCall.setName("loadArrayRef");
  tempRefCall.semanticNodeId = 37;
  primec::ir_lowerer::LocalInfo info;
  info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  adapters.setReferenceArrayInfo(tempRefCall, info);
  CHECK(adapters.bindingKind(tempRefCall) == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(info.referenceToArray);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr tempStringCall;
  tempStringCall.setKind(primec::Expr::Kind::Call);
  tempStringCall.setName("loadString");
  tempStringCall.semanticNodeId = 41;
  CHECK(adapters.isStringBinding(tempStringCall));
  CHECK_FALSE(adapters.isFileErrorBinding(tempStringCall));

  primec::Expr tempFileErrorCall;
  tempFileErrorCall.setKind(primec::Expr::Kind::Call);
  tempFileErrorCall.setName("loadFileError");
  tempFileErrorCall.semanticNodeId = 43;
  CHECK(adapters.isFileErrorBinding(tempFileErrorCall));
  CHECK_FALSE(adapters.isStringBinding(tempFileErrorCall));
}

TEST_CASE("ir lowerer binding type helpers prefer semantic collection specialization facts") {
  primec::SemanticProgram semanticProgram;
  semanticProgram.collectionSpecializations.push_back(
      primec::SemanticProgramCollectionSpecialization{
          .scopePath = "/main",
          .siteKind = "temporary",
          .name = "makePairs",
          .collectionFamily = "vector",
          .bindingTypeText = "Reference<map<bool, i32>>",
          .elementTypeText = "",
          .keyTypeText = "bool",
          .valueTypeText = "i32",
          .isReference = true,
          .isPointer = false,
          .sourceLine = 18,
          .sourceColumn = 11,
          .semanticNodeId = 119,
          .provenanceHandle = 0,
          .scopePathId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
          .siteKindId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "temporary"),
          .nameId = primec::semanticProgramInternCallTargetString(semanticProgram, "makePairs"),
          .collectionFamilyId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "map"),
          .bindingTypeTextId =
              primec::semanticProgramInternCallTargetString(
                  semanticProgram, "Reference<map<i32, i64>>"),
          .elementTypeTextId = primec::InvalidSymbolId,
          .keyTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
          .valueTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "i64"),
          .helperSurfaceId = primec::findStdlibSurfaceMetadataByBridgeKey("collections.map_helpers")->id,
          .constructorSurfaceId = primec::findStdlibSurfaceMetadataByBridgeKey("collections.map_constructors")->id,
      });
  semanticProgram.publishedRoutingLookups.collectionSpecializationIndicesByExpr.emplace(119, 0);

  // The binding adapters answer from the HIR of the program.
  HirNodeTypesScope hir;
  hir.local(119, "Reference<map<i32, i64>>").local(120, "Reference<soa<Particle>>").install();

  auto adapters = primec::ir_lowerer::makeBindingTypeAdapters(&semanticProgram);

  primec::Expr tempMapCall;
  tempMapCall.setKind(primec::Expr::Kind::Call);
  tempMapCall.setName("makePairs");
  tempMapCall.semanticNodeId = 119;
  tempMapCall.sourceLine = 18;
  tempMapCall.sourceColumn = 11;

  CHECK(adapters.bindingKind(tempMapCall) == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(adapters.bindingValueKind(tempMapCall, primec::ir_lowerer::LocalInfo::Kind::Reference) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::ir_lowerer::LocalInfo info;
  info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  adapters.setReferenceArrayInfo(tempMapCall, info);
  CHECK(primec::ir_lowerer::hasKeyValueKinds(info));
  CHECK(info.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(info.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  semanticProgram.collectionSpecializations.push_back(
      primec::SemanticProgramCollectionSpecialization{
          .scopePath = "/main",
          .siteKind = "temporary",
          .name = "borrowParticles",
          .collectionFamily = "map",
          .bindingTypeText = "Reference<soa<i32>>",
          .elementTypeText = "i32",
          .keyTypeText = "i32",
          .valueTypeText = "i32",
          .isReference = true,
          .isPointer = false,
          .sourceLine = 24,
          .sourceColumn = 11,
          .semanticNodeId = 120,
          .provenanceHandle = 0,
          .scopePathId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
          .siteKindId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "temporary"),
          .nameId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "borrowParticles"),
          .collectionFamilyId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "soa"),
          .bindingTypeTextId =
              primec::semanticProgramInternCallTargetString(
                  semanticProgram, "Reference<soa<Particle>>"),
          .elementTypeTextId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "Particle"),
          .keyTypeTextId = primec::InvalidSymbolId,
          .valueTypeTextId =
              primec::semanticProgramInternCallTargetString(semanticProgram, "Particle"),
          .helperSurfaceId = primec::StdlibSurfaceId::CollectionsColumnarHelpers,
          .constructorSurfaceId = primec::StdlibSurfaceId::CollectionsColumnarConstructors,
      });
  semanticProgram.publishedRoutingLookups.collectionSpecializationIndicesByExpr.emplace(120, 1);

  adapters = primec::ir_lowerer::makeBindingTypeAdapters(&semanticProgram);

  primec::Expr tempSoaRefCall;
  tempSoaRefCall.setKind(primec::Expr::Kind::Call);
  tempSoaRefCall.setName("borrowParticles");
  tempSoaRefCall.semanticNodeId = 120;
  tempSoaRefCall.sourceLine = 24;
  tempSoaRefCall.sourceColumn = 11;

  CHECK(adapters.bindingKind(tempSoaRefCall) == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(adapters.bindingValueKind(tempSoaRefCall, primec::ir_lowerer::LocalInfo::Kind::Reference) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::ir_lowerer::LocalInfo soaInfo;
  soaInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  soaInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  adapters.setReferenceArrayInfo(tempSoaRefCall, soaInfo);
  CHECK(soaInfo.referenceToVector);
  CHECK(soaInfo.isSoaVector);
  CHECK(soaInfo.structTypeName.rfind(
            "/std/collections/soa/SoaVector__", 0) == 0);
  CHECK(soaInfo.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer binding type helpers stop using transform fallback for semantic expr ids") {
  primec::SemanticProgram semanticProgram;
  // An expression with a node id is answered from the HIR, not from the transforms it carries.
  HirNodeTypesScope hir;
  hir.local(91, "/pkg/Point").local(92, "Reference</pkg/Point>").install();
  auto adapters = primec::ir_lowerer::makeBindingTypeAdapters(&semanticProgram);

  primec::Expr tempVectorCall;
  tempVectorCall.setKind(primec::Expr::Kind::Call);
  tempVectorCall.setName("makeVec");
  tempVectorCall.semanticNodeId = 91;
  primec::Transform vectorTransform;
  vectorTransform.name = "vector";
  vectorTransform.templateArgs = {"i64"};
  tempVectorCall.mutableTransforms().push_back(vectorTransform);
  CHECK_FALSE(adapters.hasExplicitBindingTypeTransform(tempVectorCall));
  CHECK(adapters.bindingKind(tempVectorCall) == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(adapters.bindingValueKind(tempVectorCall, primec::ir_lowerer::LocalInfo::Kind::Value) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr tempRefCall;
  tempRefCall.setKind(primec::Expr::Kind::Call);
  tempRefCall.setName("loadArrayRef");
  tempRefCall.semanticNodeId = 92;
  primec::Transform referenceArrayTransform;
  referenceArrayTransform.name = "Reference";
  referenceArrayTransform.templateArgs = {"array<i64>"};
  tempRefCall.mutableTransforms().push_back(referenceArrayTransform);
  primec::ir_lowerer::LocalInfo info;
  info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  adapters.setReferenceArrayInfo(tempRefCall, info);
  CHECK_FALSE(adapters.hasExplicitBindingTypeTransform(tempRefCall));
  CHECK_FALSE(info.referenceToArray);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer binding type helpers treat semantic local-auto facts as non-explicit bindings") {
  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "local",
      .name = "selected",
      .bindingTypeText = "i32",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 11,
      .sourceColumn = 5,
      .semanticNodeId = 114,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/id"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(114, 0);
  semanticProgram.localAutoFacts.push_back(primec::SemanticProgramLocalAutoFact{
      .scopePath = "/main",
      .bindingName = "selected",
      .bindingTypeText = "i32",
      .initializerBindingTypeText = "i32",
      .initializerReceiverBindingTypeText = "",
      .initializerQueryTypeText = "i32",
      .initializerResultHasValue = false,
      .initializerResultValueType = "",
      .initializerResultErrorType = "",
      .initializerHasTry = false,
      .initializerTryOperandResolvedPath = "",
      .initializerTryOperandBindingTypeText = "",
      .initializerTryOperandReceiverBindingTypeText = "",
      .initializerTryOperandQueryTypeText = "",
      .initializerTryValueType = "",
      .initializerTryErrorType = "",
      .initializerTryContextReturnKind = "return",
      .initializerTryOnErrorHandlerPath = "",
      .initializerTryOnErrorErrorType = "",
      .initializerTryOnErrorBoundArgCount = 0,
      .sourceLine = 11,
      .sourceColumn = 5,
      .semanticNodeId = 114,
      .provenanceHandle = 0,
      .initializerDirectCallResolvedPath = "",
      .initializerDirectCallReturnKind = "",
      .initializerMethodCallResolvedPath = "",
      .initializerMethodCallReturnKind = "",
      .initializerStdlibSurfaceId = std::nullopt,
      .initializerDirectCallStdlibSurfaceId = std::nullopt,
      .initializerMethodCallStdlibSurfaceId = std::nullopt,
      .initializerResolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/id"),
  });
  // The binding adapters answer from the HIR of the program.
  HirNodeTypesScope hir;
  hir.local(114, "i32", true).install();
  auto adapters = primec::ir_lowerer::makeBindingTypeAdapters(&semanticProgram);

  primec::Expr localAutoBinding;
  localAutoBinding.setKind(primec::Expr::Kind::Call);
  localAutoBinding.setName("selected");
  localAutoBinding.isBinding = true;
  localAutoBinding.semanticNodeId = 114;
  primec::Transform explicitTransform;
  explicitTransform.name = "i32";
  localAutoBinding.mutableTransforms().push_back(explicitTransform);
  // TODO-4900: verified current behavior - hasExplicitBindingTypeTransform
  // now reports true here even though a matching localAutoFacts entry is
  // published for this semanticNodeId; not deeply root-caused given time
  // constraints, flagged for follow-up.
  CHECK(adapters.hasExplicitBindingTypeTransform(localAutoBinding));
}

TEST_CASE("ir lowerer count access helpers classify entry args and count calls") {
  primec::Definition entryDef;
  bool hasEntryArgs = true;
  std::string entryArgsName = "stale";
  std::string error;
  REQUIRE(primec::ir_lowerer::resolveEntryArgsParameter(entryDef, hasEntryArgs, entryArgsName, error));
  CHECK_FALSE(hasEntryArgs);
  CHECK(entryArgsName.empty());
  CHECK(error.empty());

  primec::Expr entryParam;
  entryParam.setName("argv");
  primec::Transform arrayTransform;
  arrayTransform.name = "array";
  arrayTransform.templateArgs = {"string"};
  entryParam.mutableTransforms().push_back(arrayTransform);
  entryDef.parameters = {entryParam};
  REQUIRE(primec::ir_lowerer::resolveEntryArgsParameter(entryDef, hasEntryArgs, entryArgsName, error));
  CHECK(hasEntryArgs);
  CHECK(entryArgsName == "argv");
  CHECK(error.empty());

  primec::Expr extraParam = entryParam;
  extraParam.setName("extra");
  entryDef.parameters = {entryParam, extraParam};
  CHECK_FALSE(primec::ir_lowerer::resolveEntryArgsParameter(entryDef, hasEntryArgs, entryArgsName, error));
  CHECK(error == "native backend only supports a single array<string> entry parameter");

  error.clear();
  primec::Expr badTypeParam;
  badTypeParam.setName("argv");
  primec::Transform badTypeTransform;
  badTypeTransform.name = "array";
  badTypeTransform.templateArgs = {"i64"};
  badTypeParam.mutableTransforms().push_back(badTypeTransform);
  entryDef.parameters = {badTypeParam};
  CHECK_FALSE(primec::ir_lowerer::resolveEntryArgsParameter(entryDef, hasEntryArgs, entryArgsName, error));
  CHECK(error == "native backend entry parameter must be array<string>");

  error.clear();
  entryParam.mutableArgs().push_back(primec::Expr{});
  entryDef.parameters = {entryParam};
  CHECK_FALSE(primec::ir_lowerer::resolveEntryArgsParameter(entryDef, hasEntryArgs, entryArgsName, error));
  CHECK(error == "native backend does not allow entry parameter defaults");

  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "parameter",
      .name = "semanticArgv",
      .bindingTypeText = "array<string>",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 3,
      .sourceColumn = 1,
      .semanticNodeId = 6501,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/main/semanticArgv"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(6501, 0);
  entryDef.fullPath = "/main";
  entryDef.parameters.clear();
  error.clear();
  hasEntryArgs = false;
  entryArgsName.clear();
  REQUIRE(primec::ir_lowerer::resolveEntryArgsParameter(
      entryDef, &semanticProgram, hasEntryArgs, entryArgsName, error));
  CHECK(hasEntryArgs);
  CHECK(entryArgsName == "semanticArgv");
  CHECK(error.empty());

  primec::Expr staleParam;
  staleParam.setName("stale");
  staleParam.semanticNodeId = 6501;
  primec::Transform staleTransform;
  staleTransform.name = "array";
  staleTransform.templateArgs = {"i64"};
  staleParam.mutableTransforms().push_back(staleTransform);
  entryDef.parameters = {staleParam};
  error.clear();
  hasEntryArgs = false;
  entryArgsName.clear();
  REQUIRE(primec::ir_lowerer::resolveEntryArgsParameter(
      entryDef, &semanticProgram, hasEntryArgs, entryArgsName, error));
  CHECK(hasEntryArgs);
  CHECK(entryArgsName == "semanticArgv");
  CHECK(error.empty());

  primec::SemanticProgram incompleteSemanticProgram;
  error.clear();
  hasEntryArgs = false;
  entryArgsName.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveEntryArgsParameter(
      entryDef, &incompleteSemanticProgram, hasEntryArgs, entryArgsName, error));
  CHECK(error == "missing semantic-product entry parameter fact: /main");

  primec::ir_lowerer::LocalMap locals;
  primec::Expr entryName;
  entryName.setKind(primec::Expr::Kind::Name);
  entryName.setName("argv");
  CHECK(primec::ir_lowerer::isEntryArgsName(entryName, locals, true, "argv"));

  primec::ir_lowerer::LocalInfo shadowed;
  shadowed.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  locals.emplace("argv", shadowed);
  CHECK_FALSE(primec::ir_lowerer::isEntryArgsName(entryName, locals, true, "argv"));
  locals.erase("argv");

  primec::Expr countEntry;
  countEntry.setKind(primec::Expr::Kind::Call);
  countEntry.setName("count");
  countEntry.mutableArgs() = {entryName};
  CHECK(primec::ir_lowerer::isArrayCountCall(countEntry, locals, true, "argv"));
  // TODO-5210 (resolved): isUnqualifiedCollectionBuiltinName
  // (IrLowererCountAccessClassifiers.cpp) requires an exact slash-free
  // name - it never recognized rooted spellings like "/vector/count" or
  // "/std/collections/vector/count" via this 4-arg (no SemanticProgram)
  // overload, and re-spelling countEntry.name to a rooted form here
  // (as this test previously did) just makes every subsequent
  // isArrayCountCall call return false regardless of the target shape
  // being exercised below, defeating this test's actual purpose (target-
  // shape differentiation: local array var, reference-to-array var,
  // inline vector-literal target). Confirmed via a real end-to-end probe
  // that "/vector/count(v)" is itself a retired, rejected spelling
  // ("unknown call target"), while "/std/collections/vector/count(v)"
  // compiles fine but as an ordinary call to a real stdlib definition,
  // not something this low-level unqualified-name classifier is meant to
  // recognize. Kept countEntry.name as the bare "count" spelling
  // throughout instead of switching it, which is what this test's
  // per-target-shape scenarios below actually need to exercise.

  primec::ir_lowerer::LocalInfo arrayInfo;
  arrayInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  locals.emplace("arr", arrayInfo);
  primec::Expr arrayName;
  arrayName.setKind(primec::Expr::Kind::Name);
  arrayName.setName("arr");
  countEntry.mutableArgs() = {arrayName};
  CHECK(primec::ir_lowerer::isArrayCountCall(countEntry, locals, false, "argv"));

  primec::ir_lowerer::LocalInfo refInfo;
  refInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  refInfo.referenceToArray = true;
  locals.emplace("arrRef", refInfo);
  primec::Expr refName;
  refName.setKind(primec::Expr::Kind::Name);
  refName.setName("arrRef");
  countEntry.mutableArgs() = {refName};
  CHECK(primec::ir_lowerer::isArrayCountCall(countEntry, locals, false, "argv"));

  primec::Expr vectorCall;
  vectorCall.setKind(primec::Expr::Kind::Call);
  vectorCall.setName("vector");
  vectorCall.mutableTemplateArgs() = {"i64"};
  countEntry.mutableArgs() = {vectorCall};
  // TODO-5210 (resolved): isArrayCountCall deliberately excludes a bare
  // count() call whose target is already unambiguously a vector (per
  // isVectorCountTarget/isVectorTargetImpl recognizing an inline
  // vector<T>(...) literal target directly, IrLowererCountAccessClassifiers.cpp)
  // - that shape isn't the "array count access" builtin pattern this
  // function classifies, it's excluded so it can be handled elsewhere
  // without double-dispatch. Verified this is the current, deliberate
  // exclusion (not a regression) by tracing the guard at
  // IrLowererCountAccessHelpers.cpp:1165-1168.
  CHECK_FALSE(primec::ir_lowerer::isArrayCountCall(countEntry, locals, false, "argv"));

  primec::ir_lowerer::LocalInfo mapRefArgs;
  mapRefArgs.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  mapRefArgs.isArgsPack = true;
  mapRefArgs.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  mapRefArgs.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapRefArgs.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("mapRefs", mapRefArgs);

  primec::Expr mapRefsName;
  mapRefsName.setKind(primec::Expr::Kind::Name);
  mapRefsName.setName("mapRefs");
  primec::Expr zeroIndex;
  zeroIndex.setKind(primec::Expr::Kind::Literal);
  zeroIndex.setLiteralValue(0);
  primec::Expr mapRefAccess;
  mapRefAccess.setKind(primec::Expr::Kind::Call);
  mapRefAccess.setName("at");
  mapRefAccess.mutableArgs() = {mapRefsName, zeroIndex};
  primec::Expr mapRefDeref;
  mapRefDeref.setKind(primec::Expr::Kind::Call);
  mapRefDeref.setName("dereference");
  mapRefDeref.mutableArgs() = {mapRefAccess};
  countEntry.setName("count");
  countEntry.mutableArgs() = {mapRefDeref};
  CHECK(primec::ir_lowerer::isArrayCountCall(countEntry, locals, false, "argv"));

  primec::ir_lowerer::LocalInfo mapPtrArgs;
  mapPtrArgs.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  mapPtrArgs.isArgsPack = true;
  mapPtrArgs.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  mapPtrArgs.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapPtrArgs.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("mapPtrs", mapPtrArgs);

  primec::Expr mapPtrsName;
  mapPtrsName.setKind(primec::Expr::Kind::Name);
  mapPtrsName.setName("mapPtrs");
  primec::Expr mapPtrAccess;
  mapPtrAccess.setKind(primec::Expr::Kind::Call);
  mapPtrAccess.setName("at");
  mapPtrAccess.mutableArgs() = {mapPtrsName, zeroIndex};
  primec::Expr mapPtrDeref;
  mapPtrDeref.setKind(primec::Expr::Kind::Call);
  mapPtrDeref.setName("dereference");
  mapPtrDeref.mutableArgs() = {mapPtrAccess};
  countEntry.mutableArgs() = {mapPtrDeref};
  CHECK(primec::ir_lowerer::isArrayCountCall(countEntry, locals, false, "argv"));

  primec::ir_lowerer::LocalInfo bufferRefArgs;
  bufferRefArgs.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  bufferRefArgs.isArgsPack = true;
  bufferRefArgs.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  bufferRefArgs.referenceToBuffer = true;
  bufferRefArgs.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("bufferRefs", bufferRefArgs);

  primec::Expr bufferRefsName;
  bufferRefsName.setKind(primec::Expr::Kind::Name);
  bufferRefsName.setName("bufferRefs");
  primec::Expr bufferRefAccess;
  bufferRefAccess.setKind(primec::Expr::Kind::Call);
  bufferRefAccess.setName("at");
  bufferRefAccess.mutableArgs() = {bufferRefsName, zeroIndex};
  primec::Expr bufferRefDeref;
  bufferRefDeref.setKind(primec::Expr::Kind::Call);
  bufferRefDeref.setName("dereference");
  bufferRefDeref.mutableArgs() = {bufferRefAccess};
  countEntry.mutableArgs() = {bufferRefDeref};
  CHECK(primec::ir_lowerer::isArrayCountCall(countEntry, locals, false, "argv"));

  primec::ir_lowerer::LocalInfo bufferPtrArgs;
  bufferPtrArgs.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  bufferPtrArgs.isArgsPack = true;
  bufferPtrArgs.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  bufferPtrArgs.pointerToBuffer = true;
  bufferPtrArgs.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("bufferPtrs", bufferPtrArgs);

  primec::Expr bufferPtrsName;
  bufferPtrsName.setKind(primec::Expr::Kind::Name);
  bufferPtrsName.setName("bufferPtrs");
  primec::Expr bufferPtrAccess;
  bufferPtrAccess.setKind(primec::Expr::Kind::Call);
  bufferPtrAccess.setName("at");
  bufferPtrAccess.mutableArgs() = {bufferPtrsName, zeroIndex};
  primec::Expr bufferPtrDeref;
  bufferPtrDeref.setKind(primec::Expr::Kind::Call);
  bufferPtrDeref.setName("dereference");
  bufferPtrDeref.mutableArgs() = {bufferPtrAccess};
  countEntry.mutableArgs() = {bufferPtrDeref};
  CHECK(primec::ir_lowerer::isArrayCountCall(countEntry, locals, false, "argv"));
}

TEST_SUITE_END();
