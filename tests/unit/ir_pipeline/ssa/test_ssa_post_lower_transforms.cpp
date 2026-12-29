#include "SsaTestModules.h"
#include "primec/ir/IrIndirectCallExpansion.h"
#include "primec/ir/ssa/SsaBuilder.h"
#include "primec/ir/ssa/SsaPostLowerTransforms.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "tests/unit/ir_pipeline/optimizer/test_ir_vm_run.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <string>

TEST_SUITE_BEGIN("primestruct.ir.ssa.verifier");

namespace {

using namespace ssa_test;
using primec::IrModule;
using primec::IrOpcode;
using primec::SsaBlockId;
using primec::SsaBranchTarget;
using primec::SsaEntryResultForm;
using primec::SsaEntryResultShape;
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
  REQUIRE(primec::convertSsaToPsir(module, psir, error));
  return optimizer_test::run(psir);
}

// Builds a module with:
//   0: /add1(i32) -> i32
//   1: /mul2(i32) -> i32
//   2: /noop(i32) -> void
//   3: /main(i32) -> i32 (selects function address based on selector arg: 0=/add1, 1=/mul2, else null)
SsaModule makeIndirectCallModule(int32_t selector) {
  SsaModule module;

  // 0: /add1(i32) -> i32
  {
    SsaFunction fn = makeFunction("/add1", {SsaType::I32}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32});
    const SsaValueId one = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 1, {}, SsaType::I32);
    const SsaValueId sum =
        primec::ssaAppend(fn, b0, IrOpcode::AddI32, 0, {fn.blocks[b0].params[0], one}, SsaType::I32);
    primec::ssaSetRet(fn, b0, sum);
    module.functions.push_back(std::move(fn));
  }

  // 1: /mul2(i32) -> i32
  {
    SsaFunction fn = makeFunction("/mul2", {SsaType::I32}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32});
    const SsaValueId two = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 2, {}, SsaType::I32);
    const SsaValueId prod =
        primec::ssaAppend(fn, b0, IrOpcode::MulI32, 0, {fn.blocks[b0].params[0], two}, SsaType::I32);
    primec::ssaSetRet(fn, b0, prod);
    module.functions.push_back(std::move(fn));
  }

  // 2: /noop(i32) -> void
  {
    SsaFunction fn = makeFunction("/noop", {SsaType::I32}, SsaType::Void);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {SsaType::I32});
    primec::ssaSetRetVoid(fn, b0);
    module.functions.push_back(std::move(fn));
  }

  // 3: /main() -> i32
  {
    SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
    const SsaValueId addr0 =
        primec::ssaAppend(fn, b0, IrOpcode::FunctionAddress, 0, {}, SsaType::Ptr);
    const SsaValueId addr1 =
        primec::ssaAppend(fn, b0, IrOpcode::FunctionAddress, 1, {}, SsaType::Ptr);
    const SsaValueId addr2 =
        primec::ssaAppend(fn, b0, IrOpcode::FunctionAddress, 2, {}, SsaType::Ptr);
    const SsaValueId nullI64 = primec::ssaAppend(fn, b0, IrOpcode::PushI64, 0, {}, SsaType::I64);
    const SsaValueId nullPtr = primec::ssaAppendCast(fn, b0, nullI64, SsaType::Ptr);
    const SsaValueId arg = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 10, {}, SsaType::I32);

    // Call void target indirectly first to verify CallIndirectVoid in the same block.
    primec::ssaAppend(fn, b0, IrOpcode::CallIndirectVoid, 1, {addr2, arg}, SsaType::Void);

    SsaValueId chosen = nullPtr;
    if (selector == 0) {
      chosen = addr0;
    } else if (selector == 1) {
      chosen = addr1;
    }
    const SsaValueId res =
        primec::ssaAppend(fn, b0, IrOpcode::CallIndirect, 1, {chosen, arg}, SsaType::I32);
    primec::ssaSetRet(fn, b0, res);
    module.functions.push_back(std::move(fn));
  }

  module.entryIndex = 3;
  return module;
}

SsaModule makeEntryReturnModule(SsaType retType, uint64_t rawValue) {
  SsaModule module;
  SsaFunction fn = makeFunction("/main", {}, retType);
  const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
  const IrOpcode pushOp = retType == SsaType::I32 ? IrOpcode::PushI32 : IrOpcode::PushI64;
  const SsaValueId val = primec::ssaAppend(fn, b0, pushOp, rawValue, {}, retType);
  primec::ssaSetRet(fn, b0, val);
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;
  return module;
}

SsaModule makeStdlibSumEntryModule(uint64_t tag, uint64_t payload) {
  SsaModule module;
  SsaFunction fn = makeFunction("/main", {}, SsaType::I64);
  const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
  const SsaValueId size = primec::ssaAppend(fn, b0, IrOpcode::PushI64, 3, {}, SsaType::I64);
  const SsaValueId ptr = primec::ssaAppend(fn, b0, IrOpcode::HeapAlloc, 0, {size}, SsaType::Ptr);
  const SsaValueId ptrI64 = primec::ssaAppendCast(fn, b0, ptr, SsaType::I64);

  const SsaValueId tagOff =
      primec::ssaAppend(fn, b0, IrOpcode::PushI64, primec::IrSlotBytes, {}, SsaType::I64);
  const SsaValueId tagAddrI64 =
      primec::ssaAppend(fn, b0, IrOpcode::AddI64, 0, {ptrI64, tagOff}, SsaType::I64);
  const SsaValueId tagAddrPtr = primec::ssaAppendCast(fn, b0, tagAddrI64, SsaType::Ptr);
  const SsaValueId tagVal = primec::ssaAppend(fn, b0, IrOpcode::PushI64, tag, {}, SsaType::I64);
  primec::ssaAppend(fn, b0, IrOpcode::StoreIndirect, 0, {tagAddrPtr, tagVal}, SsaType::I64);

  const SsaValueId payOff =
      primec::ssaAppend(fn, b0, IrOpcode::PushI64, 2 * primec::IrSlotBytes, {}, SsaType::I64);
  const SsaValueId payAddrI64 =
      primec::ssaAppend(fn, b0, IrOpcode::AddI64, 0, {ptrI64, payOff}, SsaType::I64);
  const SsaValueId payAddrPtr = primec::ssaAppendCast(fn, b0, payAddrI64, SsaType::Ptr);
  const SsaValueId payVal = primec::ssaAppend(fn, b0, IrOpcode::PushI64, payload, {}, SsaType::I64);
  primec::ssaAppend(fn, b0, IrOpcode::StoreIndirect, 0, {payAddrPtr, payVal}, SsaType::I64);

  primec::ssaSetRet(fn, b0, ptrI64);
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;
  return module;
}

} // namespace

TEST_CASE("SSA post-lower transforms match PSIR behavior and verify") {
  SUBCASE("removeLibraryEntryStubSsa removes stub and renumbers function indices") {
    SsaModule module;
    // 0: stub entry
    {
      SsaFunction stub = makeFunction("/entry_stub", {}, SsaType::Void);
      const SsaBlockId b0 = primec::ssaAddBlock(stub, {});
      primec::ssaSetRetVoid(stub, b0);
      module.functions.push_back(std::move(stub));
    }
    // 1: /pub_a() -> i32 calls /pub_b (index 2 -> becomes 1)
    {
      SsaFunction fn = makeFunction("/pub_a", {}, SsaType::I32);
      const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
      const SsaValueId res = primec::ssaAppend(fn, b0, IrOpcode::Call, 2, {}, SsaType::I32);
      primec::ssaSetRet(fn, b0, res);
      module.functions.push_back(std::move(fn));
    }
    // 2: /pub_b() -> i32
    {
      SsaFunction fn = makeFunction("/pub_b", {}, SsaType::I32);
      const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
      const SsaValueId res = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 7, {}, SsaType::I32);
      primec::ssaSetRet(fn, b0, res);
      module.functions.push_back(std::move(fn));
    }
    module.entryIndex = 0;
    requireValidSsa(module);

    std::string error;
    REQUIRE(primec::removeLibraryEntryStubSsa(module, error));
    CHECK(module.entryIndex == -1);
    REQUIRE(module.functions.size() == 2);
    CHECK(module.functions[0].name == "/pub_a");
    CHECK(module.functions[0].blocks[0].instructions[0].imm == 1);
    requireValidSsa(module);

    // Calling removeLibraryEntryStubSsa again with entryIndex == -1 fails.
    CHECK_FALSE(primec::removeLibraryEntryStubSsa(module, error));
    CHECK_FALSE(error.empty());
  }

  SUBCASE("removeLibraryEntryStubSsa rejects calls to the entry stub") {
    SsaModule module;
    {
      SsaFunction stub = makeFunction("/entry_stub", {}, SsaType::I32);
      const SsaBlockId b0 = primec::ssaAddBlock(stub, {});
      const SsaValueId res = primec::ssaAppend(stub, b0, IrOpcode::PushI32, 0, {}, SsaType::I32);
      primec::ssaSetRet(stub, b0, res);
      module.functions.push_back(std::move(stub));
    }
    {
      SsaFunction fn = makeFunction("/caller", {}, SsaType::I32);
      const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
      const SsaValueId res = primec::ssaAppend(fn, b0, IrOpcode::Call, 0, {}, SsaType::I32);
      primec::ssaSetRet(fn, b0, res);
      module.functions.push_back(std::move(fn));
    }
    module.entryIndex = 0;
    requireValidSsa(module);

    std::string error;
    CHECK_FALSE(primec::removeLibraryEntryStubSsa(module, error));
    CHECK(error.find("entry stub") != std::string::npos);
  }

  SUBCASE("expandIndirectCallsSsa matches PSIR expansion and traps on null") {
    for (const int32_t selector : {0, 1, 2}) {
      SsaModule ssa = makeIndirectCallModule(selector);
      requireValidSsa(ssa);
      CHECK(primec::ssaModuleHasIndirectCalls(ssa));

      // Convert original SSA to PSIR and run the existing PSIR expander as ground truth.
      IrModule psir;
      std::string error;
      REQUIRE(primec::convertSsaToPsir(ssa, psir, error));
      primec::expandIndirectCalls(psir);
      const optimizer_test::Outcome psirOutcome = optimizer_test::run(psir);

      REQUIRE(primec::expandIndirectCallsSsa(ssa, error));
      CHECK_FALSE(primec::ssaModuleHasIndirectCalls(ssa));
      requireValidSsa(ssa);

      const optimizer_test::Outcome ssaOutcome = runSsa(ssa);
      CHECK(ssaOutcome == psirOutcome);
      if (selector == 0) {
        CHECK(ssaOutcome.ok);
        CHECK(ssaOutcome.result == 11);
      } else if (selector == 1) {
        CHECK(ssaOutcome.ok);
        CHECK(ssaOutcome.result == 20);
      } else {
        CHECK(ssaOutcome.ok);
        CHECK(ssaOutcome.result == 3);
      }
    }
  }

  SUBCASE("applyEntryResultExitCodeSsa decodes PackedStatus") {
    const SsaEntryResultShape shape{SsaEntryResultForm::PackedStatus, 0, false, false};
    struct Case {
      uint64_t raw;
      uint64_t expected;
    };
    const Case cases[] = {{0, 0}, {42, 42}, {255, 255}, {256, 1}, {static_cast<uint64_t>(-1), 1}};
    for (const Case &c : cases) {
      SsaModule module = makeEntryReturnModule(SsaType::I64, c.raw);
      primec::applyEntryResultExitCodeSsa(module.functions[0], shape);
      requireValidSsa(module);
      const optimizer_test::Outcome out = runSsa(module);
      CHECK(out.ok);
      CHECK(out.result == c.expected);
    }
  }

  SUBCASE("applyEntryResultExitCodeStructuredSsa decodes PackedValue and skips StdlibSum") {
    constexpr uint64_t Shift = 4294967296ull;
    const SsaEntryResultShape intOkShape{SsaEntryResultForm::PackedValue, 0, false, true};
    const SsaEntryResultShape nonIntOkShape{SsaEntryResultForm::PackedValue, 0, false, false};

    {
      SsaModule okMod = makeEntryReturnModule(SsaType::I64, 7);
      primec::applyEntryResultExitCodeStructuredSsa(okMod.functions[0], intOkShape);
      requireValidSsa(okMod);
      CHECK(runSsa(okMod).result == 7);
    }
    {
      SsaModule okVoidMod = makeEntryReturnModule(SsaType::I64, 7);
      primec::applyEntryResultExitCodeStructuredSsa(okVoidMod.functions[0], nonIntOkShape);
      requireValidSsa(okVoidMod);
      CHECK(runSsa(okVoidMod).result == 0);
    }
    {
      SsaModule errMod = makeEntryReturnModule(SsaType::I64, 5 * Shift);
      primec::applyEntryResultExitCodeStructuredSsa(errMod.functions[0], intOkShape);
      requireValidSsa(errMod);
      CHECK(runSsa(errMod).result == 5);
    }
    {
      SsaModule errClampMod = makeEntryReturnModule(SsaType::I64, 999 * Shift);
      primec::applyEntryResultExitCodeStructuredSsa(errClampMod.functions[0], intOkShape);
      requireValidSsa(errClampMod);
      CHECK(runSsa(errClampMod).result == 1);
    }
    {
      SsaModule sumMod = makeStdlibSumEntryModule(1, 9);
      const size_t blocksBefore = sumMod.functions[0].blocks.size();
      const SsaEntryResultShape sumShape{SsaEntryResultForm::StdlibSum, 1, true, true};
      primec::applyEntryResultExitCodeStructuredSsa(sumMod.functions[0], sumShape);
      CHECK(sumMod.functions[0].blocks.size() == blocksBefore);
      CHECK(sumMod.functions[0].returnType == SsaType::I64);
    }
  }

  SUBCASE("applyEntryResultExitCodeSsa decodes StdlibSum") {
    const SsaEntryResultShape sumShape{SsaEntryResultForm::StdlibSum, 1, true, true};
    {
      SsaModule okMod = makeStdlibSumEntryModule(0, 12);
      primec::applyEntryResultExitCodeSsa(okMod.functions[0], sumShape);
      requireValidSsa(okMod);
      const optimizer_test::Outcome out = runSsa(okMod);
      INFO(out.error);
      CHECK(out.ok);
      CHECK(out.result == 12);
    }
    {
      SsaModule errMod = makeStdlibSumEntryModule(1, 9);
      primec::applyEntryResultExitCodeSsa(errMod.functions[0], sumShape);
      requireValidSsa(errMod);
      const optimizer_test::Outcome out = runSsa(errMod);
      INFO(out.error);
      CHECK(out.ok);
      CHECK(out.result == 9);
    }
    {
      SsaModule errClampMod = makeStdlibSumEntryModule(1, 500);
      primec::applyEntryResultExitCodeSsa(errClampMod.functions[0], sumShape);
      requireValidSsa(errClampMod);
      const optimizer_test::Outcome out = runSsa(errClampMod);
      INFO(out.error);
      CHECK(out.ok);
      CHECK(out.result == 1);
    }
  }
}
