#include "SsaTestModules.h"
#include "primec/ir/IrInliner.h"
#include "primec/ir/IrLinker.h"
#include "primec/ir/ssa/SsaBuilder.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaInlineLink.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "tests/unit/ir_pipeline/optimizer/test_ir_vm_run.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <limits>
#include <string>

TEST_SUITE_BEGIN("primestruct.ir.ssa.verifier");

namespace {

using namespace ssa_test;
using primec::IrForeignImport;
using primec::IrForeignValueKind;
using primec::IrHostImport;
using primec::IrInstruction;
using primec::IrModule;
using primec::IrOpcode;
using primec::IrStructField;
using primec::IrStructLayout;
using primec::SsaBlockId;
using primec::SsaBranchTarget;
using primec::SsaFunction;
using primec::SsaModule;
using primec::SsaType;
using primec::SsaValueId;

void requireValidSsa(const SsaModule &module) {
  std::string error;
  INFO(error);
  REQUIRE(primec::verifySsaModule(module, error));
}

optimizer_test::Outcome runSsa(const SsaModule &module) {
  IrModule psir;
  std::string error;
  INFO(error);
  REQUIRE(primec::convertSsaToPsir(module, psir, error));
  return optimizer_test::run(psir);
}

bool hasCallOp(const SsaFunction &fn, IrOpcode op) {
  for (const primec::SsaBlock &block : fn.blocks) {
    for (const primec::SsaInstruction &inst : block.instructions) {
      if (inst.kind == primec::SsaInstructionKind::Op && inst.op == op) {
        return true;
      }
    }
  }
  return false;
}

bool hasLocalSlot(const SsaFunction &fn, uint64_t slot) {
  for (const primec::SsaBlock &block : fn.blocks) {
    for (const primec::SsaInstruction &inst : block.instructions) {
      if (inst.kind == primec::SsaInstructionKind::Op &&
          (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
           inst.op == IrOpcode::AddressOfLocal) &&
          inst.imm == slot) {
        return true;
      }
    }
  }
  return false;
}

SsaModule makeLeafInlineModule() {
  SsaModule module;

  // 0: /leaf_add(i32, i32) -> i32 (uses local 0 to exercise local shifting)
  {
    SsaFunction fn = makeFunction("/leaf_add", {SsaType::I32, SsaType::I32}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32, SsaType::I32});
    const SsaValueId sum = primec::ssaAppend(
        fn, b0, IrOpcode::AddI32, 0, {fn.blocks[b0].params[0], fn.blocks[b0].params[1]}, SsaType::I32, 11);
    primec::ssaAppend(fn, b0, IrOpcode::StoreLocal, 0, {sum}, SsaType::Void, 12);
    const SsaValueId loaded =
        primec::ssaAppend(fn, b0, IrOpcode::LoadLocal, 0, {}, SsaType::I32, 13);
    primec::ssaSetRet(fn, b0, loaded);
    module.functions.push_back(std::move(fn));
  }

  // 1: /leaf_void() -> void
  {
    SsaFunction fn = makeFunction("/leaf_void", {}, SsaType::Void);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
    const SsaValueId five = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 5, {}, SsaType::I32, 21);
    primec::ssaAppend(fn, b0, IrOpcode::StoreLocal, 0, {five}, SsaType::Void, 22);
    primec::ssaSetRetVoid(fn, b0);
    fn.blocks[b0].terminator.debugId = 23;
    module.functions.push_back(std::move(fn));
  }

  // 2: /main() -> i32 (uses local 0, calls /leaf_void and /leaf_add)
  {
    SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
    const SsaValueId ten = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 10, {}, SsaType::I32, 1);
    primec::ssaAppend(fn, b0, IrOpcode::StoreLocal, 0, {ten}, SsaType::Void, 2);
    primec::ssaAppend(fn, b0, IrOpcode::CallVoid, 1, {}, SsaType::Void, 3);
    const SsaValueId base = primec::ssaAppend(fn, b0, IrOpcode::LoadLocal, 0, {}, SsaType::I32, 4);
    const SsaValueId seven = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 7, {}, SsaType::I32, 5);
    const SsaValueId total =
        primec::ssaAppend(fn, b0, IrOpcode::Call, 0, {base, seven}, SsaType::I32, 6);
    primec::ssaSetRet(fn, b0, total);
    module.functions.push_back(std::move(fn));
  }

  module.entryIndex = 2;
  return module;
}

IrStructLayout makePairLayout(uint64_t totalSizeBytes) {
  IrStructLayout layout;
  layout.name = "/Pair";
  layout.totalSizeBytes = totalSizeBytes;
  layout.alignmentBytes = 4;
  IrStructField f;
  f.name = "x";
  f.offsetBytes = 0;
  f.sizeBytes = 4;
  f.alignmentBytes = 4;
  layout.fields.push_back(f);
  return layout;
}

IrHostImport makeHostPrint(uint32_t params) {
  IrHostImport imp;
  imp.name = "host_print";
  imp.parameters.assign(params, primec::IrHostValueKind::I32);
  imp.returnKind = primec::IrHostValueKind::Void;
  return imp;
}

IrForeignImport makeForeignSin(const std::string &lib,
                               const std::string &header,
                               IrForeignValueKind paramKind) {
  IrForeignImport imp;
  imp.abi = "c";
  imp.symbol = "my_sin";
  imp.lib = lib;
  imp.header = header;
  imp.parameters = {paramKind};
  imp.returnKind = IrForeignValueKind::F64;
  return imp;
}

SsaModule makeLinkProgram(bool withImport = true) {
  SsaModule program;
  program.stringTable.push_back("prog");
  program.structLayouts.push_back(makePairLayout(8));
  program.hostImports.push_back(makeHostPrint(1));
  program.foreignImports.push_back(makeForeignSin("libm", "math.h", IrForeignValueKind::F64));
  program.instructionSourceMap.push_back(
      {1, 1, 1, primec::IrSourceMapProvenance::CanonicalAst, {}});

  // 0: /helper import or definition
  {
    SsaFunction fn = makeFunction("/helper", {SsaType::I32}, SsaType::I32);
    fn.isImport = withImport;
    fn.importLibrary = "libmath";
    if (!withImport) {
      const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32});
      primec::ssaSetRet(fn, b0, fn.blocks[b0].params[0]);
    }
    program.functions.push_back(std::move(fn));
  }

  // 1: /main() -> i32 calls /helper(19)
  {
    SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
    const SsaValueId arg = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 19, {}, SsaType::I32, 1);
    const SsaValueId res = primec::ssaAppend(fn, b0, IrOpcode::Call, 0, {arg}, SsaType::I32, 1);
    primec::ssaSetRet(fn, b0, res);
    program.functions.push_back(std::move(fn));
  }

  program.entryIndex = 1;
  return program;
}

SsaModule makeLinkLibrary() {
  SsaModule lib;
  lib.stringTable.push_back("lib_msg");
  lib.structLayouts.push_back(makePairLayout(8));
  lib.hostImports.push_back(makeHostPrint(1));
  lib.foreignImports.push_back(makeForeignSin("libm_extra", "extra.h", IrForeignValueKind::F64));
  lib.instructionSourceMap.push_back(
      {1, 10, 2, primec::IrSourceMapProvenance::CanonicalAst, {}});

  // 0: /add_bonus(i32) -> i32
  {
    SsaFunction fn = makeFunction("/add_bonus", {SsaType::I32}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32});
    const SsaValueId bonus = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 23, {}, SsaType::I32, 1);
    const SsaValueId sum =
        primec::ssaAppend(fn, b0, IrOpcode::AddI32, 0, {fn.blocks[b0].params[0], bonus}, SsaType::I32, 1);
    primec::ssaSetRet(fn, b0, sum);
    lib.functions.push_back(std::move(fn));
  }

  // 1: /helper(i32) -> i32 calls /add_bonus and touches string literal 0
  {
    SsaFunction fn = makeFunction("/helper", {SsaType::I32}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32});
    const SsaValueId strIdx = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 0, {}, SsaType::I32, 1);
    fn.blocks[b0].instructions.back().isStringLiteral = true;
    (void)strIdx;
    const SsaValueId res =
        primec::ssaAppend(fn, b0, IrOpcode::Call, 0, {fn.blocks[b0].params[0]}, SsaType::I32, 1);
    primec::ssaSetRet(fn, b0, res);
    lib.functions.push_back(std::move(fn));
  }

  return lib;
}

} // namespace

TEST_CASE("inlineSsaModuleCalls inlines leaf Call and CallVoid with local shifting") {
  SsaModule ssa = makeLeafInlineModule();
  requireValidSsa(ssa);

  IrModule psir;
  std::string error;
  REQUIRE(primec::convertSsaToPsir(ssa, psir, error));
  REQUIRE(primec::inlineIrModuleCalls(psir, error));
  const optimizer_test::Outcome psirOutcome = optimizer_test::run(psir);

  REQUIRE(primec::inlineSsaModuleCalls(ssa, error));
  requireValidSsa(ssa);
  CHECK_FALSE(hasCallOp(ssa.functions[2], IrOpcode::Call));
  CHECK_FALSE(hasCallOp(ssa.functions[2], IrOpcode::CallVoid));
  // Caller uses local 0; inlined callees shift their local 0 to higher slots.
  CHECK(hasLocalSlot(ssa.functions[2], 0));
  CHECK(hasLocalSlot(ssa.functions[2], 1));

  // Verify debugId preservation on an inlined instruction from /leaf_add.
  bool foundDebug11 = false;
  for (const primec::SsaInstruction &inst : ssa.functions[2].blocks[0].instructions) {
    if (inst.debugId == 11) {
      foundDebug11 = true;
    }
  }
  CHECK(foundDebug11);

  const optimizer_test::Outcome ssaOutcome = runSsa(ssa);
  CHECK(ssaOutcome == psirOutcome);
  CHECK(ssaOutcome.ok);
  CHECK(ssaOutcome.result == 17);
}

TEST_CASE("inlineSsaModuleCalls skips non-leaf callees and rejects invalid targets") {
  SUBCASE("skips multi-block callee") {
    SsaModule module;
    // 0: /branchy(i32) -> i32 (2 blocks)
    {
      SsaFunction fn = makeFunction("/branchy", {SsaType::I32}, SsaType::I32);
      const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32});
      const SsaBlockId b1 = primec::ssaAddBlock(fn, {SsaType::I32});
      primec::ssaSetBr(fn, b0, SsaBranchTarget{b1, {fn.blocks[b0].params[0]}});
      primec::ssaSetRet(fn, b1, fn.blocks[b1].params[0]);
      module.functions.push_back(std::move(fn));
    }
    // 1: /main() -> i32
    {
      SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
      const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
      const SsaValueId arg = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 9, {}, SsaType::I32);
      const SsaValueId res = primec::ssaAppend(fn, b0, IrOpcode::Call, 0, {arg}, SsaType::I32);
      primec::ssaSetRet(fn, b0, res);
      module.functions.push_back(std::move(fn));
    }
    module.entryIndex = 1;
    requireValidSsa(module);

    std::string error;
    REQUIRE(primec::inlineSsaModuleCalls(module, error));
    requireValidSsa(module);
    CHECK(hasCallOp(module.functions[1], IrOpcode::Call));
    CHECK(runSsa(module).result == 9);
  }

  SUBCASE("rejects out-of-range call target") {
    SsaModule module;
    SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
    const SsaValueId res = primec::ssaAppend(fn, b0, IrOpcode::Call, 99, {}, SsaType::I32);
    primec::ssaSetRet(fn, b0, res);
    module.functions.push_back(std::move(fn));
    module.entryIndex = 0;

    std::string error;
    CHECK_FALSE(primec::inlineSsaModuleCalls(module, error));
    CHECK(error.find("invalid call target 99") != std::string::npos);
  }
}

TEST_CASE("linkSsaModule merges tables, relocates calls/strings, and matches linkIrModule") {
  SsaModule program = makeLinkProgram();
  SsaModule library = makeLinkLibrary();
  requireValidSsa(program);
  requireValidSsa(library);

  // Run legacy linkIrModule as parity oracle.
  IrModule psirProgram;
  IrModule psirLibrary;
  std::string error;
  REQUIRE(primec::convertSsaToPsir(program, psirProgram, error));
  REQUIRE(primec::convertSsaToPsir(library, psirLibrary, error));
  REQUIRE(primec::linkIrModule(psirProgram, psirLibrary, error));
  const optimizer_test::Outcome psirOutcome = optimizer_test::run(psirProgram);

  REQUIRE(primec::linkSsaModule(program, library, error));
  REQUIRE(primec::checkSsaImportsResolved(program, error));
  requireValidSsa(program);

  CHECK(program.entryIndex == 1);
  REQUIRE(program.stringTable.size() == 2);
  CHECK(program.stringTable[0] == "prog");
  CHECK(program.stringTable[1] == "lib_msg");
  CHECK(program.structLayouts.size() == 1);
  CHECK(program.hostImports.size() == 1);
  REQUIRE(program.foreignImports.size() == 1);
  CHECK(program.foreignImports[0].lib == "libm,libm_extra");
  CHECK(program.foreignImports[0].header == "extra.h,math.h");
  REQUIRE(program.instructionSourceMap.size() == 2);
  CHECK(program.instructionSourceMap[1].debugId == 2);

  // Verify marked string literal in relocated /helper shifted from 0 to 1.
  bool foundShiftedString = false;
  for (const primec::SsaInstruction &inst : program.functions[0].blocks[0].instructions) {
    if (inst.isStringLiteral) {
      CHECK(inst.imm == 1);
      foundShiftedString = true;
    }
  }
  CHECK(foundShiftedString);

  const optimizer_test::Outcome ssaOutcome = runSsa(program);
  CHECK(ssaOutcome == psirOutcome);
  CHECK(ssaOutcome.ok);
  CHECK(ssaOutcome.result == 42);
}

TEST_CASE("linkSsaModuleFromIr links legacy PSIR archive input into SsaModule") {
  SsaModule program = makeLinkProgram();
  SsaModule librarySsa = makeLinkLibrary();
  IrModule libraryIr;
  std::string error;
  REQUIRE(primec::convertSsaToPsir(librarySsa, libraryIr, error));

  REQUIRE(primec::linkSsaModuleFromIr(program, libraryIr, error));
  REQUIRE(primec::checkSsaImportsResolved(program, error));
  requireValidSsa(program);
  CHECK(runSsa(program).result == 42);
}

TEST_CASE("linkSsaModule rolls back cleanly on errors") {
  SUBCASE("duplicate definition leaves module unchanged") {
    SsaModule program = makeLinkProgram(/*withImport=*/false);
    SsaModule library = makeLinkLibrary();
    const size_t funcsBefore = program.functions.size();
    const size_t stringsBefore = program.stringTable.size();

    std::string error;
    CHECK_FALSE(primec::linkSsaModule(program, library, error));
    CHECK(error.find("duplicate definition of /helper") != std::string::npos);
    CHECK(program.functions.size() == funcsBefore);
    CHECK(program.stringTable.size() == stringsBefore);
  }

  SUBCASE("conflicting struct layout leaves module unchanged") {
    SsaModule program = makeLinkProgram();
    SsaModule library = makeLinkLibrary();
    library.structLayouts[0].totalSizeBytes = 16;

    std::string error;
    CHECK_FALSE(primec::linkSsaModule(program, library, error));
    CHECK(error.find("struct layout of /Pair differs") != std::string::npos);
    CHECK(program.functions[0].isImport);
    CHECK(program.stringTable.size() == 1);
  }

  SUBCASE("conflicting host import leaves module unchanged") {
    SsaModule program = makeLinkProgram();
    SsaModule library = makeLinkLibrary();
    library.hostImports[0] = makeHostPrint(2);

    std::string error;
    CHECK_FALSE(primec::linkSsaModule(program, library, error));
    CHECK(error.find("host import host_print has two signatures") != std::string::npos);
    CHECK(program.functions[0].isImport);
  }

  SUBCASE("conflicting foreign import leaves module unchanged") {
    SsaModule program = makeLinkProgram();
    SsaModule library = makeLinkLibrary();
    library.foreignImports[0] = makeForeignSin("libm", "math.h", IrForeignValueKind::I32);

    std::string error;
    CHECK_FALSE(primec::linkSsaModule(program, library, error));
    CHECK(error.find("foreign import my_sin (abi c) has two signatures") != std::string::npos);
    CHECK(program.functions[0].isImport);
  }

  SUBCASE("unmarked string pushes rejected without mutation") {
    SsaModule program = makeLinkProgram();
    SsaModule library = makeLinkLibrary();
    library.stringPushesMarked = false;

    std::string error;
    CHECK_FALSE(primec::linkSsaModule(program, library, error));
    CHECK(error.find("schema v39") != std::string::npos);
    CHECK(program.functions[0].isImport);
  }

  SUBCASE("checkSsaImportsResolved reports unresolved import") {
    SsaModule program = makeLinkProgram(/*withImport=*/true);
    std::string error;
    CHECK_FALSE(primec::checkSsaImportsResolved(program, error));
    CHECK(error.find("undefined symbol /helper (library libmath)") != std::string::npos);
  }
}
