#include "primec/ir/IrCfg.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/ssa/SsaOpSignature.h"

#include "third_party/doctest.h"

#include <set>
#include <string>

TEST_SUITE_BEGIN("primestruct.ir.ssa.signature");

namespace {

using primec::IrHostValueKind;
using primec::IrOpcode;
using primec::SsaModule;
using primec::SsaOpSignature;
using primec::SsaResultKind;
using primec::SsaSignatureStatus;
using primec::SsaType;

// A module with one function that takes (i32, f64) and returns i64, one that returns nothing, and one host function
// and one foreign function that take (i32, ptr) and return u8: enough for every opcode whose immediate names something.
SsaModule signatureModule() {
  SsaModule module;
  primec::SsaFunction takesTwo;
  takesTwo.name = "/two";
  takesTwo.parameterTypes = {SsaType::I32, SsaType::F64};
  takesTwo.returnType = SsaType::I64;
  module.functions.push_back(takesTwo);
  primec::SsaFunction noResult;
  noResult.name = "/none";
  noResult.returnType = SsaType::Void;
  module.functions.push_back(noResult);
  primec::IrHostImport host;
  host.name = "host_fn";
  host.parameters = {IrHostValueKind::I32, IrHostValueKind::BytePointer};
  host.returnKind = IrHostValueKind::U8;
  module.hostImports.push_back(host);
  primec::IrForeignImport foreign;
  foreign.abi = "c";
  foreign.symbol = "foreign_fn";
  foreign.parameters = {primec::IrForeignValueKind::I32, primec::IrForeignValueKind::Pointer};
  foreign.returnKind = primec::IrForeignValueKind::U8;
  module.foreignImports.push_back(foreign);
  return module;
}

primec::IrModule matchingPsirModule(const SsaModule &ssa) {
  primec::IrModule module;
  for (const primec::SsaFunction &function : ssa.functions) {
    primec::IrFunction out;
    out.name = function.name;
    out.parameterCount = static_cast<uint32_t>(function.parameterTypes.size());
    module.functions.push_back(out);
  }
  module.hostImports = ssa.hostImports;
  module.foreignImports = ssa.foreignImports;
  return module;
}

} // namespace

TEST_CASE("signature table covers every opcode except the stack and control-flow ones") {
  const SsaModule module = signatureModule();
  const std::set<IrOpcode> withoutForm = {IrOpcode::Dup,
                                          IrOpcode::Pop,
                                          IrOpcode::Jump,
                                          IrOpcode::JumpIfZero,
                                          IrOpcode::ReturnVoid,
                                          IrOpcode::ReturnI32,
                                          IrOpcode::ReturnI64,
                                          IrOpcode::ReturnF32,
                                          IrOpcode::ReturnF64,
                                          IrOpcode::Trap};
  for (uint8_t value = primec::IrOpcodeMin; value <= primec::IrOpcodeMax; ++value) {
    const IrOpcode op = static_cast<IrOpcode>(value);
    SsaOpSignature signature;
    // The memory kind of LoadWidth and StoreWidth is never 0 (void): 3 is i32.
    const uint64_t imm = op == IrOpcode::LoadWidth || op == IrOpcode::StoreWidth ? 3 : 0;
    const SsaSignatureStatus status = primec::ssaOpSignature(module, op, imm, signature);
    CAPTURE(primec::irOpcodeInfo(op)->name);
    if (withoutForm.count(op) != 0) {
      CHECK(status == SsaSignatureStatus::NoInstructionForm);
    } else {
      CHECK(status == SsaSignatureStatus::Ok);
    }
  }
}

TEST_CASE("signature operand and result counts match the PSIR stack effect") {
  const SsaModule module = signatureModule();
  const primec::IrModule psir = matchingPsirModule(module);
  for (uint8_t value = primec::IrOpcodeMin; value <= primec::IrOpcodeMax; ++value) {
    const IrOpcode op = static_cast<IrOpcode>(value);
    for (const uint64_t imm : {uint64_t{0}, uint64_t{2}}) {
      SsaOpSignature signature;
      if (primec::ssaOpSignature(module, op, imm, signature) != SsaSignatureStatus::Ok) {
        continue;
      }
      primec::IrInstruction instruction;
      instruction.op = op;
      instruction.imm = imm;
      primec::IrStackEffect effect;
      REQUIRE(primec::computeIrStackEffect(instruction, psir, effect));
      CAPTURE(primec::irOpcodeInfo(op)->name);
      CAPTURE(imm);
      CHECK(signature.operands.size() == effect.pops);
      CHECK((signature.resultKind != SsaResultKind::None ? 1u : 0u) == effect.pushes);
    }
  }
}

TEST_CASE("signature of arithmetic, comparison and conversion opcodes") {
  const SsaModule module = signatureModule();
  SsaOpSignature signature;

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::AddI32, 0, signature) == SsaSignatureStatus::Ok);
  CHECK(signature.operands == std::vector<primec::SsaTypeMask>{primec::ssaMaskOf(SsaType::I32),
                                                               primec::ssaMaskOf(SsaType::I32)});
  CHECK(signature.resultKind == SsaResultKind::Fixed);
  CHECK(signature.result == SsaType::I32);

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::CmpLtU64, 0, signature) ==
          SsaSignatureStatus::Ok);
  CHECK(signature.result == SsaType::Bool);
  CHECK(signature.operands[0] == primec::ssaMaskOf(SsaType::U64));

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::ConvertF64ToI64, 0, signature) ==
          SsaSignatureStatus::Ok);
  CHECK(signature.operands == std::vector<primec::SsaTypeMask>{primec::ssaMaskOf(SsaType::F64)});
  CHECK(signature.result == SsaType::I64);

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::ShlI32, 0, signature) == SsaSignatureStatus::Ok);
  CHECK(signature.operands[0] == primec::ssaMaskOf(SsaType::I32));
  CHECK(signature.operands[1] == primec::SsaMaskIntLike);

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::StoreIndirect, 0, signature) ==
          SsaSignatureStatus::Ok);
  CHECK(signature.resultKind == SsaResultKind::SameAsOperand);
  CHECK(signature.resultOperand == 1);
}

TEST_CASE("signature of calls comes from the callee") {
  const SsaModule module = signatureModule();
  SsaOpSignature signature;

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::Call, 0, signature) == SsaSignatureStatus::Ok);
  CHECK(signature.operands == std::vector<primec::SsaTypeMask>{primec::ssaMaskOf(SsaType::I32),
                                                               primec::ssaMaskOf(SsaType::F64)});
  CHECK(signature.result == SsaType::I64);

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::CallVoid, 1, signature) ==
          SsaSignatureStatus::Ok);
  CHECK(signature.resultKind == SsaResultKind::None);

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::TaskSpawn, 0, signature) ==
          SsaSignatureStatus::Ok);
  CHECK(signature.operands.size() == 2);
  CHECK(signature.result == SsaType::I64);

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::CallHost, 0, signature) ==
          SsaSignatureStatus::Ok);
  CHECK(signature.operands == std::vector<primec::SsaTypeMask>{primec::ssaMaskOf(SsaType::I32),
                                                               primec::ssaMaskOf(SsaType::Ptr)});
  CHECK(signature.result == SsaType::U8);

  REQUIRE(primec::ssaOpSignature(module, IrOpcode::CallIndirect, 2, signature) ==
          SsaSignatureStatus::Ok);
  CHECK(signature.operands.size() == 3);
  CHECK(signature.operands[0] == primec::ssaMaskOf(SsaType::Ptr));
  CHECK(signature.resultKind == SsaResultKind::Free);
}

TEST_CASE("signature rejects an immediate that names nothing") {
  const SsaModule module = signatureModule();
  SsaOpSignature signature;
  CHECK(primec::ssaOpSignature(module, IrOpcode::Call, 9, signature) ==
        SsaSignatureStatus::BadImmediate);
  CHECK(primec::ssaOpSignature(module, IrOpcode::CallHost, 3, signature) ==
        SsaSignatureStatus::BadImmediate);
  CHECK(primec::ssaOpSignature(module, IrOpcode::FunctionAddress, 5, signature) ==
        SsaSignatureStatus::BadImmediate);
  // A Call of a function that returns nothing has no result type.
  CHECK(primec::ssaOpSignature(module, IrOpcode::Call, 1, signature) ==
        SsaSignatureStatus::BadImmediate);
}

TEST_SUITE_END();
