#include "SsaTestModules.h"
#include "primec/ir/ssa/SsaStructure.h"

#include "third_party/doctest.h"

#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.structure");

namespace {

using namespace ssa_test;
using primec::SsaStructure;

// One block of a CFG sketch: `br` jumps to `first`, `cond` branches to `first` when true and `second` otherwise, `ret`
// returns. The blocks carry no instructions and no parameters: the structure only reads the shape.
struct Sketch {
  enum Kind { Br, Cond, Ret, Open } kind;
  SsaBlockId first = 0;
  SsaBlockId second = 0;
};

SsaFunction functionOf(const std::vector<Sketch> &blocks) {
  SsaFunction function = makeFunction("/shape", {}, SsaType::Void);
  for (size_t i = 0; i < blocks.size(); ++i) {
    primec::ssaAddBlock(function, {});
  }
  for (size_t i = 0; i < blocks.size(); ++i) {
    const SsaBlockId block = static_cast<SsaBlockId>(i);
    switch (blocks[i].kind) {
    case Sketch::Br:
      primec::ssaSetBr(function, block, SsaBranchTarget{blocks[i].first, {}});
      break;
    case Sketch::Cond: {
      const SsaValueId condition =
          primec::ssaAppend(function, block, IrOpcode::PushI32, 1, {}, SsaType::Bool);
      primec::ssaSetCondBr(function,
                           block,
                           condition,
                           SsaBranchTarget{blocks[i].first, {}},
                           SsaBranchTarget{blocks[i].second, {}});
      break;
    }
    case Sketch::Ret:
      primec::ssaSetRetVoid(function, block);
      break;
    case Sketch::Open:
      break;
    }
  }
  return function;
}

// The text of the structure of `blocks`, after checking that the structure verifies.
std::string structureOf(const std::vector<Sketch> &blocks) {
  const SsaFunction function = functionOf(blocks);
  SsaStructure structure;
  std::string error;
  REQUIRE(primec::buildSsaStructure(function, structure, error));
  CHECK(error.empty());
  CHECK(primec::verifySsaStructure(function, structure, error));
  return primec::formatSsaStructure(structure);
}

} // namespace

TEST_CASE("structure of a straight line writes each block once") {
  CHECK(structureOf({{Sketch::Br, 1}, {Sketch::Ret}}) == "code b0\n"
                                                         "code b1\n"
                                                         "end b1\n");
}

TEST_CASE("structure of an if with two arms ends a block at the join") {
  CHECK(structureOf({{Sketch::Cond, 1, 2}, {Sketch::Br, 3}, {Sketch::Br, 3}, {Sketch::Ret}}) ==
        "block b3\n"
        "  code b0\n"
        "  if b0\n"
        "    code b1\n"
        "    br b1 -> b3 depth 1 true\n"
        "  else\n"
        "    code b2\n"
        "    br b2 -> b3 depth 1 true\n"
        "code b3\n"
        "end b3\n");
}

TEST_CASE("structure of an if without an else branches from the else edge") {
  CHECK(structureOf({{Sketch::Cond, 1, 2}, {Sketch::Br, 2}, {Sketch::Ret}}) ==
        "block b2\n"
        "  code b0\n"
        "  if b0\n"
        "    code b1\n"
        "    br b1 -> b2 depth 1 true\n"
        "  else\n"
        "    br b0 -> b2 depth 1 false\n"
        "code b2\n"
        "end b2\n");
}

TEST_CASE("structure of a while loop is a loop whose back edge branches to its start") {
  CHECK(structureOf({{Sketch::Br, 1}, {Sketch::Cond, 2, 3}, {Sketch::Br, 1}, {Sketch::Ret}}) ==
        "code b0\n"
        "loop b1\n"
        "  code b1\n"
        "  if b1\n"
        "    code b2\n"
        "    br b2 -> b1 depth 1 true\n"
        "  else\n"
        "    code b3\n"
        "    end b3\n");
}

TEST_CASE("structure of a loop with a break and a continue") {
  // b1 tests, b2 decides: b3 breaks to b5, b4 continues at b1.
  CHECK(structureOf({{Sketch::Br, 1},
                     {Sketch::Cond, 2, 5},
                     {Sketch::Cond, 3, 4},
                     {Sketch::Br, 5},
                     {Sketch::Br, 1},
                     {Sketch::Ret}}) == "code b0\n"
                                        "loop b1\n"
                                        "  block b5\n"
                                        "    code b1\n"
                                        "    if b1\n"
                                        "      code b2\n"
                                        "      if b2\n"
                                        "        code b3\n"
                                        "        br b3 -> b5 depth 2 true\n"
                                        "      else\n"
                                        "        code b4\n"
                                        "        br b4 -> b1 depth 3 true\n"
                                        "    else\n"
                                        "      br b1 -> b5 depth 1 false\n"
                                        "  code b5\n"
                                        "  end b5\n");
}

TEST_CASE("structure of a short-circuit join nests one block per merge block") {
  // b0 && b1 chooses b2, either test failing goes to b3; b2 and b3 join at b4.
  CHECK(structureOf({{Sketch::Cond, 1, 3},
                     {Sketch::Cond, 2, 3},
                     {Sketch::Br, 4},
                     {Sketch::Br, 4},
                     {Sketch::Ret}}) == "block b4\n"
                                        "  block b3\n"
                                        "    code b0\n"
                                        "    if b0\n"
                                        "      code b1\n"
                                        "      if b1\n"
                                        "        code b2\n"
                                        "        br b2 -> b4 depth 3 true\n"
                                        "      else\n"
                                        "        br b1 -> b3 depth 2 false\n"
                                        "    else\n"
                                        "      br b0 -> b3 depth 1 false\n"
                                        "  code b3\n"
                                        "  br b3 -> b4 depth 0 true\n"
                                        "code b4\n"
                                        "end b4\n");
}

TEST_CASE("structure of a return inside a loop ends that arm") {
  CHECK(structureOf({{Sketch::Br, 1}, {Sketch::Cond, 2, 3}, {Sketch::Ret}, {Sketch::Br, 1}}) ==
        "code b0\n"
        "loop b1\n"
        "  code b1\n"
        "  if b1\n"
        "    code b2\n"
        "    end b2\n"
        "  else\n"
        "    code b3\n"
        "    br b3 -> b1 depth 1 true\n");
}

TEST_CASE("structure of a nested loop branches to the loop it continues") {
  // The inner loop b2..b3 sits in the outer loop b1; b4 continues the outer loop, b5 leaves.
  CHECK(structureOf({{Sketch::Br, 1},
                     {Sketch::Br, 2},
                     {Sketch::Cond, 3, 4},
                     {Sketch::Br, 2},
                     {Sketch::Cond, 1, 5},
                     {Sketch::Ret}}) == "code b0\n"
                                        "loop b1\n"
                                        "  code b1\n"
                                        "  loop b2\n"
                                        "    code b2\n"
                                        "    if b2\n"
                                        "      code b3\n"
                                        "      br b3 -> b2 depth 1 true\n"
                                        "    else\n"
                                        "      code b4\n"
                                        "      if b4\n"
                                        "        br b4 -> b1 depth 3 true\n"
                                        "      else\n"
                                        "        code b5\n"
                                        "        end b5\n");
}

TEST_CASE("structure leaves out blocks no path reaches") {
  CHECK(structureOf({{Sketch::Ret}, {Sketch::Ret}}) == "code b0\n"
                                                       "end b0\n");
}

TEST_CASE("structure refuses an irreducible function") {
  // b1 and b2 branch to each other and the entry reaches both: neither dominates the other.
  const SsaFunction function = functionOf({{Sketch::Cond, 1, 2}, {Sketch::Br, 2}, {Sketch::Br, 1}});
  SsaStructure structure;
  std::string error;
  CHECK_FALSE(primec::buildSsaStructure(function, structure, error));
  CHECK(error.find("irreducible") != std::string::npos);
}

TEST_CASE("structure refuses a block without a terminator") {
  const SsaFunction function = functionOf({{Sketch::Br, 1}, {Sketch::Open}});
  SsaStructure structure;
  std::string error;
  CHECK_FALSE(primec::buildSsaStructure(function, structure, error));
  CHECK(error.find("no terminator") != std::string::npos);
}

TEST_CASE("structure verifier reports a branch that leaves the wrong frame") {
  const SsaFunction function =
      functionOf({{Sketch::Cond, 1, 2}, {Sketch::Br, 3}, {Sketch::Br, 3}, {Sketch::Ret}});
  SsaStructure structure;
  std::string error;
  REQUIRE(primec::buildSsaStructure(function, structure, error));
  // block b3 { code b0, if b0 { code b1, br ... } ... }: make the first branch leave one frame too few.
  structure.nodes[0].body[1].body[1].depth = 0;
  CHECK_FALSE(primec::verifySsaStructure(function, structure, error));
  CHECK(error.find("wrong frame") != std::string::npos);
}

TEST_CASE("structure verifier reports a block written twice") {
  const SsaFunction function = functionOf({{Sketch::Br, 1}, {Sketch::Ret}});
  SsaStructure structure;
  std::string error;
  REQUIRE(primec::buildSsaStructure(function, structure, error));
  structure.nodes.push_back(structure.nodes.front());
  CHECK_FALSE(primec::verifySsaStructure(function, structure, error));
  CHECK(error.find("b0") != std::string::npos);
}

TEST_SUITE_END();
