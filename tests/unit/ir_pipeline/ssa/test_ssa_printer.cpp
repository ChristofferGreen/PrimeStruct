#include "primec/ir/ssa/SsaBuilder.h"
#include "primec/ir/ssa/SsaPrinter.h"

#include "third_party/doctest.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.ir.ssa.printer");

namespace {

using primec::IrOpcode;
using primec::SsaBlockId;
using primec::SsaBranchTarget;
using primec::SsaFunction;
using primec::SsaModule;
using primec::SsaType;
using primec::SsaValueId;

SsaFunction
makeFunction(const std::string &name, std::vector<SsaType> parameters, SsaType returnType) {
  SsaFunction function;
  function.name = name;
  function.parameterTypes = std::move(parameters);
  function.returnType = returnType;
  return function;
}

SsaModule moduleOf(SsaFunction function) {
  SsaModule module;
  module.functions.push_back(std::move(function));
  module.entryIndex = 0;
  return module;
}

} // namespace

TEST_CASE("printer prints a straight-line function") {
  SsaFunction function = makeFunction("/main", {SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = primec::ssaAddBlock(function, {SsaType::I32});
  const SsaValueId five =
      primec::ssaAppend(function, entry, IrOpcode::PushI32, 5, {}, SsaType::I32);
  const SsaValueId sum = primec::ssaAppend(
      function, entry, IrOpcode::AddI32, 0, {function.blocks[entry].params[0], five}, SsaType::I32);
  const SsaValueId wide = primec::ssaAppendCast(function, entry, sum, SsaType::I64);
  primec::ssaAppend(function, entry, IrOpcode::PrintI64, 0, {wide}, SsaType::Void);
  primec::ssaSetRet(function, entry, sum);
  function.metadata.effectMask = primec::EffectIoOut;

  const std::string expected = "ssa.module entry=@/main functions=1\n"
                               "func @/main(i32) -> i32 effects=0x1 {\n"
                               "b0(%0: i32):\n"
                               "  %1: i32 = PushI32 #5\n"
                               "  %2: i32 = AddI32 %0, %1\n"
                               "  %3: i64 = cast %2\n"
                               "  PrintI64 %3\n"
                               "  ret %2\n"
                               "}\n";
  CHECK(primec::formatSsaModule(moduleOf(std::move(function))) == expected);
}

TEST_CASE("printer prints a loop with block parameters and both branch forms") {
  SsaFunction function = makeFunction("/loop", {}, SsaType::I32);
  const SsaBlockId entry = primec::ssaAddBlock(function, {});
  const SsaBlockId header = primec::ssaAddBlock(function, {SsaType::I32});
  const SsaBlockId body = primec::ssaAddBlock(function, {});
  const SsaBlockId exit = primec::ssaAddBlock(function, {SsaType::I32});

  const SsaValueId zero =
      primec::ssaAppend(function, entry, IrOpcode::PushI32, 0, {}, SsaType::I32);
  primec::ssaSetBr(function, entry, SsaBranchTarget{header, {zero}});

  const SsaValueId counter = function.blocks[header].params[0];
  const SsaValueId limit =
      primec::ssaAppend(function, header, IrOpcode::PushI32, 10, {}, SsaType::I32);
  const SsaValueId less =
      primec::ssaAppend(function, header, IrOpcode::CmpLtI32, 0, {counter, limit}, SsaType::Bool);
  primec::ssaSetCondBr(
      function, header, less, SsaBranchTarget{body, {}}, SsaBranchTarget{exit, {counter}});

  const SsaValueId one = primec::ssaAppend(
      function, body, IrOpcode::PushI32, static_cast<uint64_t>(-1), {}, SsaType::I32);
  const SsaValueId next =
      primec::ssaAppend(function, body, IrOpcode::SubI32, 0, {counter, one}, SsaType::I32);
  primec::ssaSetBr(function, body, SsaBranchTarget{header, {next}});

  primec::ssaSetRet(function, exit, function.blocks[exit].params[0]);

  // Block parameters are numbered when their block is added, before any instruction result.
  const std::string expected = "ssa.module entry=@/loop functions=1\n"
                               "func @/loop() -> i32 {\n"
                               "b0():\n"
                               "  %2: i32 = PushI32 #0\n"
                               "  br b1(%2)\n"
                               "b1(%0: i32):\n"
                               "  %3: i32 = PushI32 #10\n"
                               "  %4: bool = CmpLtI32 %0, %3\n"
                               "  cond_br %4, b2(), b3(%0)\n"
                               "b2():\n"
                               "  %5: i32 = PushI32 #-1\n"
                               "  %6: i32 = SubI32 %0, %5\n"
                               "  br b1(%6)\n"
                               "b3(%1: i32):\n"
                               "  ret %1\n"
                               "}\n";
  CHECK(primec::formatSsaModule(moduleOf(std::move(function))) == expected);
}

TEST_CASE("printer names callees, host functions and string literals") {
  SsaModule module;
  module.functions.push_back(makeFunction("/callee", {SsaType::I64}, SsaType::F64));
  SsaFunction caller = makeFunction("/caller", {}, SsaType::Void);
  const SsaBlockId entry = primec::ssaAddBlock(caller, {});
  const SsaValueId arg = primec::ssaAppend(caller, entry, IrOpcode::PushI64, 7, {}, SsaType::I64);
  primec::ssaAppend(caller, entry, IrOpcode::Call, 0, {arg}, SsaType::F64);
  const SsaValueId text = primec::ssaAppend(caller, entry, IrOpcode::PushI32, 3, {}, SsaType::I32);
  caller.blocks[entry].instructions.back().isStringLiteral = true;
  primec::ssaAppend(caller, entry, IrOpcode::CallHost, 0, {text}, SsaType::Void);
  primec::ssaAppend(caller, entry, IrOpcode::PushF64, 0x3ff0000000000000ull, {}, SsaType::F64);
  primec::ssaSetRetVoid(caller, entry);
  module.functions.push_back(std::move(caller));
  primec::IrHostImport host;
  host.name = "sink";
  host.parameters = {primec::IrHostValueKind::I32};
  module.hostImports.push_back(host);
  module.entryIndex = 1;

  const std::string expected = "ssa.module entry=@/caller functions=2\n"
                               "func @/callee(i64) -> f64 {\n"
                               "}\n"
                               "func @/caller() -> void {\n"
                               "b0():\n"
                               "  %0: i64 = PushI64 #7\n"
                               "  %1: f64 = Call @/callee, %0\n"
                               "  %2: i32 = PushI32 string#3\n"
                               "  CallHost host(sink), %2\n"
                               "  %3: f64 = PushF64 #0x3ff0000000000000\n"
                               "  ret_void\n"
                               "}\n";
  CHECK(primec::formatSsaModule(module) == expected);
}

TEST_CASE("printer prints every terminator kind and imports") {
  SsaFunction function = makeFunction("/ends", {}, SsaType::Void);
  const SsaBlockId trap = primec::ssaAddBlock(function, {});
  const SsaBlockId end = primec::ssaAddBlock(function, {});
  primec::ssaSetTrap(function, trap, 3);
  primec::ssaSetEnd(function, end);
  SsaModule module = moduleOf(std::move(function));
  SsaFunction import = makeFunction("/lib/fn", {SsaType::I32, SsaType::Ptr}, SsaType::I32);
  import.isImport = true;
  import.importLibrary = "mylib";
  module.functions.push_back(std::move(import));

  const std::string expected = "ssa.module entry=@/ends functions=2\n"
                               "func @/ends() -> void {\n"
                               "b0():\n"
                               "  trap #3\n"
                               "b1():\n"
                               "  end\n"
                               "}\n"
                               "import @/lib/fn(i32, ptr) -> i32 from \"mylib\"\n";
  CHECK(primec::formatSsaModule(module) == expected);
}

TEST_CASE("printer prints a module the verifier would reject without failing") {
  SsaFunction function = makeFunction("/bad", {}, SsaType::Void);
  const SsaBlockId entry = primec::ssaAddBlock(function, {});
  primec::ssaAppend(function, entry, IrOpcode::PrintI32, 0, {99}, SsaType::Void);
  function.blocks[entry].terminator.kind = primec::SsaTerminatorKind::Br;
  function.blocks[entry].terminator.onTrue.block = 7;
  const std::string expected = "ssa.module entry=@/bad functions=1\n"
                               "func @/bad() -> void {\n"
                               "b0():\n"
                               "  PrintI32 %?\n"
                               "  br b?()\n"
                               "}\n";
  CHECK(primec::formatSsaModule(moduleOf(std::move(function))) == expected);
}

TEST_CASE("printer output is identical for equal modules") {
  const auto build = [] {
    SsaFunction function = makeFunction("/f", {}, SsaType::I64);
    const SsaBlockId entry = primec::ssaAddBlock(function, {});
    const SsaValueId value =
        primec::ssaAppend(function, entry, IrOpcode::PushI64, 1, {}, SsaType::I64);
    primec::ssaSetRet(function, entry, value);
    return moduleOf(std::move(function));
  };
  CHECK(primec::formatSsaModule(build()) == primec::formatSsaModule(build()));
}
