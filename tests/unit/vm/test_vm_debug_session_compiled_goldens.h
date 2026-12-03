#pragma once

// Goldens of the state snapshot of compiled programs (tests/fixtures/vm_snapshot/compiled_*.snapshot.json): structs
// on the stack, a vector, a map and a struct with a vector field, and two tasks, each stopped at a fixed source line.
// Hand-built IR is in test_vm_debug_session_snapshot.h; here the lowerer lays out the frame, so the goldens show how a
// real compile maps onto the snapshot. Rewrite them with PRIMESTRUCT_UPDATE_SNAPSHOT_GOLDENS set and read the diff.

#include "../ir_pipeline/test_ir_pipeline_helpers.h"
#include "test_vm_debug_session_snapshot.h"

namespace {

// A struct with a nested struct and a `bool` field, a second struct with a `bool` and an `i64`, and scalars around
// them. No call, so nothing is inlined into the frame.
const char *CompiledStructsSource = R"([struct]
Point() {
  [i32] x{1i32}
  [bool] on{false}
}

[struct]
Segment() {
  [Point] start{Point{1i32, false}}
  [f64] length{1.0f64}
}

[struct]
Flags() {
  [bool] ready{false}
  [i64] count{0i64}
}

[return<i32>]
main() {
  [i32] first{5i32}
  [Segment] seg{Segment{Point{3i32, true}, 2.5f64}}
  [Flags] flags{Flags{true, 40i64}}
  [bool] done{true}
  [i32] total{plus(first, seg.start.x)}
  return(total)
}
)";

// A vector, a map and a struct with a vector field, with scalars around them.
const char *CompiledCollectionsSource = R"(import /std/collections/*

[struct]
Bag() {
  [vector<i32>] items{vector<i32>(7i32, 8i32)}
  [i32] tag{3i32}
}

[effects(heap_alloc), return<i32>]
main() {
  [i32] first{1i32}
  [vector<i32>] scores{vector<i32>(4i32, 8i32, 15i32)}
  [map<i32, i32>] pairs{/std/collections/map/map<i32, i32>(1i32, 10i32, 2i32, 20i32)}
  [Bag] bag{Bag{vector<i32>(5i32, 6i32), 9i32}}
  [i32] total{plus(scores[0i32], bag.tag)}
  return(total)
}
)";

// Two spawned tasks; the stop is inside `twice`.
const char *CompiledTasksSource = R"([effects(none), return<i64>]
twice([i64] value) {
  [i64] doubled{plus(value, value)}
  return(doubled)
}

[effects(task), return<int>]
main() {
  [Task<i64>] first{[spawn] twice(21i64)}
  [Task<i64>] second{[spawn] twice(4i64)}
  [i64] sum{plus(wait(first), wait(second))}
  return(0i32)
}
)";

// The snapshot JSON of a debugger compile of `source`, stopped at the first instruction of the line holding `marker`.
std::string compiledSnapshotJson(const char *source, const std::string &marker, const std::string &captureName) {
  PreparedCompilePipelineIrForTesting prepared;
  std::string error;
  REQUIRE_MESSAGE(prepareIrThroughCompilePipeline(source, "/main", "vm", prepared, error, nullptr, true), error);
  uint32_t line = 1;
  const std::string text = source;
  const size_t at = text.find(marker);
  REQUIRE(at != std::string::npos);
  for (size_t i = 0; i < at; ++i) {
    line += text[i] == '\n' ? 1 : 0;
  }
  std::string json;
  const CapturedVmIo captured = captureVmIo(captureName, [&]() {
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
    // The pipeline writes the source to a scratch file of a fresh name; the golden names it `program.prime`.
    for (primec::VmStateTask &task : snapshot.tasks) {
      for (primec::VmStateFrame &frame : task.frames) {
        frame.sourceUnit = frame.sourceUnit.empty() ? "" : "program.prime";
      }
    }
    json = primec::encodeVmStateSnapshotJson(snapshot);
  });
  REQUIRE(captured.error.empty());
  return json;
}

} // namespace

TEST_CASE("vm state snapshot golden of a compiled program with structs on the stack") {
  const std::string json = compiledSnapshotJson(CompiledStructsSource, "return(total)", "compiled_structs");
  checkSnapshotGolden(json, "compiled_structs.snapshot.json");
  // Each field of the nested struct has its own value, the `bool` among them, and the fields of a second struct
  // after it are not shifted.
  CHECK(json.find("\"name\":\"x\",\"type\":\"i32\",\"raw\":3,\"value\":\"3\"") != std::string::npos);
  CHECK(json.find("\"name\":\"on\",\"type\":\"bool\",\"raw\":1,\"value\":\"true\"") != std::string::npos);
  CHECK(json.find("\"name\":\"length\",\"type\":\"f64\",\"raw\":4612811918334230528,\"value\":\"2.5\"") !=
        std::string::npos);
  CHECK(json.find("\"name\":\"ready\",\"type\":\"bool\",\"raw\":1,\"value\":\"true\"") != std::string::npos);
  CHECK(json.find("\"name\":\"count\",\"type\":\"i64\",\"raw\":40,\"value\":\"40\"") != std::string::npos);
  CHECK(json.find("\"name\":\"total\",\"type\":\"i32\",\"raw\":8,\"value\":\"8\"") != std::string::npos);
}

TEST_CASE("vm state snapshot golden of a compiled program with a vector, a map and a struct field") {
  const std::string json =
      compiledSnapshotJson(CompiledCollectionsSource, "return(total)", "compiled_collections");
  checkSnapshotGolden(json, "compiled_collections.snapshot.json");
  // A vector local shows the fields of its record, a vector field of a struct the same, and a pointer field of the
  // map's vectors reads as an address.
  CHECK(json.find("\"name\":\"scores\",\"type\":\"vector<i32>\",\"fields\":[{\"slot\":2,\"name\":\"count\","
                  "\"type\":\"i32\",\"raw\":3,\"value\":\"3\"}") != std::string::npos);
  CHECK(json.find("\"name\":\"items\",\"type\":\"vector<i32>\",\"fields\":[{\"slot\":448,\"name\":\"count\"") !=
        std::string::npos);
  CHECK(json.find("\"name\":\"data\",\"type\":\"Pointer<uninitialized<i32>>\"") != std::string::npos);
  CHECK(json.find("\"name\":\"slot1\"") == std::string::npos);
  // The locals of the inlined stdlib bodies are not locals of `main`: its own five are listed in order, and none of
  // the names the map's helpers use appears.
  size_t at = 0;
  for (const char *name : {"first", "scores", "pairs", "bag", "total"}) {
    const size_t found = json.find(std::string("\"name\":\"") + name + "\"", at);
    CHECK_MESSAGE(found != std::string::npos, name);
    at = found == std::string::npos ? at : found;
  }
  for (const char *name : {"nextSlot", "grown", "dataPtr"}) {
    CHECK_MESSAGE(json.find(std::string("\"name\":\"") + name) == std::string::npos, name);
  }
}

TEST_CASE("vm state snapshot golden of a compiled program with two tasks") {
  const std::string json = compiledSnapshotJson(CompiledTasksSource, "return(doubled)", "compiled_tasks");
  checkSnapshotGolden(json, "compiled_tasks.snapshot.json");
  CHECK(json.find("\"stopped_task\":2") != std::string::npos);
  CHECK(json.find("\"name\":\"value\",\"type\":\"i64\",\"raw\":21,\"value\":\"21\"") != std::string::npos);
  CHECK(json.find("\"name\":\"doubled\",\"type\":\"i64\",\"raw\":42,\"value\":\"42\"") != std::string::npos);
}
