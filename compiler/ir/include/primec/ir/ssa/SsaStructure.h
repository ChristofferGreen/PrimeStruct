#pragma once

#include <string>
#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// The structured form of one function's control flow: nested `block`, `loop` and `if` frames in which every branch
// names the frame it leaves by, the way a structured target (wasm) wants it. It is built from the CFG and the dominator
// tree with the algorithm of Ramsey, "Beyond Relooper": a block that two or more forward edges reach ends a `block`
// that starts at the head of its dominator-tree parent, a loop header starts a `loop`, a `CondBr` is an `if`, a forward
// edge to such a merge block is a branch to the end of its `block`, a back edge a branch to the start of its `loop`, and
// a block with one forward predecessor is written where that predecessor branches to it. The function must be
// reducible: every back edge (an edge to a block that does not come later in reverse post-order) goes to a block that
// dominates its source.
//
// The structure does not say what an edge passes: the instructions of a block and the arguments of its edges stay in
// the SsaFunction; a node names the block and, for a branch, which edge of that block's terminator it is.
struct SsaStructureNode {
  enum class Kind : uint8_t {
    // The non-terminator instructions of `block`.
    Code,
    // Frames: `body` runs inside. A `Block` ends just before the code of `block` (a branch to it leaves the frame); a
    // `Loop` starts with the code of `block`, its header (a branch to it re-enters the frame).
    Block,
    Loop,
    // The `CondBr` of `block`: `body` runs when the condition holds, `elseBody` when it does not. It is a frame too.
    If,
    // Leaves `depth` frames (0 is the innermost) to the edge of `block`'s terminator named by `trueEdge` (`Br` and the
    // true edge of a `CondBr` are the true edge), which goes to `target`.
    Branch,
    // The terminator of `block` is a `Ret`, `RetVoid`, `Trap` or `End`.
    Terminate,
  };

  Kind kind = Kind::Code;
  SsaBlockId block = SsaNoBlock;
  SsaBlockId target = SsaNoBlock;
  bool trueEdge = true;
  uint32_t depth = 0;
  // Set on the first node of a block's tree that is written where the edge of `edgeFrom` (the true edge when
  // `edgeIsTrue`) falls into it, because `edgeFrom` is the block's only forward predecessor. What the edge passes
  // (the arguments of the target's parameters) is to be done before the node, the way a `Branch` node does it for
  // the edges that leave a frame. SsaNoBlock on every other node.
  SsaBlockId edgeFrom = SsaNoBlock;
  bool edgeIsTrue = true;
  std::vector<SsaStructureNode> body;
  std::vector<SsaStructureNode> elseBody;
};

struct SsaStructure {
  std::vector<SsaStructureNode> nodes;
};

// Builds the structure of a function with blocks (not an import). Returns false and says why in `error` when the
// function cannot be structured: it is irreducible, or a terminator is not set. Blocks no path from the entry reaches
// are left out.
bool buildSsaStructure(const SsaFunction &function, SsaStructure &out, std::string &error);

// Checks a structure against its function: every reachable block has its code once, every branch's depth names a frame
// that is the target's `block` end or `loop` start, and every edge of every terminator is a branch or is inlined as the
// target's own nodes exactly once. Returns false and says what is wrong in `error`.
bool verifySsaStructure(const SsaFunction &function,
                        const SsaStructure &structure,
                        std::string &error);

// A deterministic text of the structure, one node per line, nested by two spaces: `block b3`, `loop b1`, `code b0`,
// `if b0`, `else`, `br b0 -> b3 depth 1 true`, `end b2`.
std::string formatSsaStructure(const SsaStructure &structure);

} // namespace primec
