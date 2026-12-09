#pragma once

namespace {

// A loop whose body is line 24 (four instructions, ip 2..5), then a test on line 25 and a return on line 26.
primec::IrModule sourceBreakpointLoopModule() {
  primec::IrModule module;
  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.localDebugSlots.push_back({0u, "counter", "i32"});
  mainFn.instructions.push_back({primec::IrOpcode::PushI32, 2, 301});
  mainFn.instructions.push_back({primec::IrOpcode::StoreLocal, 0, 302});
  mainFn.instructions.push_back({primec::IrOpcode::LoadLocal, 0, 311});
  mainFn.instructions.push_back({primec::IrOpcode::PushI32, 1, 312});
  mainFn.instructions.push_back({primec::IrOpcode::SubI32, 0, 313});
  mainFn.instructions.push_back({primec::IrOpcode::StoreLocal, 0, 314});
  mainFn.instructions.push_back({primec::IrOpcode::LoadLocal, 0, 321});
  mainFn.instructions.push_back({primec::IrOpcode::JumpIfZero, 9, 322});
  mainFn.instructions.push_back({primec::IrOpcode::Jump, 2, 323});
  mainFn.instructions.push_back({primec::IrOpcode::PushI32, 0, 331});
  mainFn.instructions.push_back({primec::IrOpcode::ReturnI32, 0, 332});
  module.functions.push_back(std::move(mainFn));
  module.entryIndex = 0;
  const auto add = [&](uint32_t debugId, uint32_t line) {
    module.instructionSourceMap.push_back(
        {debugId, line, 3u, primec::IrSourceMapProvenance::CanonicalAst, ""});
  };
  add(301u, 20u);
  add(302u, 20u);
  add(311u, 24u);
  add(312u, 24u);
  add(313u, 24u);
  add(314u, 24u);
  add(321u, 25u);
  add(322u, 25u);
  add(323u, 25u);
  add(331u, 26u);
  add(332u, 26u);
  return module;
}

// The instruction pointers at which `continue` stops, up to the exit.
std::vector<size_t> sourceBreakpointStops(primec::VmDebugAdapter &adapter, std::string &error) {
  std::vector<size_t> stops;
  for (int guard = 0; guard < 20; ++guard) {
    primec::VmDebugAdapterStopEvent stopEvent;
    if (!adapter.continueExecution(stopEvent, error)) {
      return stops;
    }
    if (stopEvent.reason != primec::VmDebugStopReason::Breakpoint) {
      return stops;
    }
    std::vector<primec::VmDebugAdapterStackFrame> frames;
    if (!adapter.stackTrace(1, frames, error) || frames.empty()) {
      return stops;
    }
    stops.push_back(static_cast<size_t>(frames.front().line));
  }
  return stops;
}

} // namespace

TEST_CASE("vm debug adapter stops once per arrival at a line breakpoint") {
  const primec::IrModule module = sourceBreakpointLoopModule();
  primec::VmDebugAdapter adapter;
  std::string error;
  REQUIRE(adapter.launch(module, error));
  std::vector<primec::VmDebugAdapterBreakpointResult> results;
  REQUIRE(adapter.setSourceBreakpoints({{24u, 3u, ""}}, results, error));
  REQUIRE(results.size() == 1);
  CHECK(results.front().verified);
  CHECK(results.front().resolvedCount == 4);
  // Two iterations reach line 24 twice; each arrival is one stop, not one per instruction of the line.
  CHECK(sourceBreakpointStops(adapter, error) == std::vector<size_t>{24u, 24u});
}

TEST_CASE("vm debug adapter still stops at other lines after a line breakpoint stop") {
  const primec::IrModule module = sourceBreakpointLoopModule();
  primec::VmDebugAdapter adapter;
  std::string error;
  REQUIRE(adapter.launch(module, error));
  std::vector<primec::VmDebugAdapterBreakpointResult> results;
  REQUIRE(
      adapter.setSourceBreakpoints({{24u, 3u, ""}, {25u, 3u, ""}, {26u, 3u, ""}}, results, error));
  CHECK(sourceBreakpointStops(adapter, error) == std::vector<size_t>{24u, 25u, 24u, 25u, 26u});
}

TEST_CASE("vm debug adapter keeps the line breakpoints of each source") {
  primec::IrModule module;
  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions.push_back({primec::IrOpcode::PushI32, 1, 401});
  mainFn.instructions.push_back({primec::IrOpcode::PushI32, 2, 402});
  mainFn.instructions.push_back({primec::IrOpcode::AddI32, 0, 403});
  mainFn.instructions.push_back({primec::IrOpcode::ReturnI32, 0, 404});
  module.functions.push_back(std::move(mainFn));
  module.entryIndex = 0;
  module.instructionSourceMap.push_back(
      {401u, 5u, 1u, primec::IrSourceMapProvenance::CanonicalAst, "/p/a.prime"});
  module.instructionSourceMap.push_back(
      {402u, 9u, 1u, primec::IrSourceMapProvenance::CanonicalAst, "/p/b.prime"});
  module.instructionSourceMap.push_back(
      {403u, 10u, 1u, primec::IrSourceMapProvenance::CanonicalAst, "/p/a.prime"});
  module.instructionSourceMap.push_back(
      {404u, 11u, 1u, primec::IrSourceMapProvenance::CanonicalAst, "/p/a.prime"});

  std::string error;
  std::vector<primec::VmDebugAdapterBreakpointResult> results;
  {
    primec::VmDebugAdapter adapter;
    REQUIRE(adapter.launch(module, error));
    REQUIRE(adapter.setSourceBreakpoints({{5u, 1u, "/p/a.prime"}}, results, error));
    REQUIRE(adapter.setSourceBreakpoints({{9u, 1u, "/p/b.prime"}}, results, error));
    // Both sources stop.
    CHECK(sourceBreakpointStops(adapter, error) == std::vector<size_t>{5u, 9u});
  }
  {
    primec::VmDebugAdapter adapter;
    REQUIRE(adapter.launch(module, error));
    REQUIRE(adapter.setSourceBreakpoints({{5u, 1u, "/p/a.prime"}}, results, error));
    REQUIRE(adapter.setSourceBreakpoints({{9u, 1u, "/p/b.prime"}}, results, error));
    // No lines for a.prime removes only a.prime's breakpoints.
    REQUIRE(adapter.setSourceBreakpoints({}, results, error, "/p/a.prime"));
    CHECK(sourceBreakpointStops(adapter, error) == std::vector<size_t>{9u});
  }
}

TEST_CASE(
    "vm debug adapter replaces the breakpoints of one source and keeps instruction breakpoints") {
  primec::IrModule module = sourceBreakpointLoopModule();
  primec::VmDebugAdapter adapter;
  std::string error;
  REQUIRE(adapter.launch(module, error));
  std::vector<primec::VmDebugAdapterBreakpointResult> results;
  REQUIRE(adapter.setInstructionBreakpoints({{0u, 9u}}, error));
  REQUIRE(adapter.setSourceBreakpoints({{24u, 3u, ""}}, results, error));
  // A second request for the same source replaces its first.
  REQUIRE(adapter.setSourceBreakpoints({{25u, 3u, ""}}, results, error));
  CHECK(sourceBreakpointStops(adapter, error) == std::vector<size_t>{25u, 25u, 26u});
}
