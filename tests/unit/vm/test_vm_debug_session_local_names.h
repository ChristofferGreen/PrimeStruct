#pragma once

// The names the lowerer gives the locals of a function (IrLowererLocalDebugNames.h) in a compile for a debugger, and
// what the state snapshot shows for them at a breakpoint of a compiled program.

#include "../ir_pipeline/test_ir_pipeline_helpers.h"
#include "primec/ir/IrLocalDebugSlots.h"
#include "primec/runtime/VmStateSnapshot.h"

namespace {

// A scalar, a struct local with a nested struct and a `bool` field, and a called function (recursive, so it is not
// inlined) with a scalar and a struct parameter.
const char *LocalNamesSource = R"(
[struct]
Point() {
  [i32] x{1i32}
  [bool] on{false}
}

[struct]
Segment() {
  [Point] start{Point{1i32, false}}
  [f64] length{1.0f64}
}

[return<i32>]
bump([i32] amount, [Point] where) {
  [i32] doubled{plus(amount, where.x)}
  if(less_than(amount, 1i32)) {
    return(doubled)
  } else {
    return(bump(minus(amount, 1i32), where))
  }
}

[return<i32>]
main() {
  [i32] a{5i32}
  [Segment] seg{Segment{Point{3i32, true}, 2.5f64}}
  [i32] b{bump(a, seg.start)}
  return(plus(b, seg.start.x))
}
)";

struct LocalNamesCompile {
  primec::IrModule module;
  std::string error;
  bool ok = false;
};

LocalNamesCompile compileLocalNames(bool forDebugger) {
  LocalNamesCompile out;
  PreparedCompilePipelineIrForTesting prepared;
  out.ok = prepareIrThroughCompilePipeline(
      LocalNamesSource, "/main", "vm", prepared, out.error, nullptr, forDebugger);
  out.module = std::move(prepared.ir);
  return out;
}

const primec::IrFunction *findIrFunction(const primec::IrModule &module, const std::string &name) {
  for (const primec::IrFunction &function : module.functions) {
    if (function.name == name) {
      return &function;
    }
  }
  return nullptr;
}

const primec::IrLocalDebugSlot *findDebugSlot(const primec::IrFunction &function, const std::string &name) {
  for (const primec::IrLocalDebugSlot &slot : function.localDebugSlots) {
    if (slot.name == name) {
      return &slot;
    }
  }
  return nullptr;
}

const primec::VmStateValue *findStateLocal(const std::vector<primec::VmStateValue> &locals, const std::string &name) {
  for (const primec::VmStateValue &local : locals) {
    if (local.name == name) {
      return &local;
    }
  }
  return nullptr;
}

} // namespace

TEST_CASE("the lowerer names the locals of a function for a debugger compile") {
  const LocalNamesCompile compiled = compileLocalNames(true);
  REQUIRE_MESSAGE(compiled.ok, compiled.error);
  const primec::IrFunction *main = findIrFunction(compiled.module, "/main");
  REQUIRE(main != nullptr);
  const primec::IrLocalDebugSlot *a = findDebugSlot(*main, "a");
  REQUIRE(a != nullptr);
  CHECK(a->typeName == "i32");
  const primec::IrLocalDebugSlot *seg = findDebugSlot(*main, "seg");
  REQUIRE(seg != nullptr);
  CHECK(seg->typeName == "/Segment");
  const primec::IrLocalDebugSlot *start = findDebugSlot(*main, "seg.start");
  REQUIRE(start != nullptr);
  CHECK(start->typeName == "/Point");
  // The frame block of a struct is a header slot, then a slot per scalar field with a nested struct inline: the
  // packed `IrStructLayout` offsets do not apply to it.
  CHECK(start->slotIndex == seg->slotIndex + 1);
  const primec::IrLocalDebugSlot *x = findDebugSlot(*main, "seg.start.x");
  const primec::IrLocalDebugSlot *on = findDebugSlot(*main, "seg.start.on");
  const primec::IrLocalDebugSlot *length = findDebugSlot(*main, "seg.length");
  REQUIRE(x != nullptr);
  REQUIRE(on != nullptr);
  REQUIRE(length != nullptr);
  CHECK(x->typeName == "i32");
  CHECK(x->slotIndex == start->slotIndex + 1);
  CHECK(on->typeName == "bool");
  CHECK(on->slotIndex == start->slotIndex + 2);
  CHECK(length->typeName == "f64");
  CHECK(length->slotIndex == start->slotIndex + 3);
}

TEST_CASE("the lowerer names the parameters of a called function for a debugger compile") {
  const LocalNamesCompile compiled = compileLocalNames(true);
  REQUIRE_MESSAGE(compiled.ok, compiled.error);
  const primec::IrFunction *bump = findIrFunction(compiled.module, "/bump");
  REQUIRE(bump != nullptr);
  const primec::IrLocalDebugSlot *amount = findDebugSlot(*bump, "amount");
  const primec::IrLocalDebugSlot *where = findDebugSlot(*bump, "where");
  const primec::IrLocalDebugSlot *doubled = findDebugSlot(*bump, "doubled");
  REQUIRE(amount != nullptr);
  REQUIRE(where != nullptr);
  REQUIRE(doubled != nullptr);
  CHECK(amount->typeName == "i32");
  // A struct parameter arrives as the address of the caller's block.
  CHECK(where->typeName == "Reference</Point>");
  CHECK(doubled->typeName == "i32");
}

TEST_CASE("the snapshot of a compiled program shows each local and field with its own value") {
  const LocalNamesCompile compiled = compileLocalNames(true);
  REQUIRE_MESSAGE(compiled.ok, compiled.error);
  const primec::IrFunction *main = findIrFunction(compiled.module, "/main");
  REQUIRE(main != nullptr);
  const size_t mainIndex = static_cast<size_t>(main - compiled.module.functions.data());
  primec::VmDebugSession session;
  std::string error;
  REQUIRE_MESSAGE(session.start(compiled.module, error, std::vector<std::string_view>{"prog"}), error);
  // The last instruction returns the value: every local is stored by then.
  REQUIRE_MESSAGE(session.addBreakpoint(mainIndex, main->instructions.size() - 1, error), error);
  primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
  REQUIRE_MESSAGE(session.continueExecution(reason, error), error);
  REQUIRE(reason == primec::VmDebugStopReason::Breakpoint);
  primec::VmStateSnapshot snapshot;
  REQUIRE_MESSAGE(primec::collectVmStateSnapshot(session, compiled.module, snapshot, error), error);
  REQUIRE(snapshot.tasks.size() == 1);
  REQUIRE(snapshot.tasks[0].frames.size() == 1);
  const std::vector<primec::VmStateValue> &locals = snapshot.tasks[0].frames[0].locals;
  const primec::VmStateValue *a = findStateLocal(locals, "a");
  const primec::VmStateValue *seg = findStateLocal(locals, "seg");
  const primec::VmStateValue *b = findStateLocal(locals, "b");
  REQUIRE(a != nullptr);
  REQUIRE(seg != nullptr);
  REQUIRE(b != nullptr);
  CHECK(a->value == "5");
  CHECK(b->value == "3");
  REQUIRE(seg->fields.size() == 2);
  CHECK(seg->fields[0].name == "start");
  REQUIRE(seg->fields[0].fields.size() == 2);
  CHECK(seg->fields[0].fields[0].name == "x");
  CHECK(seg->fields[0].fields[0].value == "3");
  CHECK(seg->fields[0].fields[1].name == "on");
  CHECK(seg->fields[0].fields[1].typeName == "bool");
  CHECK(seg->fields[0].fields[1].value == "true");
  CHECK(seg->fields[1].name == "length");
  CHECK(seg->fields[1].value == "2.5");
  // The slots of the block are not listed again as unnamed locals: the block is a header, a nested header and
  // three scalar slots.
  for (const primec::VmStateValue &local : locals) {
    const bool insideBlock = local.slot > seg->slot && local.slot < seg->slot + 5;
    CHECK_MESSAGE(!insideBlock, local.name);
  }
}

TEST_CASE("the address slot of a struct local is marked hidden and not listed as a slot") {
  const LocalNamesCompile compiled = compileLocalNames(true);
  REQUIRE_MESSAGE(compiled.ok, compiled.error);
  const primec::IrFunction *main = findIrFunction(compiled.module, "/main");
  REQUIRE(main != nullptr);
  const primec::IrLocalDebugSlot *address = nullptr;
  for (const primec::IrLocalDebugSlot &slot : main->localDebugSlots) {
    if (primec::inlinedBodySlotCount(slot) == 1 && slot.typeName.find("address of seg") != std::string::npos) {
      address = &slot;
    }
  }
  REQUIRE(address != nullptr);
  const size_t mainIndex = static_cast<size_t>(main - compiled.module.functions.data());
  primec::VmDebugSession session;
  std::string error;
  REQUIRE_MESSAGE(session.start(compiled.module, error, std::vector<std::string_view>{"prog"}), error);
  REQUIRE_MESSAGE(session.addBreakpoint(mainIndex, main->instructions.size() - 1, error), error);
  primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
  REQUIRE_MESSAGE(session.continueExecution(reason, error), error);
  primec::VmStateSnapshot snapshot;
  REQUIRE_MESSAGE(primec::collectVmStateSnapshot(session, compiled.module, snapshot, error), error);
  for (const primec::VmStateValue &local : snapshot.tasks[0].frames[0].locals) {
    CHECK_MESSAGE(local.slot != address->slotIndex, local.name);
  }
}

TEST_CASE("a compile that is not for a debugger has no local names") {
  const LocalNamesCompile compiled = compileLocalNames(false);
  REQUIRE_MESSAGE(compiled.ok, compiled.error);
  for (const primec::IrFunction &function : compiled.module.functions) {
    CHECK_MESSAGE(function.localDebugSlots.empty(), function.name);
  }
}

namespace {

// `bump` is not recursive, so a debugger compile inlines it into `main`: its parameter and its local are slots of the
// frame of `main` that the lowerer marks as the body's.
const char *InlinedBodySource = R"(
[return<i32>]
bump([i32] amount) {
  [i32] hidden_total{plus(amount, 1i32)}
  return(hidden_total)
}

[return<i32>]
main() {
  [i32] a{5i32}
  [i32] b{bump(a)}
  return(plus(a, b))
}
)";

LocalNamesCompile compileInlinedBody(bool forDebugger) {
  LocalNamesCompile out;
  PreparedCompilePipelineIrForTesting prepared;
  out.ok = prepareIrThroughCompilePipeline(
      InlinedBodySource, "/main", "vm", prepared, out.error, nullptr, forDebugger);
  out.module = std::move(prepared.ir);
  return out;
}

} // namespace

TEST_CASE("a debugger compile marks the slots of an inlined body and names none of its locals") {
  const LocalNamesCompile compiled = compileInlinedBody(true);
  REQUIRE_MESSAGE(compiled.ok, compiled.error);
  const primec::IrFunction *main = findIrFunction(compiled.module, "/main");
  REQUIRE(main != nullptr);
  CHECK(findDebugSlot(*main, "a") != nullptr);
  CHECK(findDebugSlot(*main, "b") != nullptr);
  CHECK(findDebugSlot(*main, "hidden_total") == nullptr);
  CHECK(findDebugSlot(*main, "amount") == nullptr);
  // The parameter is named with the callee as prefix, in its declared type.
  const primec::IrLocalDebugSlot *amount = findDebugSlot(*main, "bump.amount");
  REQUIRE(amount != nullptr);
  CHECK(amount->typeName == "i32");
  uint32_t marked = 0;
  for (const primec::IrLocalDebugSlot &slot : main->localDebugSlots) {
    if (primec::inlinedBodySlotCount(slot) > 0) {
      CHECK(slot.typeName.find(":/bump") != std::string::npos);
      marked += primec::inlinedBodySlotCount(slot);
    }
  }
  CHECK(marked >= 2);
}

TEST_CASE("the snapshot of a frame lists the locals of the caller and none of an inlined body") {
  const LocalNamesCompile compiled = compileInlinedBody(true);
  REQUIRE_MESSAGE(compiled.ok, compiled.error);
  const primec::IrFunction *main = findIrFunction(compiled.module, "/main");
  REQUIRE(main != nullptr);
  const size_t mainIndex = static_cast<size_t>(main - compiled.module.functions.data());
  primec::VmDebugSession session;
  std::string error;
  REQUIRE_MESSAGE(session.start(compiled.module, error, std::vector<std::string_view>{"prog"}),
                  error);
  REQUIRE_MESSAGE(session.addBreakpoint(mainIndex, main->instructions.size() - 1, error), error);
  primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
  REQUIRE_MESSAGE(session.continueExecution(reason, error), error);
  REQUIRE(reason == primec::VmDebugStopReason::Breakpoint);
  primec::VmStateSnapshot snapshot;
  REQUIRE_MESSAGE(primec::collectVmStateSnapshot(session, compiled.module, snapshot, error), error);
  REQUIRE(snapshot.tasks.size() == 1);
  REQUIRE(snapshot.tasks[0].frames.size() == 1);
  const std::vector<primec::VmStateValue> &locals = snapshot.tasks[0].frames[0].locals;
  const primec::VmStateValue *a = findStateLocal(locals, "a");
  const primec::VmStateValue *b = findStateLocal(locals, "b");
  REQUIRE(a != nullptr);
  REQUIRE(b != nullptr);
  CHECK(a->value == "5");
  CHECK(b->value == "6");
  // Both named locals and the named parameter of `bump`, and no unnamed slot or local of `bump` between them.
  CHECK(locals.size() == 3);
  CHECK(findStateLocal(locals, "hidden_total") == nullptr);
  const primec::VmStateValue *amount = findStateLocal(locals, "bump.amount");
  REQUIRE(amount != nullptr);
  CHECK(amount->typeName == "i32");
  CHECK(amount->value == "5");
}

TEST_CASE("a named slot of the caller is listed inside the range of an inlined body") {
  using primec::IrOpcode;
  primec::IrModule module;
  primec::IrFunction main;
  main.name = "/main";
  main.instructions = {{IrOpcode::PushI32, 7, 1},
                       {IrOpcode::StoreLocal, 1, 2},
                       {IrOpcode::PushI32, 9, 3},
                       {IrOpcode::StoreLocal, 2, 4},
                       {IrOpcode::PushI32, 0, 5},
                       {IrOpcode::ReturnI32, 0, 6}};
  main.localDebugSlots = {{0, "", primec::inlinedBodySlotType(3, "/std/helper")},
                          {1, "kept", "i32"}};
  module.functions.push_back(std::move(main));
  module.entryIndex = 0;
  primec::VmDebugSession session;
  std::string error;
  REQUIRE_MESSAGE(session.start(module, error, std::vector<std::string_view>{"prog"}), error);
  REQUIRE_MESSAGE(session.addBreakpoint(0, 5, error), error);
  primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
  REQUIRE_MESSAGE(session.continueExecution(reason, error), error);
  primec::VmStateSnapshot snapshot;
  REQUIRE_MESSAGE(primec::collectVmStateSnapshot(session, module, snapshot, error), error);
  const std::vector<primec::VmStateValue> &locals = snapshot.tasks[0].frames[0].locals;
  REQUIRE(locals.size() == 1);
  CHECK(locals[0].name == "kept");
  CHECK(locals[0].value == "7");
}
