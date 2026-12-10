#include "primec/runtime/Vm.h"

#include "VmDebugTasks.h"

namespace primec {

bool VmDebugSession::step(VmDebugStopReason &stopReason, std::string &error) {
  if (state_ == VmDebugSessionState::Idle) {
    error = "debug session is not started";
    return false;
  }
  if (state_ != VmDebugSessionState::Paused) {
    error = "debug session is not paused";
    return false;
  }
  const VmDebugTransitionResult continueTransition = vmDebugApplyCommand(state_, VmDebugSessionCommand::Continue);
  if (!continueTransition.valid) {
    error = "debug session cannot step from current state";
    return false;
  }
  state_ = continueTransition.state;
  const StepOutcome outcome = stepInstruction(error);
  if (outcome == StepOutcome::Fault) {
    stopReason = VmDebugStopReason::Fault;
    const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
    if (stopTransition.valid) {
      state_ = stopTransition.state;
    }
    lastStopWasBreakpoint_ = false;
    return false;
  }
  if (outcome == StepOutcome::Exit) {
    stopReason = VmDebugStopReason::Exit;
    const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
    if (stopTransition.valid) {
      state_ = stopTransition.state;
    }
    lastStopWasBreakpoint_ = false;
    return true;
  }
  stopReason = VmDebugStopReason::Step;
  const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
  if (!stopTransition.valid) {
    error = "debug session failed to enter paused state after step";
    return false;
  }
  state_ = stopTransition.state;
  lastStopWasBreakpoint_ = false;
  return true;
}

bool VmDebugSession::continueExecution(VmDebugStopReason &stopReason, std::string &error) {
  if (state_ == VmDebugSessionState::Idle) {
    error = "debug session is not started";
    return false;
  }
  if (state_ != VmDebugSessionState::Paused) {
    error = "debug session is not paused";
    return false;
  }
  const VmDebugTransitionResult continueTransition = vmDebugApplyCommand(state_, VmDebugSessionCommand::Continue);
  if (!continueTransition.valid) {
    error = "debug session cannot continue from current state";
    return false;
  }
  state_ = continueTransition.state;
  if (pauseRequested_) {
    pauseRequested_ = false;
    stopReason = VmDebugStopReason::Pause;
    const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
    if (!stopTransition.valid) {
      error = "debug session failed to pause";
      return false;
    }
    state_ = stopTransition.state;
    lastStopWasBreakpoint_ = false;
    lineSkip_.reset();
    return true;
  }
  bool skipCurrentBreakpoint = lastStopWasBreakpoint_;
  lastStopWasBreakpoint_ = false;
  while (true) {
    if (!currentFrames().empty()) {
      const Frame &frame = currentFrames().back();
      const std::pair<size_t, size_t> key{frame.functionIndex, frame.ip};
      const bool onSkippedLine =
          lineSkip_.has_value() &&
          instructionOnSkippedLine(*lineSkip_, frame.functionIndex, frame.ip);
      const auto breakpointIt = skipCurrentBreakpoint ? breakpoints_.end() : breakpoints_.find(key);
      if (breakpointIt != breakpoints_.end() && !onSkippedLine) {
        lineSkip_.reset();
        if (breakpointIt->second.line != 0) {
          lineSkip_ = LineSkip{currentThreadId(),
                               frame.functionIndex,
                               currentFrames().size(),
                               breakpointIt->second.lineSource,
                               breakpointIt->second.line};
        }
        stopReason = VmDebugStopReason::Breakpoint;
        const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
        if (!stopTransition.valid) {
          error = "debug session failed to pause at breakpoint";
          return false;
        }
        state_ = stopTransition.state;
        lastStopWasBreakpoint_ = true;
        return true;
      }
    }
    skipCurrentBreakpoint = false;
    const StepOutcome outcome = stepInstruction(error);
    if (outcome == StepOutcome::Fault) {
      stopReason = VmDebugStopReason::Fault;
      const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
      if (stopTransition.valid) {
        state_ = stopTransition.state;
      }
      lastStopWasBreakpoint_ = false;
      return false;
    }
    if (outcome == StepOutcome::Exit) {
      stopReason = VmDebugStopReason::Exit;
      const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
      if (!stopTransition.valid) {
        error = "debug session failed to exit";
        return false;
      }
      state_ = stopTransition.state;
      lastStopWasBreakpoint_ = false;
      return true;
    }
    if (pauseRequested_) {
      pauseRequested_ = false;
      stopReason = VmDebugStopReason::Pause;
      const VmDebugTransitionResult stopTransition = vmDebugApplyStopReason(state_, stopReason);
      if (!stopTransition.valid) {
        error = "debug session failed to pause";
        return false;
      }
      state_ = stopTransition.state;
      lastStopWasBreakpoint_ = false;
      return true;
    }
  }
}

bool VmDebugSession::addBreakpoint(size_t functionIndex, size_t instructionPointer, std::string &error) {
  if (!module_) {
    error = "debug session is not started";
    return false;
  }
  if (functionIndex >= module_->functions.size()) {
    error = "invalid breakpoint function index";
    return false;
  }
  const IrFunction &function = module_->functions[functionIndex];
  if (instructionPointer >= function.instructions.size()) {
    error = "invalid breakpoint instruction pointer";
    return false;
  }
  breakpoints_[{functionIndex, instructionPointer}] = BreakpointOrigin{};
  return true;
}

bool VmDebugSession::addSourceBreakpoint(uint32_t line,
                                         std::optional<uint32_t> column,
                                         size_t &resolvedCount,
                                         std::string &error,
                                         std::optional<std::string_view> sourceUnit) {
  if (!module_) {
    error = "debug session is not started";
    return false;
  }
  std::vector<VmResolvedSourceBreakpoint> resolved;
  if (!resolveSourceBreakpoints(*module_, line, column, resolved, error, sourceUnit)) {
    return false;
  }
  const std::string requestedSource =
      sourceUnit.has_value() ? std::string(*sourceUnit) : std::string();
  for (const auto &breakpoint : resolved) {
    breakpoints_[{breakpoint.functionIndex, breakpoint.instructionPointer}] =
        BreakpointOrigin{false, requestedSource, breakpoint.sourceUnit, breakpoint.line};
  }
  resolvedCount = resolved.size();
  return true;
}

bool VmDebugSession::removeBreakpoint(size_t functionIndex, size_t instructionPointer, std::string &error) {
  if (!module_) {
    error = "debug session is not started";
    return false;
  }
  const std::pair<size_t, size_t> key{functionIndex, instructionPointer};
  if (breakpoints_.erase(key) == 0) {
    error = "breakpoint not found";
    return false;
  }
  return true;
}

void VmDebugSession::clearBreakpoints() {
  breakpoints_.clear();
  lineSkip_.reset();
  lastStopWasBreakpoint_ = false;
}

void VmDebugSession::clearInstructionBreakpoints() {
  std::erase_if(breakpoints_, [](const auto &entry) { return entry.second.atInstruction; });
}

void VmDebugSession::clearSourceBreakpoints(std::string_view sourceUnit) {
  std::erase_if(breakpoints_, [&](const auto &entry) {
    return !entry.second.atInstruction && entry.second.requestedSource == sourceUnit;
  });
}

bool VmDebugSession::instructionOnSkippedLine(const LineSkip &skip,
                                              size_t functionIndex,
                                              size_t instructionPointer) {
  if (currentThreadId() != skip.threadId) {
    return false;
  }
  const size_t depth = currentFrames().size();
  if (depth > skip.depth) {
    return false;
  }
  if (depth == skip.depth && functionIndex == skip.functionIndex) {
    const IrFunction &function = module_->functions[functionIndex];
    const uint32_t debugId = instructionPointer < function.instructions.size()
                                 ? function.instructions[instructionPointer].debugId
                                 : 0;
    if (debugId == 0) {
      return true;
    }
    if (!lineByDebugIdBuilt_) {
      for (const auto &entry : module_->instructionSourceMap) {
        if (entry.provenance == IrSourceMapProvenance::CanonicalAst) {
          lineByDebugId_.emplace(entry.debugId, std::make_pair(entry.sourceUnit, entry.line));
        }
      }
      lineByDebugIdBuilt_ = true;
    }
    const auto lineIt = lineByDebugId_.find(debugId);
    if (lineIt == lineByDebugId_.end() ||
        (lineIt->second.first == skip.lineSource && lineIt->second.second == skip.line)) {
      return true;
    }
  }
  lineSkip_.reset();
  return false;
}

void VmDebugSession::setHooks(const VmDebugHooks &hooks) {
  hooks_ = hooks;
}

void VmDebugSession::clearHooks() {
  hooks_ = {};
}

bool VmDebugSession::pause(std::string &error) {
  if (state_ == VmDebugSessionState::Idle) {
    error = "debug session is not started";
    return false;
  }
  if (state_ == VmDebugSessionState::Faulted || state_ == VmDebugSessionState::Exited) {
    error = "debug session cannot pause after termination";
    return false;
  }
  pauseRequested_ = true;
  return true;
}

VmDebugSnapshot VmDebugSession::snapshot() const {
  VmDebugSnapshot out;
  out.state = state_;
  const std::vector<Frame> &frames = currentFrames();
  out.callDepth = frames.size();
  out.operandStackSize = currentStack().size();
  out.result = result_;
  if (!frames.empty()) {
    out.functionIndex = frames.back().functionIndex;
    out.instructionPointer = frames.back().ip;
  }
  return out;
}

namespace {

VmDebugSnapshotPayload payloadOf(const std::vector<vm_detail::VmKernelFrame> &frames,
                                 const std::vector<uint64_t> &stack) {
  VmDebugSnapshotPayload out;
  out.operandStack = stack;
  out.callStack.reserve(frames.size());
  out.frameLocals.reserve(frames.size());
  for (const vm_detail::VmKernelFrame &frame : frames) {
    out.callStack.push_back({frame.functionIndex, frame.ip});
    out.frameLocals.push_back(frame.locals);
  }
  if (!frames.empty()) {
    const vm_detail::VmKernelFrame &frame = frames.back();
    out.instructionPointer = frame.ip;
    out.currentFrameLocals = frame.locals;
  }
  return out;
}

} // namespace

VmDebugSnapshotPayload VmDebugSession::snapshotPayload() const {
  return payloadOf(currentFrames(), currentStack());
}

uint64_t VmDebugSession::currentThreadId() const {
  return tasks_ ? tasks_->scheduler.currentView().number + 1 : 1;
}

std::vector<VmDebugThread> VmDebugSession::threads() const {
  std::vector<VmDebugThread> out;
  if (!tasks_) {
    out.push_back({1, "main"});
    return out;
  }
  std::vector<vm_detail::VmSteppedTaskView> live;
  tasks_->scheduler.listLive(live);
  for (const vm_detail::VmSteppedTaskView &task : live) {
    VmDebugThread thread;
    thread.id = task.number + 1;
    if (task.number == 0) {
      thread.name = "main";
    } else {
      thread.name = "task " + std::to_string(task.number);
      if (!task.frames->empty() && task.frames->front().function != nullptr) {
        thread.name += ": " + task.frames->front().function->name;
      }
    }
    out.push_back(std::move(thread));
  }
  return out;
}

bool VmDebugSession::threadSnapshotPayload(uint64_t threadId, VmDebugSnapshotPayload &out) const {
  if (!tasks_) {
    if (threadId != 1) {
      return false;
    }
    out = snapshotPayload();
    return true;
  }
  std::vector<vm_detail::VmSteppedTaskView> live;
  tasks_->scheduler.listLive(live);
  for (const vm_detail::VmSteppedTaskView &task : live) {
    if (task.number + 1 == threadId) {
      out = payloadOf(*task.frames, *task.stack);
      return true;
    }
  }
  return false;
}

VmHeapDescription VmDebugSession::describeHeap() const {
  VmHeapDescription out;
  std::vector<std::pair<uint64_t, uint64_t>> raw;
  const auto append = [&](std::vector<VmHeapBlock> &into, bool bytes) {
    for (const auto &entry : raw) {
      into.push_back({entry.first, entry.second, bytes});
    }
    raw.clear();
  };
  heap_.liveSlotBlocks(raw);
  append(out.blocks, false);
  heap_.liveByteBlocks(raw);
  append(out.blocks, true);
  heap_.freeSlotRuns(raw);
  append(out.freeRuns, false);
  heap_.freeByteRuns(raw);
  append(out.freeRuns, true);
  return out;
}

bool VmDebugSession::readHeapSlot(uint64_t address, uint64_t &value) const {
  // `slotAt` only reads the tables; it is not const because the generic heap shares it with the writers.
  const uint64_t *slot = const_cast<VmHeapCore &>(heap_).slotAt(address);
  if (slot == nullptr) {
    return false;
  }
  value = *slot;
  return true;
}

} // namespace primec
