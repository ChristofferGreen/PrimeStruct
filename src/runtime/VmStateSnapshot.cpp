#include "primec/runtime/VmStateSnapshot.h"

#include "primec/support/Json.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace primec {
namespace {

constexpr int MaxStructDepth = 16;

std::string hexAddress(uint64_t value) {
  char buffer[24];
  std::snprintf(buffer, sizeof(buffer), "0x%llx", static_cast<unsigned long long>(value));
  return buffer;
}

bool startsWith(const std::string &text, const char *prefix) {
  return text.rfind(prefix, 0) == 0;
}

// The reading of one slot's bits as the type the debug slot names.
std::string readValue(const std::string &typeName, uint64_t raw) {
  if (typeName == "i32") {
    return std::to_string(static_cast<int32_t>(static_cast<uint32_t>(raw)));
  }
  if (typeName == "i64") {
    return std::to_string(static_cast<int64_t>(raw));
  }
  if (typeName == "u32") {
    return std::to_string(static_cast<uint32_t>(raw));
  }
  if (typeName == "u8") {
    return std::to_string(static_cast<uint8_t>(raw));
  }
  if (typeName == "bool") {
    return (raw & 0xffffffffu) != 0 ? "true" : "false";
  }
  if (typeName == "f32") {
    const uint32_t bits = static_cast<uint32_t>(raw);
    float number = 0.0f;
    std::memcpy(&number, &bits, sizeof(number));
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%.9g", static_cast<double>(number));
    return buffer;
  }
  if (typeName == "f64") {
    double number = 0.0;
    std::memcpy(&number, &raw, sizeof(number));
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%.17g", number);
    return buffer;
  }
  if (startsWith(typeName, "Pointer<") || startsWith(typeName, "Reference<") ||
      startsWith(typeName, "Ref<")) {
    return hexAddress(raw);
  }
  return std::to_string(raw);
}

// The struct layouts of a module by name, found with or without the leading slash.
class StructLayouts {
public:
  explicit StructLayouts(const IrModule &module) {
    for (const IrStructLayout &layout : module.structLayouts) {
      byName_.emplace(stripSlash(layout.name), &layout);
    }
  }

  const IrStructLayout *find(const std::string &typeName) const {
    const auto found = byName_.find(stripSlash(typeName));
    return found == byName_.end() ? nullptr : found->second;
  }

  // The frame slots a value of the type takes: one 16-byte slot per scalar field, a nested struct inline.
  uint32_t slotCount(const std::string &typeName, int depth = 0) const {
    const IrStructLayout *layout = find(typeName);
    if (layout == nullptr || depth > MaxStructDepth) {
      return 1;
    }
    uint32_t count = 0;
    for (const IrStructField &field : layout->fields) {
      if (!field.isStatic) {
        count += slotCount(field.envelope, depth + 1);
      }
    }
    return std::max<uint32_t>(count, 1);
  }

private:
  static std::string stripSlash(const std::string &name) {
    return !name.empty() && name.front() == '/' ? name.substr(1) : name;
  }

  std::unordered_map<std::string, const IrStructLayout *> byName_;
};

VmStateValue makeValue(uint32_t slot,
                       std::string name,
                       std::string typeName,
                       const std::vector<uint64_t> &locals) {
  VmStateValue value;
  value.slot = slot;
  value.name = std::move(name);
  value.typeName = std::move(typeName);
  value.raw = slot < locals.size() ? locals[slot] : 0;
  value.value = slot < locals.size() ? readValue(value.typeName, value.raw) : "<unavailable>";
  return value;
}

// Fills `value.fields` from the layout of its type, one slot per scalar field from `value.slot` on.
void expandFields(VmStateValue &value,
                  const IrStructLayout &layout,
                  const StructLayouts &layouts,
                  const std::vector<uint64_t> &locals,
                  int depth) {
  uint32_t slot = value.slot;
  value.raw = 0;
  value.value.clear();
  for (const IrStructField &field : layout.fields) {
    if (field.isStatic) {
      continue;
    }
    VmStateValue child = makeValue(slot, field.name, field.envelope, locals);
    const IrStructLayout *nested = depth < MaxStructDepth ? layouts.find(field.envelope) : nullptr;
    if (nested != nullptr) {
      expandFields(child, *nested, layouts, locals, depth + 1);
    }
    slot += layouts.slotCount(field.envelope, depth + 1);
    value.fields.push_back(std::move(child));
  }
}

// The locals of one frame in slot order: a named slot with its type, an unnamed one as `slotN` of type `u64`, a
// struct local expanded into its fields (the slots of the fields are not listed again).
std::vector<VmStateValue> frameLocals(const IrFunction &function,
                                      const std::vector<uint64_t> &locals,
                                      const StructLayouts &layouts) {
  std::unordered_map<uint32_t, const IrLocalDebugSlot *> debugBySlot;
  for (const IrLocalDebugSlot &slot : function.localDebugSlots) {
    debugBySlot.emplace(slot.slotIndex, &slot);
  }
  uint32_t slotCount = static_cast<uint32_t>(locals.size());
  for (const IrLocalDebugSlot &slot : function.localDebugSlots) {
    slotCount = std::max(slotCount, slot.slotIndex + 1);
  }

  std::vector<VmStateValue> out;
  uint32_t slot = 0;
  while (slot < slotCount) {
    const auto debug = debugBySlot.find(slot);
    const bool named = debug != debugBySlot.end() && !debug->second->name.empty();
    std::string name = named ? debug->second->name : "slot" + std::to_string(slot);
    std::string typeName = debug != debugBySlot.end() && !debug->second->typeName.empty()
                               ? debug->second->typeName
                               : "u64";
    VmStateValue value = makeValue(slot, std::move(name), typeName, locals);
    uint32_t width = 1;
    if (const IrStructLayout *layout = layouts.find(typeName); layout != nullptr) {
      expandFields(value, *layout, layouts, locals, 1);
      width = layouts.slotCount(typeName);
    }
    out.push_back(std::move(value));
    slot += width;
  }
  return out;
}

using SourceMap = std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *>;

bool collectFrames(const VmDebugSnapshotPayload &payload,
                   const IrModule &module,
                   const StructLayouts &layouts,
                   const SourceMap &sourceMap,
                   std::vector<VmStateFrame> &frames,
                   std::string &error) {
  static const std::vector<uint64_t> noLocals;
  for (size_t ordinal = 0; ordinal < payload.callStack.size(); ++ordinal) {
    const size_t index = payload.callStack.size() - ordinal - 1;
    const VmDebugStackFrameSnapshot &call = payload.callStack[index];
    if (call.functionIndex >= module.functions.size()) {
      error = "state snapshot observed invalid function index";
      return false;
    }
    const IrFunction &function = module.functions[call.functionIndex];
    // A caller's pointer is one past its call; the call itself is where the frame is.
    size_t position = call.instructionPointer;
    if (ordinal > 0 && position > 0 && position <= function.instructions.size()) {
      const IrOpcode op = function.instructions[position - 1].op;
      if (op == IrOpcode::Call || op == IrOpcode::CallVoid || op == IrOpcode::CallIndirect ||
          op == IrOpcode::CallIndirectVoid) {
        position -= 1;
      }
    }
    VmStateFrame frame;
    frame.functionIndex = call.functionIndex;
    frame.function = function.name;
    frame.instructionPointer = position;
    if (position < function.instructions.size() && function.instructions[position].debugId != 0) {
      const auto entry = sourceMap.find(function.instructions[position].debugId);
      if (entry != sourceMap.end()) {
        frame.line = entry->second->line;
        frame.column = entry->second->column;
        frame.sourceUnit = entry->second->sourceUnit;
      }
    }
    frame.locals =
        frameLocals(function,
                    index < payload.frameLocals.size() ? payload.frameLocals[index] : noLocals,
                    layouts);
    frames.push_back(std::move(frame));
  }
  return true;
}

void appendValueJson(std::string &out, const VmStateValue &value) {
  out += "{\"slot\":" + std::to_string(value.slot) + ",\"name\":\"" + jsonEscape(value.name) +
         "\",\"type\":\"" + jsonEscape(value.typeName) + "\"";
  if (value.fields.empty()) {
    out +=
        ",\"raw\":" + std::to_string(value.raw) + ",\"value\":\"" + jsonEscape(value.value) + "\"";
  } else {
    out += ",\"fields\":[";
    for (size_t i = 0; i < value.fields.size(); ++i) {
      if (i > 0) {
        out += ",";
      }
      appendValueJson(out, value.fields[i]);
    }
    out += "]";
  }
  out += "}";
}

void appendFrameJson(std::string &out, const VmStateFrame &frame) {
  out += "{\"function\":\"" + jsonEscape(frame.function) +
         "\",\"function_index\":" + std::to_string(frame.functionIndex) +
         ",\"instruction_pointer\":" + std::to_string(frame.instructionPointer) +
         ",\"line\":" + std::to_string(frame.line) + ",\"column\":" + std::to_string(frame.column) +
         ",\"source\":\"" + jsonEscape(frame.sourceUnit) + "\",\"locals\":[";
  for (size_t i = 0; i < frame.locals.size(); ++i) {
    if (i > 0) {
      out += ",";
    }
    appendValueJson(out, frame.locals[i]);
  }
  out += "]}";
}

void appendBlocksJson(std::string &out, const std::vector<VmHeapBlock> &blocks, bool live) {
  out += "[";
  for (size_t i = 0; i < blocks.size(); ++i) {
    const VmHeapBlock &block = blocks[i];
    if (i > 0) {
      out += ",";
    }
    out += "{\"address\":\"" + hexAddress(block.address) + "\",\"kind\":\"" +
           (block.bytes ? "bytes" : "slots") + "\",\"size\":" + std::to_string(block.size) +
           ",\"size_bytes\":" + std::to_string(block.bytes ? block.size : block.size * IrSlotBytes);
    if (live) {
      out += ",\"generation\":" + std::to_string((block.address >> 48) & 0x7FFF);
    }
    out += "}";
  }
  out += "]";
}

} // namespace

bool collectVmStateSnapshot(const VmDebugSession &session,
                            const IrModule &module,
                            VmStateSnapshot &out,
                            std::string &error) {
  out = {};
  out.state = session.snapshot().state;
  out.stoppedTask = session.currentThreadId();
  const StructLayouts layouts(module);
  SourceMap sourceMap;
  sourceMap.reserve(module.instructionSourceMap.size());
  for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
    sourceMap.emplace(entry.debugId, &entry);
  }
  std::vector<VmDebugThread> threads = session.threads();
  std::sort(threads.begin(), threads.end(), [](const VmDebugThread &a, const VmDebugThread &b) {
    return a.id < b.id;
  });
  for (const VmDebugThread &thread : threads) {
    VmDebugSnapshotPayload payload;
    if (!session.threadSnapshotPayload(thread.id, payload)) {
      continue;
    }
    VmStateTask task;
    task.id = thread.id;
    task.name = thread.name;
    if (!collectFrames(payload, module, layouts, sourceMap, task.frames, error)) {
      return false;
    }
    out.tasks.push_back(std::move(task));
  }
  out.heap = session.describeHeap();
  return true;
}

std::string encodeVmStateSnapshotJson(const VmStateSnapshot &snapshot) {
  std::string out = "{\"version\":1,\"state\":\"" +
                    std::string(vmDebugSessionStateName(snapshot.state)) +
                    "\",\"stopped_task\":" + std::to_string(snapshot.stoppedTask) + ",\"tasks\":[";
  for (size_t i = 0; i < snapshot.tasks.size(); ++i) {
    const VmStateTask &task = snapshot.tasks[i];
    if (i > 0) {
      out += ",";
    }
    out += "{\"id\":" + std::to_string(task.id) + ",\"name\":\"" + jsonEscape(task.name) +
           "\",\"frames\":[";
    for (size_t f = 0; f < task.frames.size(); ++f) {
      if (f > 0) {
        out += ",";
      }
      appendFrameJson(out, task.frames[f]);
    }
    out += "]}";
  }
  out += "],\"heap\":{\"blocks\":";
  appendBlocksJson(out, snapshot.heap.blocks, true);
  out += ",\"free_runs\":";
  appendBlocksJson(out, snapshot.heap.freeRuns, false);
  out += "}}";
  return out;
}

} // namespace primec
