#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Tier 1 of the formal verification plan (docs/architecture/FormalVerificationPlan.md): a zero-dependency abstract
// interpretation of a verified SsaModule that proves, without a solver, the simple facts a runtime check asks for. It
// changes nothing: it publishes, for every check it can see, whether the check can never fire.
//
// What it tracks. Every SSA value is the 64-bit slot read as a signed integer. The abstract state is a set of
// difference constraints `x - y <= c` over values (a bound on one value is a constraint against zero), kept closed, so
// an interval (`0 <= i`) and a relation (`i < count`, `count(dst) == count(src)`) are one kind of fact. Integer
// arithmetic wraps (docs/spec/type-system.md): an operation gives a result fact only when the true result provably fits
// the slot, and a SextI32 keeps its operand only when the operand fits 32 bits; otherwise the result is as unknown as
// the type allows. States join by keeping the weaker bound of both sides, and widen at loop heads by dropping every
// constraint that did not hold unchanged, so the analysis terminates.
//
// Where facts come from.
//   - constants and arithmetic on values with known bounds
//   - branch conditions: the edge of a `cond_br` on a comparison (or on a plain integer, read as `!= 0`) refines the
//     state, so a `require(...)` guard (a branch whose failing edge ends the program) assumes its predicate afterwards
//   - loop heads: a block parameter, and a local that is stored differently on the edges into a block, is a new value
//     there that carries what holds on every incoming edge
//   - parameter assumptions the caller passes in SsaRangeOptions (a `require` on a parameter of the function)
//   - locals the function never takes the address of (the analysis tracks what each slot holds), and the words of
//     memory a load read and no instruction since may have written (two loads of `count(v)` give one value). Memory
//     is assumed free of data races: the analysis does not model another task writing between two loads.
//
// What it publishes: an SsaRangeFacts, with a bound for every value and a discharge fact for every obligation.
// Obligations are the checks the lowering leaves in the SSA form:
//   Divisor   a DivI32, DivI64 or DivU64 whose divisor can be zero; proved when the divisor is never zero
//   Bounds    a `cond_br` with one edge into a fault block (a block that ends the program with the message "... index
//             out of bounds"); proved when that edge can never be taken
//   Contract  the same shape for any other fault block: a `require(...)` / `ensure(...)` check, an empty-container
//             check, and so on
// A fault block has no successors and either ends in a `trap` or prints to stderr before it returns.
//
// A proved obligation holds on every execution that reaches it; an unproved one may or may not fire. A function the
// analysis gave up on (`converged` is false) has dropped what it knew at the loop it could not settle, so its facts are
// weaker, never wrong.

enum class SsaObligationKind : uint8_t { Bounds, Divisor, Contract };

enum class SsaDischarge : uint8_t { Proved, Unproved };

// `instruction` of a fact about a branch.
constexpr uint32_t SsaFactAtTerminator = 0xFFFFFFFFu;

struct SsaDischargeFact {
  SsaBlockId block = 0;
  // Index of the instruction (a divisor fact), or SsaFactAtTerminator (a branch into a fault block).
  uint32_t instruction = SsaFactAtTerminator;
  SsaObligationKind kind = SsaObligationKind::Contract;
  SsaDischarge status = SsaDischarge::Unproved;
  // False when no execution reaches the block (the obligation holds vacuously).
  bool reachable = true;
};

// The signed range every execution gives a value; the full int64 range when nothing is known.
struct SsaValueRange {
  int64_t min = INT64_MIN;
  int64_t max = INT64_MAX;
};

struct SsaFunctionRangeFacts {
  // Index into SsaModule::functions.
  size_t function = 0;
  // False when the analysis gave up on a loop (it hit its visit limit) and dropped what it knew there.
  bool converged = true;
  // One range per SSA value of the function.
  std::vector<SsaValueRange> values;
  // In block order, then instruction order, the terminator last.
  std::vector<SsaDischargeFact> obligations;
};

struct SsaRangeFacts {
  // One entry per function with a body, in function order.
  std::vector<SsaFunctionRangeFacts> functions;
};

// What a function's caller promises: parameter `parameter` of function `function` is in [min, max].
struct SsaParameterAssumption {
  size_t function = 0;
  uint32_t parameter = 0;
  int64_t min = INT64_MIN;
  int64_t max = INT64_MAX;
};

struct SsaRangeOptions {
  std::vector<SsaParameterAssumption> parameterAssumptions;
  // Visits of one block before the analysis stops refining it (a safety net; widening ends loops long before).
  uint32_t maxBlockVisits = 64;
};

// Analyzes a single non-import function of a module that passes verifySsaModule.
SsaFunctionRangeFacts analyzeSsaFunctionRanges(const SsaModule &module,
                                               size_t functionIndex,
                                               const SsaRangeOptions &options = {});

// Analyzes every function of a module that passes verifySsaModule. Equal modules and options give equal facts.
SsaRangeFacts analyzeSsaRanges(const SsaModule &module, const SsaRangeOptions &options = {});

const char *ssaObligationKindName(SsaObligationKind kind);

// One line per obligation, `function /f block b2 instruction 5 divisor proved` (`terminator` for a branch), in the order
// of the facts; `proved (unreachable)` for a block no execution reaches. The text is the golden form for tests.
std::string formatSsaDischargeFacts(const SsaModule &module, const SsaRangeFacts &facts);

} // namespace primec
