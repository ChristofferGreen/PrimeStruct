#pragma once

#include "primec/ir/ssa/SsaBuilder.h"
#include "primec/ir/ssa/SsaModule.h"

#include <string>
#include <utility>
#include <vector>

// Small well-formed SsaModules the verifier, printer and bridge tests start from.
namespace ssa_test {

using primec::IrOpcode;
using primec::SsaBlockId;
using primec::SsaBranchTarget;
using primec::SsaFunction;
using primec::SsaModule;
using primec::SsaType;
using primec::SsaValueId;

inline SsaFunction
makeFunction(const std::string &name, std::vector<SsaType> parameters, SsaType returnType) {
  SsaFunction function;
  function.name = name;
  function.parameterTypes = std::move(parameters);
  function.returnType = returnType;
  return function;
}

// /callee(i32) -> i32 returns its parameter.
inline SsaFunction calleeFunction() {
  SsaFunction function = makeFunction("/callee", {SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = primec::ssaAddBlock(function, {SsaType::I32});
  primec::ssaSetRet(function, entry, function.blocks[entry].params[0]);
  return function;
}

// /main() -> i32: an if with a join that receives the chosen value as a block parameter, and a call.
//   b0: %0 = 1, %1 = 2, %2 = %0 < %1; cond_br %2, b1(%0), b2(%1)
//   b1(%3): %5 = Call /callee %3; br b3(%5)
//   b2(%4): br b3(%4)
//   b3(%6): ret %6
inline SsaFunction diamondFunction() {
  SsaFunction function = makeFunction("/main", {}, SsaType::I32);
  const SsaBlockId entry = primec::ssaAddBlock(function, {});
  const SsaBlockId thenBlock = primec::ssaAddBlock(function, {SsaType::I32});
  const SsaBlockId elseBlock = primec::ssaAddBlock(function, {SsaType::I32});
  const SsaBlockId join = primec::ssaAddBlock(function, {SsaType::I32});
  const SsaValueId one = primec::ssaAppend(function, entry, IrOpcode::PushI32, 1, {}, SsaType::I32);
  const SsaValueId two = primec::ssaAppend(function, entry, IrOpcode::PushI32, 2, {}, SsaType::I32);
  const SsaValueId less =
      primec::ssaAppend(function, entry, IrOpcode::CmpLtI32, 0, {one, two}, SsaType::Bool);
  primec::ssaSetCondBr(
      function, entry, less, SsaBranchTarget{thenBlock, {one}}, SsaBranchTarget{elseBlock, {two}});
  const SsaValueId called = primec::ssaAppend(
      function, thenBlock, IrOpcode::Call, 0, {function.blocks[thenBlock].params[0]}, SsaType::I32);
  primec::ssaSetBr(function, thenBlock, SsaBranchTarget{join, {called}});
  primec::ssaSetBr(
      function, elseBlock, SsaBranchTarget{join, {function.blocks[elseBlock].params[0]}});
  primec::ssaSetRet(function, join, function.blocks[join].params[0]);
  return function;
}

// /loop() -> i32: counts to ten through a block parameter that the back edge updates.
inline SsaFunction loopFunction() {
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
  const SsaValueId one = primec::ssaAppend(function, body, IrOpcode::PushI32, 1, {}, SsaType::I32);
  const SsaValueId next =
      primec::ssaAppend(function, body, IrOpcode::AddI32, 0, {counter, one}, SsaType::I32);
  primec::ssaSetBr(function, body, SsaBranchTarget{header, {next}});
  primec::ssaSetRet(function, exit, function.blocks[exit].params[0]);
  return function;
}

// /callee, /main and /loop; the entry is /main.
inline SsaModule wellFormedModule() {
  SsaModule module;
  module.functions.push_back(calleeFunction());
  module.functions.push_back(diamondFunction());
  module.functions.push_back(loopFunction());
  module.entryIndex = 1;
  return module;
}

} // namespace ssa_test
