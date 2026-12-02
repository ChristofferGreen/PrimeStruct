#pragma once

// The typed state snapshot of a stop (docs/spec/vm-design.md, State snapshot): frames with locals by name and type,
// struct locals expanded into fields, the shared heap with its free runs, per task. The goldens are
// tests/fixtures/vm_snapshot/*.snapshot.json; run the shard with PRIMESTRUCT_UPDATE_SNAPSHOT_GOLDENS set to rewrite
// them and read the diff.

#include <cstdlib>
#include <sstream>

#include "primec/runtime/VmDebugDap.h"
#include "primec/runtime/VmStateSnapshot.h"

namespace {

std::string snapshotFixture(const std::string &name) {
  return std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/vm_snapshot/" + name;
}

std::string snapshotReadFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  while (!text.empty() && text.back() == '\n') {
    text.pop_back();
  }
  return text;
}

// Compares with the golden; with PRIMESTRUCT_UPDATE_SNAPSHOT_GOLDENS set it writes the golden instead.
void checkSnapshotGolden(const std::string &actual, const std::string &goldenName) {
  const std::string golden = snapshotFixture(goldenName);
  if (std::getenv("PRIMESTRUCT_UPDATE_SNAPSHOT_GOLDENS") != nullptr) {
    std::ofstream(golden, std::ios::binary) << actual << "\n";
    return;
  }
  CHECK_MESSAGE(actual == snapshotReadFile(golden),
                goldenName << " differs from the snapshot of the stop");
}

primec::IrFunction snapshotFunction(std::string name,
                                    std::vector<primec::IrInstruction> instructions) {
  primec::IrFunction function;
  function.name = std::move(name);
  function.instructions = std::move(instructions);
  return function;
}

// main builds a `Segment` (a `Point` and a length) the way the lowerer does: a block of a header slot, the nested
// header, two scalar slots and a scalar slot (slots 0 to 4), the slot that holds the block's address (5), then a
// `bool` (6). It stops after the stores, at ip 14.
primec::IrModule snapshotStructsModule() {
  using primec::IrOpcode;
  primec::IrModule module;
  primec::IrFunction main = snapshotFunction("/main",
                                             {{IrOpcode::PushI32, 4, 1},
                                              {IrOpcode::StoreLocal, 0, 2},
                                              {IrOpcode::PushI32, 2, 3},
                                              {IrOpcode::StoreLocal, 1, 4},
                                              {IrOpcode::PushI32, 3, 5},
                                              {IrOpcode::StoreLocal, 2, 6},
                                              {IrOpcode::PushI32, static_cast<uint64_t>(-4), 7},
                                              {IrOpcode::StoreLocal, 3, 8},
                                              {IrOpcode::PushF64, 0x4004000000000000ull, 9},
                                              {IrOpcode::StoreLocal, 4, 10},
                                              {IrOpcode::AddressOfLocal, 0, 11},
                                              {IrOpcode::StoreLocal, 5, 12},
                                              {IrOpcode::PushI32, 1, 13},
                                              {IrOpcode::StoreLocal, 6, 14},
                                              {IrOpcode::PushI32, 0, 15},
                                              {IrOpcode::ReturnI32, 0, 16}});
  main.localDebugSlots = {{0, "seg", "/Segment"},
                          {1, "seg.start", "/Point"},
                          {2, "seg.start.x", "i32"},
                          {3, "seg.start.y", "i32"},
                          {4, "seg.length", "f64"},
                          {6, "ready", "bool"}};
  module.functions.push_back(std::move(main));
  module.entryIndex = 0;
  module.instructionSourceMap.push_back(
      {15u, 7u, 3u, primec::IrSourceMapProvenance::CanonicalAst, "segment.prime"});
  return module;
}

// main allocates a vector buffer (4 slots), the two buffers of a map (3 and 2 slots) and a text of 5 bytes, then frees
// the map's first buffer so a free run lies between two live blocks. It stops at ip 14, before the return.
primec::IrModule snapshotHeapModule() {
  using primec::IrOpcode;
  primec::IrModule module;
  primec::IrFunction main = snapshotFunction("/main",
                                             {{IrOpcode::PushI32, 4},
                                              {IrOpcode::HeapAlloc, 0},
                                              {IrOpcode::StoreLocal, 0},
                                              {IrOpcode::PushI32, 3},
                                              {IrOpcode::HeapAlloc, 0},
                                              {IrOpcode::StoreLocal, 1},
                                              {IrOpcode::PushI32, 2},
                                              {IrOpcode::HeapAlloc, 0},
                                              {IrOpcode::StoreLocal, 2},
                                              {IrOpcode::PushI32, 5},
                                              {IrOpcode::HeapAllocBytes, 0},
                                              {IrOpcode::StoreLocal, 3},
                                              {IrOpcode::LoadLocal, 1},
                                              {IrOpcode::HeapFree, 0},
                                              {IrOpcode::PushI32, 0},
                                              {IrOpcode::ReturnI32, 0}});
  main.localDebugSlots = {{0, "numbers", "Pointer<i32>"},
                          {1, "map_keys", "Pointer<i32>"},
                          {2, "map_values", "Pointer<i32>"},
                          {3, "text", "Pointer<u8>"}};
  module.functions.push_back(std::move(main));
  module.entryIndex = 0;
  return module;
}

// The two-task module of the task tests with names on the locals.
primec::IrModule snapshotTasksModule() {
  primec::IrModule module = debugTwoTasksModule();
  module.functions[0].localDebugSlots = {{0, "first", "u64"}, {1, "second", "u64"}};
  module.functions[1].localDebugSlots = {{0, "x", "i32"}};
  return module;
}

struct SnapshotStop {
  bool ok = false;
  std::string json;
  std::string error;
};

SnapshotStop snapshotAtBreakpoint(const primec::IrModule &module, size_t functionIndex, size_t ip) {
  SnapshotStop stop;
  const CapturedVmIo captured = captureVmIo("state_snapshot", [&]() {
    primec::VmDebugSession session;
    if (!session.start(module, stop.error, std::vector<std::string_view>{"prog"}) ||
        !session.addBreakpoint(functionIndex, ip, stop.error)) {
      return;
    }
    primec::VmDebugStopReason reason = primec::VmDebugStopReason::Step;
    if (!session.continueExecution(reason, stop.error) ||
        reason != primec::VmDebugStopReason::Breakpoint) {
      stop.error += " (no breakpoint stop)";
      return;
    }
    primec::VmStateSnapshot snapshot;
    stop.ok = primec::collectVmStateSnapshot(session, module, snapshot, stop.error);
    stop.json = primec::encodeVmStateSnapshotJson(snapshot);
  });
  REQUIRE(captured.error.empty());
  return stop;
}

std::string dapFrame(const std::string &payload) {
  return "Content-Length: " + std::to_string(payload.size()) + "\r\n\r\n" + payload;
}

} // namespace

TEST_CASE("vm state snapshot expands struct locals on the stack") {
  const SnapshotStop stop = snapshotAtBreakpoint(snapshotStructsModule(), 0, 14);
  REQUIRE_MESSAGE(stop.ok, stop.error);
  checkSnapshotGolden(stop.json, "structs.snapshot.json");
}

TEST_CASE("vm state snapshot lists heap blocks and free runs in address order") {
  const SnapshotStop stop = snapshotAtBreakpoint(snapshotHeapModule(), 0, 14);
  REQUIRE_MESSAGE(stop.ok, stop.error);
  checkSnapshotGolden(stop.json, "heap.snapshot.json");
}

TEST_CASE("vm state snapshot gives each task its frames") {
  // The first stop at the task function's second instruction is in task 1, with main waiting at its spawn.
  const SnapshotStop stop = snapshotAtBreakpoint(snapshotTasksModule(), 1, 1);
  REQUIRE_MESSAGE(stop.ok, stop.error);
  checkSnapshotGolden(stop.json, "tasks.snapshot.json");
}

TEST_CASE("vm state snapshot is the same on every run of a program") {
  const SnapshotStop first = snapshotAtBreakpoint(snapshotHeapModule(), 0, 14);
  const SnapshotStop second = snapshotAtBreakpoint(snapshotHeapModule(), 0, 14);
  REQUIRE(first.ok);
  REQUIRE(second.ok);
  CHECK(first.json == second.json);
}

TEST_CASE("the DAP request primestruct/snapshot answers the snapshot of the stop") {
  const primec::IrModule module = snapshotHeapModule();
  std::stringstream input;
  input << dapFrame("{\"seq\":1,\"type\":\"request\",\"command\":\"initialize\"}");
  input << dapFrame("{\"seq\":7,\"type\":\"request\",\"command\":\"primestruct/snapshot\"}");
  input << dapFrame("{\"seq\":2,\"type\":\"request\",\"command\":\"launch\"}");
  input << dapFrame(
      "{\"seq\":3,\"type\":\"request\",\"command\":\"setInstructionBreakpoints\",\"arguments\":"
      "{\"breakpoints\":[{\"functionIndex\":0,\"instructionPointer\":14}]}}");
  input << dapFrame("{\"seq\":4,\"type\":\"request\",\"command\":\"continue\"}");
  input << dapFrame("{\"seq\":5,\"type\":\"request\",\"command\":\"primestruct/snapshot\"}");
  input << dapFrame("{\"seq\":6,\"type\":\"request\",\"command\":\"disconnect\"}");
  std::stringstream output;
  primec::VmDebugDapRunResult result;
  std::string error;
  REQUIRE(primec::runVmDebugDapSession(
      module, std::vector<std::string_view>{"prog"}, "heap.prime", input, output, result, error));
  const std::string text = output.str();
  // Before the launch there is no state to give.
  CHECK(text.find("\"request_seq\":7,\"success\":false,\"command\":\"primestruct/snapshot\"") !=
        std::string::npos);
  CHECK(text.find("\"supportsPrimeStructSnapshot\":true") != std::string::npos);
  CHECK(text.find("\"body\":" + snapshotReadFile(snapshotFixture("heap.snapshot.json"))) !=
        std::string::npos);
}
