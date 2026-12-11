#include "SsaTestModules.h"
#include "primec/ir/ssa/SsaDominators.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include "third_party/doctest.h"

#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.verifier");

namespace {

using namespace ssa_test;
using primec::SsaVerifierDiagnostic;

std::vector<SsaVerifierDiagnostic> verify(const SsaModule &module) {
  std::vector<SsaVerifierDiagnostic> diagnostics;
  primec::verifySsaModule(module, diagnostics);
  return diagnostics;
}

// True when the verifier reports `rule` for the module.
bool reports(const SsaModule &module, const std::string &rule) {
  for (const SsaVerifierDiagnostic &diagnostic : verify(module)) {
    if (diagnostic.rule == rule) {
      return true;
    }
  }
  return false;
}

// The functions of wellFormedModule(): 0 /callee, 1 /main (blocks b0 entry, b1 then, b2 else, b3 join), 2 /loop.
SsaFunction &mainFunction(SsaModule &module) {
  return module.functions[1];
}

} // namespace

TEST_CASE("verifier accepts well-formed modules and prints no findings") {
  const SsaModule module = wellFormedModule();
  std::string error;
  CHECK(primec::verifySsaModule(module, error));
  CHECK(error.empty());
  CHECK(verify(module).empty());
}

TEST_CASE("verifier rule module-entry") {
  SsaModule module = wellFormedModule();
  module.entryIndex = 7;
  CHECK(reports(module, "module-entry"));
  module = wellFormedModule();
  module.functions[2].isImport = true;
  module.functions[2].blocks.clear();
  module.entryIndex = 2;
  CHECK(reports(module, "module-entry"));
  module = wellFormedModule();
  module.entryIndex = -1;
  CHECK_FALSE(reports(module, "module-entry"));
}

TEST_CASE("verifier rule function-shape") {
  SsaModule module = wellFormedModule();
  module.functions[0].isImport = true;
  CHECK(reports(module, "function-shape")); // a declaration with blocks
  module = wellFormedModule();
  module.functions[0].blocks.clear();
  CHECK(reports(module, "function-shape")); // a body with no block
  module = wellFormedModule();
  module.functions[0].returnType = SsaType::U8;
  CHECK(reports(module, "function-shape")); // a return type PSIR has no return opcode for
  module = wellFormedModule();
  module.functions[0].isImport = true;
  module.functions[0].blocks.clear();
  CHECK_FALSE(reports(module, "function-shape"));
}

TEST_CASE("verifier rule value-definition") {
  SsaModule module = wellFormedModule();
  mainFunction(module).addValue(SsaType::I32, false, 0, 0); // never defined
  CHECK(reports(module, "value-definition"));

  module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  function.blocks[2].params = function.blocks[1].params; // one parameter defined by two blocks
  CHECK(reports(module, "value-definition"));

  module = wellFormedModule();
  mainFunction(module).values[3].index = 9; // the table places the result somewhere else
  CHECK(reports(module, "value-definition"));

  module = wellFormedModule();
  mainFunction(module).values[3].type = SsaType::Void;
  CHECK(reports(module, "value-definition"));
}

TEST_CASE("verifier rule entry-block") {
  SsaModule module = wellFormedModule();
  module.functions[0].parameterTypes = {SsaType::I64};
  CHECK(reports(module, "entry-block")); // the entry parameter is i32

  module = wellFormedModule();
  SsaFunction &loop = module.functions[2];
  primec::ssaSetBr(loop, 2, SsaBranchTarget{0, {}}); // the body branches back to the entry block
  CHECK(reports(module, "entry-block"));
}

TEST_CASE("verifier rule terminator") {
  SsaModule module = wellFormedModule();
  mainFunction(module).blocks[3].terminator = {};
  CHECK(reports(module, "terminator")); // no terminator

  module = wellFormedModule();
  mainFunction(module).blocks[1].terminator.onTrue.block = 40;
  CHECK(reports(module, "terminator")); // a target that is no block

  module = wellFormedModule();
  mainFunction(module).blocks[3].terminator.value = 99;
  CHECK(reports(module, "terminator")); // a returned value that is no value
}

TEST_CASE("verifier rule branch-arguments") {
  SsaModule module = wellFormedModule();
  mainFunction(module).blocks[2].terminator.onTrue.args.clear();
  CHECK(reports(module, "branch-arguments")); // b3 takes one argument

  module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  const SsaValueId wide =
      primec::ssaAppendCast(function, 2, function.blocks[2].params[0], SsaType::I64);
  function.blocks[2].terminator.onTrue.args[0] = wide;
  CHECK(reports(module, "branch-arguments")); // an i64 for an i32 parameter
}

TEST_CASE("verifier rule dominance") {
  SsaModule module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  // b3 reads the result of the call in b1, which does not dominate the join.
  const SsaValueId called = function.blocks[1].instructions[0].result;
  function.blocks[3].terminator.value = called;
  CHECK(reports(module, "dominance"));

  module = wellFormedModule();
  SsaFunction &early = mainFunction(module);
  // The comparison reads its own result.
  early.blocks[0].instructions[2].operands[0] = early.blocks[0].instructions[2].result;
  CHECK(reports(module, "dominance"));

  module = wellFormedModule();
  mainFunction(module).blocks[0].instructions[2].operands[0] = 500;
  CHECK(reports(module, "dominance")); // a value that is not in the function
}

TEST_CASE("dominance accepts a value used on a path the definition dominates") {
  SsaModule module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  // %one (entry) is read in b1 and b3: the entry dominates both.
  const SsaValueId one = function.blocks[0].instructions[0].result;
  function.blocks[3].terminator.value = one;
  CHECK_FALSE(reports(module, "dominance"));
}

TEST_CASE("verifier rule operand-types") {
  SsaModule module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  const SsaValueId wide =
      primec::ssaAppendCast(function, 0, function.blocks[0].instructions[0].result, SsaType::F64);
  function.blocks[0].instructions[2].operands[1] = wide; // CmpLtI32 of an f64
  CHECK(reports(module, "operand-types"));

  module = wellFormedModule();
  mainFunction(module).blocks[0].instructions[2].operands.pop_back();
  CHECK(reports(module, "operand-types")); // too few operands

  module = wellFormedModule();
  SsaFunction &caller = mainFunction(module);
  const SsaValueId flag = caller.blocks[0].instructions[2].result;
  caller.blocks[1].instructions[0].operands[0] = flag; // /callee takes an i32, not a bool
  CHECK(reports(module, "operand-types"));
}

TEST_CASE("verifier rule result-types") {
  SsaModule module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  function.values[function.blocks[0].instructions[2].result].type =
      SsaType::I32; // a comparison gives bool
  CHECK(reports(module, "result-types"));

  module = wellFormedModule();
  mainFunction(module).blocks[1].instructions[0].result =
      primec::SsaNoValue; // a call with a result gives none
  CHECK(reports(module, "result-types"));

  module = wellFormedModule();
  SsaFunction &stray = mainFunction(module);
  primec::ssaAppend(
      stray, 0, IrOpcode::PrintI32, 0, {stray.blocks[0].instructions[0].result}, SsaType::I32);
  CHECK(reports(module, "result-types")); // PrintI32 has no result
}

TEST_CASE("verifier rule immediates") {
  SsaModule module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  primec::ssaAppend(function, 0, IrOpcode::Dup, 0, {}, SsaType::Void);
  CHECK(reports(module, "immediates")); // the stack opcodes have no instruction form

  module = wellFormedModule();
  mainFunction(module).blocks[1].instructions[0].imm = 9;
  CHECK(reports(module, "immediates")); // no function 9

  module = wellFormedModule();
  mainFunction(module).blocks[0].instructions[0].isStringLiteral = true;
  CHECK(reports(module, "immediates")); // no string 1
}

TEST_CASE("verifier rules return-type and condition-type") {
  SsaModule module = wellFormedModule();
  mainFunction(module).returnType = SsaType::I64;
  CHECK(reports(module, "return-type")); // ret of an i32 in an i64 function

  module = wellFormedModule();
  primec::ssaSetRetVoid(mainFunction(module), 3);
  CHECK(reports(module, "return-type")); // ret_void in an i32 function

  module = wellFormedModule();
  SsaFunction &function = mainFunction(module);
  const SsaValueId real =
      primec::ssaAppendCast(function, 0, function.blocks[0].instructions[0].result, SsaType::F64);
  function.blocks[0].terminator.value = real;
  CHECK(reports(module, "condition-type"));
}

TEST_CASE("diagnostics are formatted with function, block and value") {
  SsaModule module = wellFormedModule();
  mainFunction(module).blocks[3].terminator.value = 99;
  std::string error;
  CHECK_FALSE(primec::verifySsaModule(module, error));
  CHECK(error.find("[terminator]") == 0);
  CHECK(error.find("function /main") != std::string::npos);
  CHECK(error.find("block b3") != std::string::npos);
  CHECK(error.find("value %99") != std::string::npos);
}

TEST_CASE("dominators of a diamond and a loop") {
  const SsaModule module = wellFormedModule();
  const primec::SsaDominators diamond = primec::computeSsaDominators(module.functions[1]);
  CHECK(diamond.immediateDominator[0] == 0);
  CHECK(diamond.immediateDominator[1] == 0);
  CHECK(diamond.immediateDominator[2] == 0);
  CHECK(diamond.immediateDominator[3] ==
        0); // the join is dominated by the entry, not by either arm
  CHECK(diamond.dominates(0, 3));
  CHECK_FALSE(diamond.dominates(1, 3));
  CHECK_FALSE(diamond.dominates(1, 2));

  const primec::SsaDominators loop = primec::computeSsaDominators(module.functions[2]);
  CHECK(loop.immediateDominator[1] == 0); // header
  CHECK(loop.immediateDominator[2] == 1); // body
  CHECK(loop.immediateDominator[3] == 1); // exit
  CHECK(loop.dominates(1, 2));
  CHECK_FALSE(loop.dominates(2, 1));
  CHECK(loop.reversePostOrder.front() == 0);
}

TEST_CASE("dominators leave an unreachable block without a dominator") {
  SsaModule module = wellFormedModule();
  SsaFunction &function = module.functions[0];
  const SsaBlockId orphan = primec::ssaAddBlock(function, {});
  primec::ssaSetTrap(function, orphan, 1);
  const primec::SsaDominators dominators = primec::computeSsaDominators(function);
  CHECK_FALSE(dominators.isReachable(orphan));
  CHECK_FALSE(dominators.dominates(0, orphan));
  CHECK_FALSE(dominators.dominates(orphan, orphan));
  // An unreachable block is not an error.
  CHECK(verify(module).empty());
}
