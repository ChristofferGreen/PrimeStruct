#pragma once

#include <string>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Deterministic text of an SsaModule: one line per block header, instruction and terminator, so equal modules print
// equal text and a golden test diffs line by line. The printer reads defensively: a module the verifier rejects (a value
// id or block id out of range, a block without a terminator) still prints, with `%?` and `b?` where an id is bad.
//
//   ssa.module entry=@/main functions=2
//   func @/main(i32) -> i32 effects=0x1 {
//   b0(%0: i32):
//     %1: i32 = PushI32 #5
//     %2: i32 = AddI32 %0, %1
//     %3: bool = CmpGtI32 %2, %1
//     cond_br %3, b1(%2), b2()
//   b1(%4: i32):
//     ret %4
//   b2():
//     %5: i64 = cast %2
//     ...
//   }
//
// An instruction is `<result>: <type> = <Opcode> [<immediate>] <operands>`; an immediate is `#n`, a callee is `@name`, a
// host function is `host(name)`. A function that is only a declaration prints as `import @name(types) -> type from
// "library"`.
std::string formatSsaModule(const SsaModule &module);

// One function (the lines formatSsaModule prints for it).
std::string formatSsaFunction(const SsaModule &module, size_t functionIndex);

} // namespace primec
