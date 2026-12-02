#pragma once

// The owner and type of each live heap block in the state snapshot (VmHeapOwners.h): the typed walk from the locals
// of every frame through pointers, struct fields and vectors, with the retained size of each block and the blocks no
// path reaches under "No owner". Hand-built IR here; the compiled programs follow below.

#include "../ir_pipeline/test_ir_pipeline_helpers.h"
#include "test_vm_debug_session_snapshot.h"

namespace {

// main keeps a pointer to a block of two slots whose first slot holds a pointer to a block of three, and leaks a
// block of four slots (the address is popped). It stops at ip 13, before the return.
primec::IrModule snapshotOwnersModule() {
  using primec::IrOpcode;
  primec::IrModule module;
  primec::IrFunction main = snapshotFunction("/main",
                                             {{IrOpcode::PushI32, 2},
                                              {IrOpcode::HeapAlloc, 0},
                                              {IrOpcode::StoreLocal, 0},
                                              {IrOpcode::PushI32, 3},
                                              {IrOpcode::HeapAlloc, 0},
                                              {IrOpcode::StoreLocal, 1},
                                              {IrOpcode::LoadLocal, 0},
                                              {IrOpcode::LoadLocal, 1},
                                              {IrOpcode::StoreIndirect, 0},
                                              {IrOpcode::Pop, 0},
                                              {IrOpcode::PushI32, 4},
                                              {IrOpcode::HeapAlloc, 0},
                                              {IrOpcode::Pop, 0},
                                              {IrOpcode::PushI32, 0},
                                              {IrOpcode::ReturnI32, 0}});
  main.localDebugSlots = {{0, "chain", "Pointer<Pointer<i32>>"}};
  module.functions.push_back(std::move(main));
  module.entryIndex = 0;
  return module;
}

primec::VmStateSnapshot snapshotStructOf(const primec::IrModule &module, size_t ip) {
  primec::VmStateSnapshot snapshot;
  primec::VmDebugSession session;
  std::string error;
  REQUIRE_MESSAGE(session.start(module, error, std::vector<std::string_view>{"prog"}), error);
  REQUIRE_MESSAGE(session.addBreakpoint(0, ip, error), error);
  primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
  REQUIRE_MESSAGE(session.continueExecution(reason, error), error);
  REQUIRE(reason == primec::VmDebugStopReason::Breakpoint);
  REQUIRE_MESSAGE(primec::collectVmStateSnapshot(session, module, snapshot, error), error);
  return snapshot;
}

} // namespace

TEST_CASE(
    "vm state snapshot gives each block of a pointer chain its owner path and retained size") {
  const primec::VmStateSnapshot snapshot = snapshotStructOf(snapshotOwnersModule(), 13);
  REQUIRE(snapshot.heap.blocks.size() == 3);
  REQUIRE(snapshot.owners.size() == 3);
  // Blocks are in address order: the outer block, the inner one, the leak.
  CHECK(snapshot.owners[0].owned);
  CHECK(snapshot.owners[0].path == "chain");
  CHECK(snapshot.owners[0].typeName == "Pointer<i32>");
  CHECK(snapshot.owners[0].elements == 2);
  CHECK(snapshot.owners[0].retainedBytes == 32 + 48);
  CHECK(snapshot.owners[1].owned);
  CHECK(snapshot.owners[1].path == "chain[0]");
  CHECK(snapshot.owners[1].typeName == "i32");
  CHECK(snapshot.owners[1].elements == 3);
  CHECK(snapshot.owners[1].retainedBytes == 48);
  CHECK(!snapshot.owners[2].owned);
}

TEST_CASE("vm state snapshot lists a leaked block under no owner") {
  const SnapshotStop stop = snapshotAtBreakpoint(snapshotOwnersModule(), 0, 13);
  REQUIRE_MESSAGE(stop.ok, stop.error);
  CHECK(stop.json.find("\"no_owner\":{\"count\":1,\"size_bytes\":64,") != std::string::npos);
  checkSnapshotGolden(stop.json, "owners.snapshot.json");
}

TEST_CASE("vm state snapshot owns every block of the heap program") {
  const primec::VmStateSnapshot snapshot = snapshotStructOf(snapshotHeapModule(), 14);
  REQUIRE(snapshot.owners.size() == snapshot.heap.blocks.size());
  CHECK(snapshot.heap.blocks.size() == 3);
  for (const primec::VmHeapBlockOwner &owner : snapshot.owners) {
    CHECK(owner.owned);
    CHECK(!owner.typeName.empty());
  }
}

namespace {

// A builtin vector, a map and a struct with a vector field, stopped at the return: every heap block belongs to one
// of them.
const char *OwnersCollectionsSource = R"(import /std/collections/*

[struct]
Bag() {
  [vector<i32>] items{vector<i32>(7i32, 8i32)}
  [i32] tag{3i32}
}

[effects(heap_alloc), return<i32>]
main() {
  [vector<i32>] scores{vector<i32>(4i32, 8i32, 15i32)}
  [map<i32, i32>] pairs{/std/collections/map/map<i32, i32>(1i32, 10i32, 2i32, 20i32)}
  [Bag] bag{Bag{vector<i32>(5i32, 6i32), 9i32}}
  [i32] total{plus(scores[0i32], bag.tag)}
  return(total)
}
)";

// A vector of structs that each own a vector: the buffer of the outer vector holds the records of the inner ones.
const char *OwnersNestedSource = R"(import /std/collections/*

[struct]
Bag() {
  [i32] tag{3i32}
  [vector<i32>] items{vector<i32>(7i32, 8i32)}
}

[effects(heap_alloc), return<i32>]
main() {
  [vector<Bag> mut] bags{vector<Bag>()}
  bags.push(Bag{1i32, vector<i32>(5i32, 6i32)})
  bags.push(Bag{2i32, vector<i32>(9i32)})
  [i32] total{plus(bags[0i32].tag, 1i32)}
  return(total)
}
)";

// The snapshot of a debugger compile of `source` at the first instruction of the line with `return(total)`.
primec::VmStateSnapshot snapshotOfCompiledProgram(const char *source) {
  PreparedCompilePipelineIrForTesting prepared;
  std::string error;
  REQUIRE_MESSAGE(
      prepareIrThroughCompilePipeline(source, "/main", "vm", prepared, error, nullptr, true),
      error);
  uint32_t line = 1;
  const std::string text = source;
  const size_t at = text.find("return(total)");
  REQUIRE(at != std::string::npos);
  for (size_t i = 0; i < at; ++i) {
    line += text[i] == '\n' ? 1 : 0;
  }
  primec::VmDebugSession session;
  REQUIRE_MESSAGE(session.start(prepared.ir, error, std::vector<std::string_view>{"prog"}), error);
  size_t resolved = 0;
  REQUIRE_MESSAGE(session.addSourceBreakpoint(line, std::nullopt, resolved, error), error);
  REQUIRE(resolved >= 1);
  primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
  REQUIRE_MESSAGE(session.continueExecution(reason, error), error);
  REQUIRE(reason == primec::VmDebugStopReason::Breakpoint);
  primec::VmStateSnapshot snapshot;
  REQUIRE_MESSAGE(primec::collectVmStateSnapshot(session, prepared.ir, snapshot, error), error);
  return snapshot;
}

const primec::VmHeapBlockOwner *ownerWithPath(const primec::VmStateSnapshot &snapshot,
                                              const std::string &path) {
  for (const primec::VmHeapBlockOwner &owner : snapshot.owners) {
    if (owner.owned && owner.path == path) {
      return &owner;
    }
  }
  return nullptr;
}

} // namespace

TEST_CASE("vm state snapshot of a compiled program owns the blocks of a vector, a map and a struct "
          "field") {
  const primec::VmStateSnapshot snapshot = snapshotOfCompiledProgram(OwnersCollectionsSource);
  REQUIRE(snapshot.heap.blocks.size() == 4);
  for (const primec::VmHeapBlockOwner &owner : snapshot.owners) {
    CHECK_MESSAGE(owner.owned, "a block has no owner");
    CHECK(owner.typeName == "i32");
  }
  const primec::VmHeapBlockOwner *scores = ownerWithPath(snapshot, "scores");
  const primec::VmHeapBlockOwner *keys = ownerWithPath(snapshot, "pairs.keys");
  const primec::VmHeapBlockOwner *payloads = ownerWithPath(snapshot, "pairs.payloads");
  const primec::VmHeapBlockOwner *items = ownerWithPath(snapshot, "bag.items");
  REQUIRE(scores != nullptr);
  REQUIRE(keys != nullptr);
  REQUIRE(payloads != nullptr);
  REQUIRE(items != nullptr);
  CHECK(scores->function == "/main");
  CHECK(scores->task == 1);
  // The map's two buffers hold two elements each; a new vector starts with 1024 slots.
  CHECK(keys->elements == 2);
  CHECK(keys->retainedBytes == 32);
  CHECK(payloads->retainedBytes == 32);
  CHECK(scores->elements == 1024);
  CHECK(items->retainedBytes == 1024 * 16);
}

TEST_CASE("vm state snapshot of a compiled program owns blocks through the elements of a vector") {
  const primec::VmStateSnapshot snapshot = snapshotOfCompiledProgram(OwnersNestedSource);
  REQUIRE(snapshot.heap.blocks.size() == 3);
  const primec::VmHeapBlockOwner *bags = ownerWithPath(snapshot, "bags");
  const primec::VmHeapBlockOwner *first = ownerWithPath(snapshot, "bags[0].items");
  const primec::VmHeapBlockOwner *second = ownerWithPath(snapshot, "bags[1].items");
  REQUIRE(bags != nullptr);
  REQUIRE(first != nullptr);
  REQUIRE(second != nullptr);
  CHECK(bags->typeName == "Bag");
  CHECK(bags->elements == 2);
  CHECK(first->typeName == "i32");
  CHECK(second->typeName == "i32");
  // The outer buffer owns the two inner ones: its retained size is its own plus theirs.
  CHECK(bags->retainedBytes == 14 * 16 + first->retainedBytes + second->retainedBytes);
}
