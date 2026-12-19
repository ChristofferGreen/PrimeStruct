#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir scope: a null module installs no index") {
  const primec::ir_lowerer::HirLoweringScope scope(static_cast<const primec::HirModule *>(nullptr));
  CHECK(primec::ir_lowerer::currentHirIndex() == nullptr);
}

TEST_CASE("hir scope: an inner scope keeps the outer one") {
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  primec::HirModule passed;
  const primec::ir_lowerer::HirLoweringScope outer(&passed);
  const primec::HirModule innerModule = primec::testing::hirForLowering(program, semanticProgram);
  const primec::ir_lowerer::HirLoweringScope inner(innerModule);
  const primec::HirIndex *index = primec::ir_lowerer::currentHirIndex();
  REQUIRE(index != nullptr);
  CHECK(&index->module() == &passed);
}

TEST_SUITE_END();
