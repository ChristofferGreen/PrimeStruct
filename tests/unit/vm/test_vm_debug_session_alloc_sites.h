#pragma once

// The allocation table of a debug session (VmAllocationTable.h) and the `created_by` member of each heap block in the
// state snapshot: the function, instruction, source line, task and allocation number of the opcode that made the
// block. Hand-built IR with a source map, so the lines are known.

#include "test_vm_debug_session_snapshot.h"
#include "test_vm_debug_session_tasks.h"

namespace {

// main allocates `a` (2 slots, line 4) and `b` (1 slot, line 5), leaks a block of 4 slots (line 8), allocates and frees a
// block of 3 slots (line 9), then grows `b` to 6 slots with HeapRealloc (line 10), which moves it. It stops at ip 16,
// before the return.
primec::IrModule allocSitesModule() {
  using primec::IrOpcode;
  primec::IrModule module;
  primec::IrFunction main = snapshotFunction("/main",
                                             {{IrOpcode::PushI32, 2},
                                              {IrOpcode::HeapAlloc, 0, 11},
                                              {IrOpcode::StoreLocal, 0},
                                              {IrOpcode::PushI32, 1},
                                              {IrOpcode::HeapAlloc, 0, 12},
                                              {IrOpcode::StoreLocal, 1},
                                              {IrOpcode::PushI32, 4},
                                              {IrOpcode::HeapAlloc, 0, 13},
                                              {IrOpcode::Pop, 0},
                                              {IrOpcode::PushI32, 3},
                                              {IrOpcode::HeapAlloc, 0, 14},
                                              {IrOpcode::HeapFree, 0},
                                              {IrOpcode::LoadLocal, 1},
                                              {IrOpcode::PushI32, 6},
                                              {IrOpcode::HeapRealloc, 0, 15},
                                              {IrOpcode::StoreLocal, 1},
                                              {IrOpcode::PushI32, 0},
                                              {IrOpcode::ReturnI32, 0}});
  main.localDebugSlots = {{0, "a", "Pointer<i32>"}, {1, "b", "Pointer<i32>"}};
  module.functions.push_back(std::move(main));
  module.entryIndex = 0;
  const char *unit = "alloc.prime";
  module.instructionSourceMap.push_back({11u, 4u, 3u, primec::IrSourceMapProvenance::CanonicalAst, unit});
  module.instructionSourceMap.push_back({12u, 5u, 3u, primec::IrSourceMapProvenance::CanonicalAst, unit});
  module.instructionSourceMap.push_back({13u, 8u, 3u, primec::IrSourceMapProvenance::CanonicalAst, unit});
  module.instructionSourceMap.push_back({14u, 9u, 3u, primec::IrSourceMapProvenance::CanonicalAst, unit});
  module.instructionSourceMap.push_back({15u, 10u, 3u, primec::IrSourceMapProvenance::CanonicalAst, unit});
  return module;
}

primec::VmStateSnapshot allocSitesSnapshot(const primec::IrModule &module, size_t functionIndex, size_t ip) {
  primec::VmDebugSession session;
  std::string error;
  REQUIRE_MESSAGE(session.start(module, error, std::vector<std::string_view>{"prog"}), error);
  REQUIRE_MESSAGE(session.addBreakpoint(functionIndex, ip, error), error);
  primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
  REQUIRE_MESSAGE(session.continueExecution(reason, error), error);
  REQUIRE(reason == primec::VmDebugStopReason::Breakpoint);
  primec::VmStateSnapshot snapshot;
  REQUIRE_MESSAGE(primec::collectVmStateSnapshot(session, module, snapshot, error), error);
  return snapshot;
}

} // namespace

TEST_CASE("vm state snapshot says where a leaked block was allocated") {
  const primec::VmStateSnapshot snapshot = allocSitesSnapshot(allocSitesModule(), 0, 16);
  // The freed block is gone; the others are `a`, `b` and the leak, in address order.
  REQUIRE(snapshot.owners.size() == 3);
  const primec::VmHeapBlockOwner *leak = nullptr;
  for (const primec::VmHeapBlockOwner &owner : snapshot.owners) {
    if (!owner.owned) {
      REQUIRE(leak == nullptr);
      leak = &owner;
    }
  }
  REQUIRE(leak != nullptr);
  CHECK(leak->createdBy.known);
  CHECK(leak->createdBy.function == "/main");
  CHECK(leak->createdBy.instructionPointer == 7);
  CHECK(leak->createdBy.line == 8);
  CHECK(leak->createdBy.column == 3);
  CHECK(leak->createdBy.task == 1);
  CHECK(leak->createdBy.sequence == 3);
}

TEST_CASE("vm state snapshot keeps the allocation site of a block HeapRealloc moved") {
  const primec::VmStateSnapshot snapshot = allocSitesSnapshot(allocSitesModule(), 0, 16);
  const primec::VmHeapBlockOwner *grown = nullptr;
  const primec::VmHeapBlockOwner *first = nullptr;
  for (const primec::VmHeapBlockOwner &owner : snapshot.owners) {
    if (owner.owned && owner.path == "b") {
      grown = &owner;
    }
    if (owner.owned && owner.path == "a") {
      first = &owner;
    }
  }
  REQUIRE(grown != nullptr);
  REQUIRE(first != nullptr);
  // `b` has the 6 slots of the realloc and the site of its first allocation (line 5, the second block made).
  CHECK(grown->elements == 6);
  CHECK(grown->createdBy.known);
  CHECK(grown->createdBy.instructionPointer == 4);
  CHECK(grown->createdBy.line == 5);
  CHECK(grown->createdBy.sequence == 2);
  CHECK(first->createdBy.line == 4);
  CHECK(first->createdBy.sequence == 1);
}

TEST_CASE("vm state snapshot golden lists created_by of each heap block") {
  const SnapshotStop stop = snapshotAtBreakpoint(allocSitesModule(), 0, 16);
  REQUIRE_MESSAGE(stop.ok, stop.error);
  CHECK(stop.json.find("\"created_by\":{\"function\":\"/main\",\"function_index\":0,"
                       "\"instruction_pointer\":7,\"line\":8,") != std::string::npos);
  checkSnapshotGolden(stop.json, "alloc_sites.snapshot.json");
}

TEST_CASE("vm state snapshot names the task that ran the allocating step") {
  using primec::IrOpcode;
  // main spawns /grab(20), which allocates 2 slots and drops the address, then allocates 3 slots itself and drops
  // that address too. It stops at its return, after the task has ended.
  primec::IrModule module;
  module.functions.push_back(debugTaskFunction("/main",
                                               0,
                                               {{IrOpcode::PushI32, 20},
                                                {IrOpcode::TaskSpawn, 1},
                                                {IrOpcode::StoreLocal, 0},
                                                {IrOpcode::PushI32, 3},
                                                {IrOpcode::HeapAlloc, 0},
                                                {IrOpcode::Pop, 0},
                                                {IrOpcode::LoadLocal, 0},
                                                {IrOpcode::TaskWait, 0},
                                                {IrOpcode::ReturnI32, 0}}));
  module.functions.push_back(debugTaskFunction("/grab",
                                               1,
                                               {{IrOpcode::StoreLocal, 0},
                                                {IrOpcode::PushI32, 2},
                                                {IrOpcode::HeapAlloc, 0},
                                                {IrOpcode::Pop, 0},
                                                {IrOpcode::LoadLocal, 0},
                                                {IrOpcode::ReturnI32, 0}}));
  module.entryIndex = 0;
  const primec::VmStateSnapshot snapshot = allocSitesSnapshot(module, 0, 8);
  REQUIRE(snapshot.owners.size() == 2);
  uint64_t mainBlocks = 0;
  uint64_t taskBlocks = 0;
  for (const primec::VmHeapBlockOwner &owner : snapshot.owners) {
    REQUIRE(owner.createdBy.known);
    if (owner.createdBy.function == "/main") {
      CHECK(owner.createdBy.task == 1);
      ++mainBlocks;
    } else {
      CHECK(owner.createdBy.function == "/grab");
      CHECK(owner.createdBy.task == 2);
      CHECK(owner.createdBy.instructionPointer == 2);
      ++taskBlocks;
    }
  }
  CHECK(mainBlocks == 1);
  CHECK(taskBlocks == 1);
}
