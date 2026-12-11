#pragma once

#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Helpers that build an SsaFunction and keep its value table in step with its blocks. They do not check anything; the
// verifier does. The PSIR bridge and the tests build functions with them.

// Appends a block whose parameters have `parameterTypes` and returns its id.
SsaBlockId ssaAddBlock(SsaFunction &function, const std::vector<SsaType> &parameterTypes);

// Appends one parameter of `type` to `block` and returns its value id.
SsaValueId ssaAddBlockParam(SsaFunction &function, SsaBlockId block, SsaType type);

// Appends an instruction to `block` and returns the id of its result, or SsaNoValue when `resultType` is Void.
SsaValueId ssaAppend(SsaFunction &function,
                     SsaBlockId block,
                     IrOpcode op,
                     uint64_t imm,
                     std::vector<SsaValueId> operands,
                     SsaType resultType,
                     uint32_t debugId = 0);

// Appends a Cast of `operand` to `resultType`.
SsaValueId
ssaAppendCast(SsaFunction &function, SsaBlockId block, SsaValueId operand, SsaType resultType);

void ssaSetBr(SsaFunction &function, SsaBlockId block, SsaBranchTarget target);
void ssaSetCondBr(SsaFunction &function,
                  SsaBlockId block,
                  SsaValueId condition,
                  SsaBranchTarget onTrue,
                  SsaBranchTarget onFalse);
void ssaSetRet(SsaFunction &function, SsaBlockId block, SsaValueId value);
void ssaSetRetVoid(SsaFunction &function, SsaBlockId block);
void ssaSetTrap(SsaFunction &function, SsaBlockId block, uint64_t exitCode);
void ssaSetEnd(SsaFunction &function, SsaBlockId block);

} // namespace primec
