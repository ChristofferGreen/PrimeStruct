#include "test_ir_pipeline_wasm_helpers.h"

using namespace ir_pipeline_wasm_test;

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

using primec::IrOpcode;

// The shapes below are the jump patterns the optimizer's SSA write-back gives a function at -O1 and above: the test
// of a `while (true)` loop folded away, a `break` that leaves past the code a loop's exit runs, and an operand left on
// the stack across a branch that the trapping arm drops.
bool emitsFunction(const std::vector<primec::IrInstruction> &instructions,
                   std::vector<uint8_t> &bytes,
                   std::string &error) {
  primec::WasmEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions = instructions;
  module.functions.push_back(mainFn);
  return emitter.emitModule(module, bytes, error);
}

} // namespace

TEST_CASE("wasm emitter lowers a loop without a guard that a jump leaves") {
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE(emitsFunction({{IrOpcode::PushI32, 3},
                         {IrOpcode::StoreLocal, 0},
                         {IrOpcode::LoadLocal, 0},
                         {IrOpcode::PushI32, 0},
                         {IrOpcode::CmpEqI32, 0},
                         {IrOpcode::JumpIfZero, 7},
                         {IrOpcode::Jump, 12},
                         {IrOpcode::LoadLocal, 0},
                         {IrOpcode::PushI32, 1},
                         {IrOpcode::SubI32, 0},
                         {IrOpcode::StoreLocal, 0},
                         {IrOpcode::Jump, 2},
                         {IrOpcode::LoadLocal, 0},
                         {IrOpcode::ReturnI32, 0}},
                        bytes,
                        error));
  CHECK(error.empty());
  // loop, the test `if`, the break as the return inside it, the back edge `br 0` and the end of the loop.
  CHECK(containsByteSequence(
      bytes, {0x03, 0x40, 0x20, 0x00, 0x41, 0x00, 0x46, 0x04, 0x40, 0x20, 0x00, 0x0f, 0x0b}));
  CHECK(containsByteSequence(bytes, {0x0c, 0x00, 0x0b}));
}

TEST_CASE("wasm emitter lowers a loop without a guard that only a return leaves") {
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE(emitsFunction({{IrOpcode::PushI32, 3},
                         {IrOpcode::StoreLocal, 0},
                         {IrOpcode::LoadLocal, 0},
                         {IrOpcode::PushI32, 0},
                         {IrOpcode::CmpEqI32, 0},
                         {IrOpcode::JumpIfZero, 8},
                         {IrOpcode::LoadLocal, 0},
                         {IrOpcode::ReturnI32, 0},
                         {IrOpcode::LoadLocal, 0},
                         {IrOpcode::PushI32, 1},
                         {IrOpcode::SubI32, 0},
                         {IrOpcode::StoreLocal, 0},
                         {IrOpcode::Jump, 2}},
                        bytes,
                        error));
  CHECK(error.empty());
  // loop ... br 0, end, unreachable: nothing runs after a loop that is left only by a return; the return is inside the
  // test `if`.
  CHECK(containsByteSequence(bytes, {0x04, 0x40, 0x20, 0x00, 0x0f, 0x0b}));
  CHECK(containsByteSequence(bytes, {0x0c, 0x00, 0x0b, 0x00}));
}

TEST_CASE("wasm emitter leaves an unguarded loop by the jump of an if nested in an if") {
  std::vector<uint8_t> bytes;
  std::string error;
  // The inner `if` ends the outer one's then part and jumps over the same instruction; its then part ends in the
  // `break`.
  REQUIRE(emitsFunction(
      {{IrOpcode::PushI32, 3},     {IrOpcode::StoreLocal, 0}, {IrOpcode::LoadLocal, 0},
       {IrOpcode::PushI32, 0},     {IrOpcode::CmpGtI32, 0},   {IrOpcode::JumpIfZero, 15},
       {IrOpcode::LoadLocal, 0},   {IrOpcode::PushI32, 2},    {IrOpcode::CmpEqI32, 0},
       {IrOpcode::JumpIfZero, 15}, {IrOpcode::PushI32, 9},    {IrOpcode::StoreLocal, 1},
       {IrOpcode::PushI32, 8},     {IrOpcode::StoreLocal, 1}, {IrOpcode::Jump, 20},
       {IrOpcode::LoadLocal, 0},   {IrOpcode::PushI32, 1},    {IrOpcode::SubI32, 0},
       {IrOpcode::StoreLocal, 0},  {IrOpcode::Jump, 2},       {IrOpcode::LoadLocal, 1},
       {IrOpcode::ReturnI32, 0}},
      bytes,
      error));
  CHECK(error.empty());
}

TEST_CASE("wasm emitter lowers an if whose then part holds a whole loop") {
  std::vector<uint8_t> bytes;
  std::string error;
  // The part ends in the loop's back edge; the loop head lies inside the part, so the edge is not the part's own.
  REQUIRE(emitsFunction({{IrOpcode::PushI32, 1},
                         {IrOpcode::StoreLocal, 0},
                         {IrOpcode::LoadLocal, 0},
                         {IrOpcode::JumpIfZero, 15},
                         {IrOpcode::PushI32, 3},
                         {IrOpcode::StoreLocal, 1},
                         {IrOpcode::LoadLocal, 1},
                         {IrOpcode::PushI32, 0},
                         {IrOpcode::CmpGtI32, 0},
                         {IrOpcode::JumpIfZero, 15},
                         {IrOpcode::LoadLocal, 1},
                         {IrOpcode::PushI32, 1},
                         {IrOpcode::SubI32, 0},
                         {IrOpcode::StoreLocal, 1},
                         {IrOpcode::Jump, 6},
                         {IrOpcode::LoadLocal, 1},
                         {IrOpcode::ReturnI32, 0}},
                        bytes,
                        error));
  CHECK(error.empty());
}

TEST_CASE("wasm emitter drops an operand below a trapping arm") {
  std::vector<uint8_t> bytes;
  std::string error;
  // The 7 stays on the stack across the branch; the arm that traps pops it first, the arm that does not keeps it.
  REQUIRE(emitsFunction({{IrOpcode::PushI32, 7},
                         {IrOpcode::PushI32, 1},
                         {IrOpcode::JumpIfZero, 5},
                         {IrOpcode::Pop, 0},
                         {IrOpcode::Trap, 3},
                         {IrOpcode::ReturnI32, 0}},
                        bytes,
                        error));
  CHECK(error.empty());
}

TEST_CASE("wasm emitter rejects an arm that pops an operand below it and falls out") {
  std::vector<uint8_t> bytes;
  std::string error;
  CHECK_FALSE(emitsFunction({{IrOpcode::PushI32, 7},
                             {IrOpcode::PushI32, 1},
                             {IrOpcode::JumpIfZero, 4},
                             {IrOpcode::Pop, 0},
                             {IrOpcode::ReturnI32, 0}},
                            bytes,
                            error));
  CHECK(error.find("unsupported control-flow pattern") != std::string::npos);
}

namespace {

// The module of one function emitted from the structure of its SSA CFG (`structureAllFunctions`) or by the jump
// patterns.
bool emitsFunctionWith(bool structured,
                       const std::vector<primec::IrInstruction> &instructions,
                       std::vector<uint8_t> &bytes,
                       std::string &error) {
  primec::WasmEmitter emitter;
  emitter.structureAllFunctions = structured;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions = instructions;
  module.functions.push_back(mainFn);
  return emitter.emitModule(module, bytes, error);
}

} // namespace

TEST_CASE("wasm emitter takes the if nesting of a function from its SSA structure") {
  // `if (c) { x = 10 } else { x = 20 }; return x`, whose branches pass no value on the operand stack.
  const std::vector<primec::IrInstruction> body = {{IrOpcode::PushI32, 1},
                                                   {IrOpcode::JumpIfZero, 5},
                                                   {IrOpcode::PushI32, 10},
                                                   {IrOpcode::StoreLocal, 0},
                                                   {IrOpcode::Jump, 7},
                                                   {IrOpcode::PushI32, 20},
                                                   {IrOpcode::StoreLocal, 0},
                                                   {IrOpcode::LoadLocal, 0},
                                                   {IrOpcode::ReturnI32, 0}};
  std::vector<uint8_t> patterns;
  std::vector<uint8_t> structured;
  std::string error;
  REQUIRE(emitsFunctionWith(false, body, patterns, error));
  REQUIRE(emitsFunctionWith(true, body, structured, error));
  CHECK(error.empty());
  // A void `if` with an `else`, and the code of the function between its `end`s.
  CHECK(containsByteSequence(structured, {0x04, 0x40}));
  CHECK(containsByteSequence(structured, {0x05}));
}

TEST_CASE("wasm emitter takes the loop nesting of a function from its SSA structure") {
  // `x = 0; while (x < 10) { x = x + 1 }; return x`
  const std::vector<primec::IrInstruction> body = {{IrOpcode::PushI32, 0},
                                                   {IrOpcode::StoreLocal, 0},
                                                   {IrOpcode::LoadLocal, 0},
                                                   {IrOpcode::PushI32, 10},
                                                   {IrOpcode::CmpLtI32, 0},
                                                   {IrOpcode::JumpIfZero, 11},
                                                   {IrOpcode::LoadLocal, 0},
                                                   {IrOpcode::PushI32, 1},
                                                   {IrOpcode::AddI32, 0},
                                                   {IrOpcode::StoreLocal, 0},
                                                   {IrOpcode::Jump, 2},
                                                   {IrOpcode::LoadLocal, 0},
                                                   {IrOpcode::ReturnI32, 0}};
  std::vector<uint8_t> structured;
  std::string error;
  REQUIRE(emitsFunctionWith(true, body, structured, error));
  CHECK(error.empty());
  // A `loop` whose back edge is `br 0` out of the `if` that holds the loop's exit.
  CHECK(containsByteSequence(structured, {0x03, 0x40}));
  CHECK(containsByteSequence(structured, {0x0c}));
}

TEST_CASE("wasm emitter leaves a function that takes a local's address to the jump patterns") {
  const std::vector<primec::IrInstruction> body = {{IrOpcode::PushI32, 1},
                                                   {IrOpcode::StoreLocal, 0},
                                                   {IrOpcode::AddressOfLocal, 0},
                                                   {IrOpcode::Pop, 0},
                                                   {IrOpcode::PushI32, 1},
                                                   {IrOpcode::JumpIfZero, 7},
                                                   {IrOpcode::PushI32, 2},
                                                   {IrOpcode::ReturnI32, 0}};
  std::vector<uint8_t> patterns;
  std::vector<uint8_t> structured;
  std::string patternError;
  std::string structuredError;
  const bool patternsOk = emitsFunctionWith(false, body, patterns, patternError);
  const bool structuredOk = emitsFunctionWith(true, body, structured, structuredError);
  CHECK(patternsOk == structuredOk);
  CHECK(patterns == structured);
  CHECK(patternError == structuredError);
}

TEST_CASE(
    "wasm emitter still rejects a loop whose operand stack grows when asked to structure it") {
  std::vector<uint8_t> bytes;
  std::string error;
  CHECK_FALSE(emitsFunctionWith(true, {{IrOpcode::PushI32, 1}, {IrOpcode::Jump, 0}}, bytes, error));
  CHECK(error.find("unsupported control-flow pattern") != std::string::npos);
}

TEST_SUITE_END();
