#include "test_ir_pipeline_validation_callback_factories.h"
#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "tests/support/ir_lowerer/IrLowererBindingTypeHelpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

// A binding the lowerer builds around the expression with node id 88: it has no local of its own.
primec::Expr hiddenBinding() {
  primec::Expr binding;
  binding.setKind(primec::Expr::Kind::Call);
  binding.isBinding = true;
  binding.setName("__hidden_read_3");
  binding.rewrittenFromNodeId = 88;
  return binding;
}

} // namespace

TEST_CASE("ir lowerer hidden binding spells a type only when its creator attaches one") {
  HirNodeTypesScope hir;
  hir.expr(88, "i32").install();

  const uint64_t before = primec::ir_lowerer::bindingFallbackReadCount();

  primec::Expr untyped = hiddenBinding();
  CHECK_FALSE(primec::ir_lowerer::bindingSpellsTypeInHir(untyped));

  primec::Expr typed = hiddenBinding();
  primec::Transform vectorType;
  vectorType.name = "vector";
  vectorType.templateArgs.push_back("i32");
  typed.mutableTransforms().push_back(vectorType);
  CHECK(primec::ir_lowerer::bindingSpellsTypeInHir(typed));

  primec::Transform mutTransform;
  mutTransform.name = "mut";
  typed.mutableTransforms().push_back(mutTransform);
  CHECK(primec::ir_lowerer::bindingSpellsTypeInHir(typed));

  // The HIR types these bindings: none of the answers counts as a fallback read.
  CHECK(primec::ir_lowerer::bindingFallbackReadCount() == before);
}

TEST_SUITE_END();
