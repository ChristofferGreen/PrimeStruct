#include "test_ir_pipeline_validation_callback_factories.h"
#include "test_ir_pipeline_validation_hir_locals_scope.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

// A constructor field whose predicates are told apart: each adapter answers true only for the slot named in
// `only`, so a predicate handed to the wrong slot shows in the local it describes.
primec::ir_lowerer::InlineStructFieldAdapters fieldAdaptersAnsweringOnly(const std::string &only) {
  primec::ir_lowerer::InlineStructFieldAdapters adapters;
  adapters.isBindingMutable = [only](const primec::ir_lowerer::HirExprView &) {
    return only == "mutable";
  };
  adapters.isFileErrorBinding = [only](const primec::ir_lowerer::HirExprView &) {
    return only == "fileError";
  };
  adapters.isStringBinding = [only](const primec::ir_lowerer::HirExprView &) {
    return only == "string";
  };
  adapters.bindingKind = [](const primec::ir_lowerer::HirExprView &) {
    return primec::ir_lowerer::LocalInfo::Kind::Value;
  };
  adapters.bindingValueKind = [](const primec::ir_lowerer::HirExprView &,
                                 primec::ir_lowerer::LocalInfo::Kind) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  };
  adapters.inferExprKind = [](const primec::ir_lowerer::HirExprView &,
                              const primec::ir_lowerer::LocalMap &) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };
  adapters.setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                      primec::ir_lowerer::LocalInfo &) {};
  adapters.applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {};
  adapters.applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {};
  return adapters;
}

primec::Expr structFieldParameter() {
  primec::Expr field;
  field.setKind(primec::Expr::Kind::Call);
  field.isBinding = true;
  field.semanticNodeId = 7;
  field.setName("x");
  primec::Transform typeTransform;
  typeTransform.name = "i32";
  field.mutableTransforms().push_back(typeTransform);
  return field;
}

} // namespace

TEST_CASE("ir lowerer inline struct field info reads each adapter slot") {
  HirNodeTypesScope hir;
  hir.local(7, "i32", true).install();
  const primec::Expr field = structFieldParameter();

  SUBCASE("mutability comes from isBindingMutable") {
    primec::ir_lowerer::LocalInfo info;
    std::string error;
    REQUIRE(primec::ir_lowerer::inferInlineStructFieldLocalInfo(
        fieldAdaptersAnsweringOnly("mutable"), field, {}, info, error));
    CHECK(info.isMutable);
    CHECK_FALSE(info.isFileError);
    CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  }

  SUBCASE("file error comes from isFileErrorBinding") {
    primec::ir_lowerer::LocalInfo info;
    std::string error;
    REQUIRE(primec::ir_lowerer::inferInlineStructFieldLocalInfo(
        fieldAdaptersAnsweringOnly("fileError"), field, {}, info, error));
    CHECK_FALSE(info.isMutable);
    CHECK(info.isFileError);
    CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  }

  SUBCASE("string comes from isStringBinding") {
    primec::ir_lowerer::LocalInfo info;
    std::string error;
    REQUIRE(primec::ir_lowerer::inferInlineStructFieldLocalInfo(
        fieldAdaptersAnsweringOnly("string"), field, {}, info, error));
    CHECK_FALSE(info.isMutable);
    CHECK_FALSE(info.isFileError);
    CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::String);
  }
}

TEST_SUITE_END();
