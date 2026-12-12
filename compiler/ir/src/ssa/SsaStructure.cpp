#include "primec/ir/ssa/SsaStructure.h"

#include "primec/ir/ssa/SsaDominators.h"

#include <algorithm>

namespace primec {
namespace {

using Kind = SsaStructureNode::Kind;
using Nodes = std::vector<SsaStructureNode>;

// What a frame of the structure is, to find the frame a branch leaves.
struct Frame {
  Kind kind = Kind::Block;
  SsaBlockId label = SsaNoBlock;
};

SsaStructureNode makeNode(Kind kind, SsaBlockId block) {
  SsaStructureNode node;
  node.kind = kind;
  node.block = block;
  return node;
}

class Structurer {
public:
  explicit Structurer(const SsaFunction &function)
      : function_(function), dominators_(computeSsaDominators(function)) {
    const size_t count = function.blocks.size();
    children_.resize(count);
    forwardIn_.assign(count, 0);
    loopHeader_.assign(count, false);
    for (const SsaBlockId block : dominators_.reversePostOrder) {
      if (block != 0) {
        children_[dominators_.immediateDominator[block]].push_back(block);
      }
      for (const SsaBlockId successor : ssaSuccessors(function.blocks[block])) {
        if (isBackEdge(block, successor)) {
          loopHeader_[successor] = true;
        } else {
          ++forwardIn_[successor];
        }
      }
    }
  }

  bool run(SsaStructure &out, std::string &error) {
    if (function_.blocks.empty()) {
      error = "the function has no blocks";
      return false;
    }
    for (const SsaBlockId block : dominators_.reversePostOrder) {
      for (const SsaBlockId successor : ssaSuccessors(function_.blocks[block])) {
        if (isBackEdge(block, successor) && !dominators_.dominates(successor, block)) {
          error = "the function is irreducible: b" + std::to_string(block) + " branches back to b" +
                  std::to_string(successor) + ", which does not dominate it";
          return false;
        }
      }
    }
    out.nodes.clear();
    error_.clear();
    doTree(0, out.nodes);
    if (!error_.empty()) {
      error = error_;
      return false;
    }
    return true;
  }

private:
  // An edge to a block that does not come later in reverse post-order goes back.
  bool isBackEdge(SsaBlockId from, SsaBlockId to) const {
    return dominators_.order[to] <= dominators_.order[from];
  }

  bool isMerge(SsaBlockId block) const {
    return forwardIn_[block] >= 2;
  }

  void fail(const std::string &message) {
    if (error_.empty()) {
      error_ = message;
    }
  }

  // The tree of `block` and the blocks it dominates that follow it.
  void doTree(SsaBlockId block, Nodes &out) {
    if (!loopHeader_[block]) {
      nodeWithin(block, out);
      return;
    }
    SsaStructureNode loop = makeNode(Kind::Loop, block);
    context_.push_back({Kind::Loop, block});
    nodeWithin(block, loop.body);
    context_.pop_back();
    out.push_back(std::move(loop));
  }

  // The code of `block` inside one `block` frame per merge block it dominates directly, the frame of the merge block
  // that comes last in reverse post-order outermost.
  void nodeWithin(SsaBlockId block, Nodes &out) {
    std::vector<SsaBlockId> merges;
    for (const SsaBlockId child : children_[block]) {
      if (isMerge(child)) {
        merges.push_back(child);
      }
    }
    within(block, merges, merges.size(), out);
  }

  void within(SsaBlockId block, const std::vector<SsaBlockId> &merges, size_t count, Nodes &out) {
    if (count == 0) {
      codeOf(block, out);
      return;
    }
    const SsaBlockId merge = merges[count - 1];
    SsaStructureNode frame = makeNode(Kind::Block, merge);
    context_.push_back({Kind::Block, merge});
    within(block, merges, count - 1, frame.body);
    context_.pop_back();
    out.push_back(std::move(frame));
    doTree(merge, out);
  }

  void codeOf(SsaBlockId block, Nodes &out) {
    out.push_back(makeNode(Kind::Code, block));
    const SsaTerminator &terminator = function_.blocks[block].terminator;
    switch (terminator.kind) {
    case SsaTerminatorKind::Br:
      doBranch(block, terminator.onTrue.block, true, out);
      return;
    case SsaTerminatorKind::CondBr: {
      SsaStructureNode branch = makeNode(Kind::If, block);
      context_.push_back({Kind::If, block});
      doBranch(block, terminator.onTrue.block, true, branch.body);
      doBranch(block, terminator.onFalse.block, false, branch.elseBody);
      context_.pop_back();
      out.push_back(std::move(branch));
      return;
    }
    case SsaTerminatorKind::Ret:
    case SsaTerminatorKind::RetVoid:
    case SsaTerminatorKind::Trap:
    case SsaTerminatorKind::End:
      out.push_back(makeNode(Kind::Terminate, block));
      return;
    case SsaTerminatorKind::None:
      fail("b" + std::to_string(block) + " has no terminator");
      return;
    }
  }

  // The edge of `from` to `to`: a branch out of the frames when `to` is a loop header it is inside or a merge block, and
  // `to`'s own tree when `from` is its only forward predecessor.
  void doBranch(SsaBlockId from, SsaBlockId to, bool trueEdge, Nodes &out) {
    const bool back = isBackEdge(from, to);
    if (!back && !isMerge(to)) {
      const size_t first = out.size();
      doTree(to, out);
      if (first < out.size()) {
        out[first].edgeFrom = from;
        out[first].edgeIsTrue = trueEdge;
      }
      return;
    }
    const Kind wanted = back ? Kind::Loop : Kind::Block;
    for (size_t i = context_.size(); i > 0; --i) {
      if (context_[i - 1].kind == wanted && context_[i - 1].label == to) {
        SsaStructureNode branch = makeNode(Kind::Branch, from);
        branch.target = to;
        branch.trueEdge = trueEdge;
        branch.depth = static_cast<uint32_t>(context_.size() - i);
        out.push_back(std::move(branch));
        return;
      }
    }
    fail("b" + std::to_string(from) + " branches to b" + std::to_string(to) +
         ", which has no frame around it");
  }

  const SsaFunction &function_;
  SsaDominators dominators_;
  std::vector<std::vector<SsaBlockId>> children_;
  std::vector<uint32_t> forwardIn_;
  std::vector<bool> loopHeader_;
  std::vector<Frame> context_;
  std::string error_;
};

// The walk of verifySsaStructure.
struct Checker {
  const SsaFunction &function;
  std::vector<uint32_t> codeCount;
  std::vector<Frame> context;
  std::string error;

  bool fail(const std::string &message) {
    if (error.empty()) {
      error = message;
    }
    return false;
  }

  bool walk(const Nodes &nodes) {
    for (const SsaStructureNode &node : nodes) {
      if (node.block >= function.blocks.size()) {
        return fail("a node names the block " + std::to_string(node.block) +
                    ", which does not exist");
      }
      switch (node.kind) {
      case Kind::Code:
        ++codeCount[node.block];
        break;
      case Kind::Block:
      case Kind::Loop: {
        context.push_back({node.kind, node.block});
        const bool ok = walk(node.body);
        context.pop_back();
        if (!ok) {
          return false;
        }
        break;
      }
      case Kind::If: {
        if (function.blocks[node.block].terminator.kind != SsaTerminatorKind::CondBr) {
          return fail("an if names b" + std::to_string(node.block) +
                      ", which does not end in a CondBr");
        }
        context.push_back({Kind::If, node.block});
        const bool ok =
            !node.body.empty() && !node.elseBody.empty() && walk(node.body) && walk(node.elseBody);
        context.pop_back();
        if (!ok) {
          return fail("the if of b" + std::to_string(node.block) + " is malformed");
        }
        break;
      }
      case Kind::Branch: {
        if (node.depth >= context.size()) {
          return fail("a branch of b" + std::to_string(node.block) +
                      " leaves more frames than there are");
        }
        const Frame &frame = context[context.size() - 1 - node.depth];
        if ((frame.kind != Kind::Block && frame.kind != Kind::Loop) || frame.label != node.target) {
          return fail("the branch of b" + std::to_string(node.block) + " to b" +
                      std::to_string(node.target) + " leaves the wrong frame");
        }
        const SsaTerminator &terminator = function.blocks[node.block].terminator;
        const SsaBranchTarget &edge = node.trueEdge ? terminator.onTrue : terminator.onFalse;
        if (edge.block != node.target) {
          return fail("the branch of b" + std::to_string(node.block) +
                      " names an edge that does not go to b" + std::to_string(node.target));
        }
        break;
      }
      case Kind::Terminate:
        break;
      }
    }
    return true;
  }
};

const char *kindName(Kind kind) {
  switch (kind) {
  case Kind::Code:
    return "code";
  case Kind::Block:
    return "block";
  case Kind::Loop:
    return "loop";
  case Kind::If:
    return "if";
  case Kind::Branch:
    return "br";
  case Kind::Terminate:
    return "end";
  }
  return "?";
}

void format(const Nodes &nodes, size_t indent, std::string &out) {
  const std::string pad(indent * 2, ' ');
  for (const SsaStructureNode &node : nodes) {
    out += pad + kindName(node.kind) + " b" + std::to_string(node.block);
    if (node.kind == Kind::Branch) {
      out += " -> b" + std::to_string(node.target) + " depth " + std::to_string(node.depth) +
             (node.trueEdge ? " true" : " false");
    }
    out += "\n";
    format(node.body, indent + 1, out);
    if (node.kind == Kind::If) {
      out += pad + "else\n";
      format(node.elseBody, indent + 1, out);
    }
  }
}

} // namespace

bool buildSsaStructure(const SsaFunction &function, SsaStructure &out, std::string &error) {
  Structurer structurer(function);
  return structurer.run(out, error);
}

bool verifySsaStructure(const SsaFunction &function,
                        const SsaStructure &structure,
                        std::string &error) {
  Checker checker{function, std::vector<uint32_t>(function.blocks.size(), 0), {}, {}};
  const SsaDominators dominators = computeSsaDominators(function);
  if (!checker.walk(structure.nodes)) {
    error = checker.error;
    return false;
  }
  for (size_t block = 0; block < function.blocks.size(); ++block) {
    const uint32_t expected = dominators.isReachable(static_cast<SsaBlockId>(block)) ? 1 : 0;
    if (checker.codeCount[block] != expected) {
      error = "b" + std::to_string(block) + " has its code " +
              std::to_string(checker.codeCount[block]) + " times, not " + std::to_string(expected);
      return false;
    }
  }
  return true;
}

std::string formatSsaStructure(const SsaStructure &structure) {
  std::string out;
  format(structure.nodes, 0, out);
  return out;
}

} // namespace primec
