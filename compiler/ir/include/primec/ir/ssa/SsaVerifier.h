#pragma once

#include <string>
#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// One thing the verifier found wrong. `rule` names the rule that reported it (the list is below), the ids say where:
// `function` indexes SsaModule::functions, `block` and `value` are SsaNoBlock and SsaNoValue when the finding is not
// about one (`function` is SsaNoFunction for a finding about the module).
constexpr size_t SsaNoFunction = ~size_t{0};

struct SsaVerifierDiagnostic {
  std::string rule;
  size_t function = SsaNoFunction;
  SsaBlockId block = SsaNoBlock;
  SsaValueId value = SsaNoValue;
  std::string message;
};

// The rules, in the order they run on each function (module-entry runs once, first):
//   module-entry         the entry index is -1 or names a function with a body
//   function-shape       a declaration has no blocks, a function with a body has some, the return type is one PSIR has
//   value-definition     every value is defined once, where the value table says it is, and has a type but void
//   entry-block          block 0 has no predecessor and its parameters are the function's parameter types
//   terminator           every block ends in a terminator whose targets, condition and returned value are in range
//   branch-arguments     a branch passes as many arguments as the target has parameters, with the same types
//   dominance            every use of a value is dominated by its definition (a parameter is defined at the block's
//                        start, an instruction result after the instruction, a branch argument at the branch)
// The next three run in one pass over the instructions:
//   immediates           an immediate names a function, host import or string that exists, and the opcode has an
//                        instruction form (no Dup, Pop, jump or return)
//   operand-types        an instruction has the operands of its opcode signature, each of an accepted type
//   result-types         an instruction has a result when its signature gives one, of the type the signature fixes
//   return-type          `ret` returns the function's return type, `ret_void` is in a function that returns void
//   condition-type       a `cond_br` condition is an integer, as PSIR tests with JumpIfZero
// Findings are listed by function, then in rule order, then by block and instruction, so equal modules give equal
// findings.
bool verifySsaModule(const SsaModule &module, std::vector<SsaVerifierDiagnostic> &diagnostics);

// `[rule] function /f block b2 value %5: message`, omitting the parts that are not set.
std::string formatSsaVerifierDiagnostic(const SsaModule &module,
                                        const SsaVerifierDiagnostic &diagnostic);

// True when the module is well formed; otherwise `error` is the first finding, formatted.
bool verifySsaModule(const SsaModule &module, std::string &error);

} // namespace primec
