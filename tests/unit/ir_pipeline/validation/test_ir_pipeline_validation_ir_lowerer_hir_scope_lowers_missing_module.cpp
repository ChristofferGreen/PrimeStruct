#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir scope: a lowering with no module and a semantic program lowers its own") {
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  CHECK(primec::ir_lowerer::currentHirIndex() == nullptr);
  {
    const primec::ir_lowerer::HirLoweringScope scope(nullptr, program, &semanticProgram);
    CHECK(primec::ir_lowerer::currentHirIndex() != nullptr);
  }
  CHECK(primec::ir_lowerer::currentHirIndex() == nullptr);
}

TEST_CASE("hir scope: a lowering with no module and no semantic program has no index") {
  primec::Program program;
  const primec::ir_lowerer::HirLoweringScope scope(nullptr, program, nullptr);
  CHECK(primec::ir_lowerer::currentHirIndex() == nullptr);
}

TEST_CASE("hir scope: a module that is passed wins over a lowering of the program") {
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  primec::HirModule passed;
  const primec::ir_lowerer::HirLoweringScope scope(&passed, program, &semanticProgram);
  const primec::HirIndex *index = primec::ir_lowerer::currentHirIndex();
  REQUIRE(index != nullptr);
  CHECK(&index->module() == &passed);
}

TEST_CASE("hir scope: an inner scope keeps the outer one") {
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  primec::HirModule passed;
  const primec::ir_lowerer::HirLoweringScope outer(&passed);
  const primec::ir_lowerer::HirLoweringScope inner(nullptr, program, &semanticProgram);
  const primec::HirIndex *index = primec::ir_lowerer::currentHirIndex();
  REQUIRE(index != nullptr);
  CHECK(&index->module() == &passed);
}

TEST_SUITE_END();
