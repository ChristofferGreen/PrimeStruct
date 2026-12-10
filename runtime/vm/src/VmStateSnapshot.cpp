#include "primec/runtime/VmStateSnapshot.h"

#include "primec/ir/IrLocalDebugSlots.h"
#include "primec/runtime/VmHeapOwners.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/Json.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace primec {
namespace {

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

// One debug slot and the debug slots that name its fields.
struct DebugNode {
  const IrLocalDebugSlot *slot = nullptr;
  std::string leafName;
  std::vector<size_t> children;
  bool isTopLevel = true;
};

VmStateValue materialize(const std::vector<DebugNode> &nodes,
                         size_t index,
                         const std::vector<uint64_t> &locals) {
  const DebugNode &node = nodes[index];
  VmStateValue value = makeValue(node.slot->slotIndex,
                                 node.leafName,
                                 node.slot->typeName.empty() ? "u64" : node.slot->typeName,
                                 locals);
  if (!node.children.empty()) {
    value.raw = 0;
    value.value.clear();
    for (const size_t child : node.children) {
      value.fields.push_back(materialize(nodes, child, locals));
    }
  }
  return value;
}

// The locals of one frame in slot order: a named slot with its type, an unnamed one as `slotN` of type `u64`. The
// lowerer names the slots of a struct local `local`, `local.field`, `local.field.inner` (IrLowererLocalDebugNames.h):
// the dotted ones become the fields of the struct, in slot order.
std::vector<VmStateValue> frameLocals(const IrFunction &function,
                                      const std::vector<uint64_t> &locals) {
  std::vector<DebugNode> nodes;
  nodes.reserve(function.localDebugSlots.size());
  // The same name can name several locals (one per scope); a field belongs to the nearest one before it.
  std::unordered_map<std::string, std::vector<size_t>> byName;
  uint32_t slotCount = static_cast<uint32_t>(locals.size());
  // The slots an inlined body took: not locals of this frame unless a named slot claims them.
  std::unordered_set<uint32_t> inlinedBody;
  for (const IrLocalDebugSlot &slot : function.localDebugSlots) {
    if (const uint32_t count = inlinedBodySlotCount(slot); count > 0) {
      for (uint32_t i = 0; i < count; ++i) {
        inlinedBody.insert(slot.slotIndex + i);
      }
      continue;
    }
    if (slot.name.empty()) {
      continue;
    }
    DebugNode node;
    node.slot = &slot;
    node.leafName = slot.name;
    byName[slot.name].push_back(nodes.size());
    nodes.push_back(std::move(node));
    slotCount = std::max(slotCount, slot.slotIndex + 1);
  }
  std::vector<size_t> order(nodes.size());
  for (size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    return nodes[a].slot->slotIndex < nodes[b].slot->slotIndex;
  });
  for (const size_t index : order) {
    const std::string &name = nodes[index].slot->name;
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos) {
      continue;
    }
    const auto candidates = byName.find(name.substr(0, dot));
    if (candidates == byName.end()) {
      continue;
    }
    size_t parent = index;
    for (const size_t candidate : candidates->second) {
      if (candidate != index && nodes[candidate].slot->slotIndex <= nodes[index].slot->slotIndex &&
          (parent == index || nodes[candidate].slot->slotIndex >= nodes[parent].slot->slotIndex)) {
        parent = candidate;
      }
    }
    if (parent == index) {
      continue;
    }
    nodes[index].leafName = name.substr(dot + 1);
    nodes[index].isTopLevel = false;
    nodes[parent].children.push_back(index);
  }

  std::unordered_map<uint32_t, size_t> topBySlot;
  std::unordered_map<uint32_t, bool> covered;
  for (const size_t index : order) {
    covered[nodes[index].slot->slotIndex] = true;
    if (nodes[index].isTopLevel) {
      topBySlot.emplace(nodes[index].slot->slotIndex, index);
    }
  }
  std::vector<VmStateValue> out;
  for (uint32_t slot = 0; slot < slotCount; ++slot) {
    const auto top = topBySlot.find(slot);
    if (top != topBySlot.end()) {
      out.push_back(materialize(nodes, top->second, locals));
    } else if (covered.find(slot) == covered.end() && inlinedBody.find(slot) == inlinedBody.end()) {
      out.push_back(makeValue(slot, "slot" + std::to_string(slot), "u64", locals));
    }
  }
  return out;
}

using StructLayouts = std::unordered_map<std::string, const IrStructLayout *>;

// The builtin vector record a vector local points to: a header slot, the count, the capacity, the data pointer and the
// owns-data flag (VmHeapOwners.cpp reads the same five slots). The lowerer lays the record out in the frame right
// before the slot that holds its address and names none of its slots.
constexpr uint32_t VectorRecordSlots = 5;
constexpr uint64_t FrameSlotBytes = 16;

// `element` of `vector<element>`; false for any other type.
bool builtinVectorElement(const std::string &typeName, std::string &element) {
  const std::string prefix = collection_helpers::kVectorTypeTextPrefix;
  if (!startsWith(typeName, prefix.c_str()) || typeName.back() != '>') {
    return false;
  }
  element = typeName.substr(prefix.size(), typeName.size() - prefix.size() - 1);
  return true;
}

// Gives a local of builtin vector type the fields of its record when the record is in this frame (a vector reached
// through a parameter lives in the caller's frame): count, capacity, data and ownsData, with the five unnamed slots
// of the record no longer listed apart. `frameBase` is the number of slots of the frames below this one: a slot
// address is `(frameBase + slot + 1) * 16`.
void expandVectorLocals(std::vector<VmStateValue> &locals,
                        const std::vector<uint64_t> &slots,
                        uint64_t frameBase) {
  std::vector<uint32_t> covered;
  for (VmStateValue &local : locals) {
    std::string element;
    if (!local.fields.empty() || !builtinVectorElement(local.typeName, element) ||
        local.raw % FrameSlotBytes != 0 || local.raw / FrameSlotBytes < frameBase + 1) {
      continue;
    }
    const uint64_t header = local.raw / FrameSlotBytes - 1 - frameBase;
    if (header + VectorRecordSlots > slots.size()) {
      continue;
    }
    const uint32_t first = static_cast<uint32_t>(header);
    local.fields.push_back(makeValue(first + 1, "count", "i32", slots));
    local.fields.push_back(makeValue(first + 2, "capacity", "i32", slots));
    local.fields.push_back(makeValue(first + 3, "data", "Pointer<" + element + ">", slots));
    local.fields.push_back(makeValue(first + 4, "ownsData", "bool", slots));
    local.raw = 0;
    local.value.clear();
    for (uint32_t i = 0; i < VectorRecordSlots; ++i) {
      covered.push_back(first + i);
    }
  }
  if (covered.empty()) {
    return;
  }
  locals.erase(std::remove_if(locals.begin(),
                              locals.end(),
                              [&](const VmStateValue &local) {
                                return local.fields.empty() &&
                                       local.name == "slot" + std::to_string(local.slot) &&
                                       std::find(covered.begin(), covered.end(), local.slot) !=
                                           covered.end();
                              }),
               locals.end());
}

// A struct field that is a builtin vector is the record inline: the lowerer types it by the internal record struct
// (`/vector`, with fields `fieldCount`, `fieldCapacity`, `data`, `ownsData`); the layout keeps `vector<T>`. Reads it
// as the vector a vector local shows.
void retypeVectorField(VmStateValue &field,
                       const std::string &element,
                       const std::vector<uint64_t> &slots) {
  static const char *const Names[] = {"count", "capacity", "data", "ownsData"};
  field.typeName = std::string(collection_helpers::kVectorTypeTextPrefix) + element + ">";
  for (size_t i = 0; i < field.fields.size() && i < 4; ++i) {
    VmStateValue &child = field.fields[i];
    child.name = Names[i];
    if (i == 2) {
      child.typeName = "Pointer<" + element + ">";
      child.value =
          child.slot < slots.size() ? readValue(child.typeName, child.raw) : "<unavailable>";
    }
  }
}

// The lowerer types a pointer field of a struct by its scalar kind (`i64`); the struct layout keeps what the program
// declared (`Pointer<i32>`, `vector<i32>`). A field the layout declares as a pointer is read as one, so an address
// reads as an address and not as a negative number.
void retypeDeclaredFields(VmStateValue &value,
                          const StructLayouts &layouts,
                          const std::vector<uint64_t> &slots) {
  const auto layout = layouts.find(value.typeName);
  for (VmStateValue &field : value.fields) {
    if (layout != layouts.end()) {
      for (const IrStructField &declared : layout->second->fields) {
        std::string element;
        if (declared.name != field.name) {
          continue;
        }
        if (!field.fields.empty() && builtinVectorElement(declared.envelope, element)) {
          retypeVectorField(field, element, slots);
        } else if (field.fields.empty() && (startsWith(declared.envelope, "Pointer<") ||
                                            startsWith(declared.envelope, "Reference<"))) {
          field.typeName = declared.envelope;
          field.value = readValue(field.typeName, field.raw);
        }
      }
    }
    retypeDeclaredFields(field, layouts, slots);
  }
}

using SourceMap = std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *>;

VmHeapCreatedBy
createdBy(const VmAllocationSite &site, const IrModule &module, const SourceMap &sourceMap) {
  const IrFunction &function = module.functions[site.functionIndex];
  VmHeapCreatedBy out;
  out.known = true;
  out.function = function.name;
  out.functionIndex = site.functionIndex;
  out.instructionPointer = site.instructionPointer;
  out.task = site.task;
  out.sequence = site.sequence;
  if (site.instructionPointer < function.instructions.size() &&
      function.instructions[site.instructionPointer].debugId != 0) {
    const auto entry = sourceMap.find(function.instructions[site.instructionPointer].debugId);
    if (entry != sourceMap.end()) {
      out.line = entry->second->line;
      out.column = entry->second->column;
    }
  }
  return out;
}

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
    const std::vector<uint64_t> &slots =
        index < payload.frameLocals.size() ? payload.frameLocals[index] : noLocals;
    frame.slots = slots;
    frame.locals = frameLocals(function, slots);
    uint64_t frameBase = 0;
    for (size_t outer = 0; outer < index && outer < payload.frameLocals.size(); ++outer) {
      frameBase += payload.frameLocals[outer].size();
    }
    expandVectorLocals(frame.locals, slots, frameBase);
    for (VmStateValue &local : frame.locals) {
      retypeDeclaredFields(local, layouts, slots);
    }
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

void appendCreatedByJson(std::string &out, const VmHeapCreatedBy &site) {
  if (!site.known) {
    out += ",\"created_by\":null";
    return;
  }
  out += ",\"created_by\":{\"function\":\"" + jsonEscape(site.function) +
         "\",\"function_index\":" + std::to_string(site.functionIndex) +
         ",\"instruction_pointer\":" + std::to_string(site.instructionPointer) +
         ",\"line\":" + std::to_string(site.line) + ",\"column\":" + std::to_string(site.column) +
         ",\"task\":" + std::to_string(site.task) +
         ",\"sequence\":" + std::to_string(site.sequence) + "}";
}

void appendOwnerJson(std::string &out, const VmHeapBlockOwner &owner) {
  appendCreatedByJson(out, owner.createdBy);
  if (!owner.owned) {
    out += ",\"owner\":null";
    return;
  }
  out += ",\"owner\":{\"task\":" + std::to_string(owner.task) + ",\"function\":\"" +
         jsonEscape(owner.function) + "\",\"path\":\"" + jsonEscape(owner.path) +
         "\"},\"type\":\"" + jsonEscape(owner.typeName) +
         "\",\"elements\":" + std::to_string(owner.elements) +
         ",\"retained_bytes\":" + std::to_string(owner.retainedBytes);
}

void appendBlocksJson(std::string &out,
                      const std::vector<VmHeapBlock> &blocks,
                      const std::vector<VmHeapBlockOwner> *owners) {
  out += "[";
  for (size_t i = 0; i < blocks.size(); ++i) {
    const VmHeapBlock &block = blocks[i];
    if (i > 0) {
      out += ",";
    }
    out += "{\"address\":\"" + hexAddress(block.address) + "\",\"kind\":\"" +
           (block.bytes ? "bytes" : "slots") + "\",\"size\":" + std::to_string(block.size) +
           ",\"size_bytes\":" + std::to_string(block.bytes ? block.size : block.size * IrSlotBytes);
    if (owners != nullptr) {
      out += ",\"generation\":" + std::to_string((block.address >> 48) & 0x7FFF);
      if (i < owners->size()) {
        appendOwnerJson(out, (*owners)[i]);
      }
    }
    out += "}";
  }
  out += "]";
}

// The live blocks no walk reaches ("No owner"): how many, their bytes, and their addresses.
void appendNoOwnerJson(std::string &out, const VmStateSnapshot &snapshot) {
  uint64_t bytes = 0;
  std::string addresses;
  size_t count = 0;
  for (size_t i = 0; i < snapshot.heap.blocks.size() && i < snapshot.owners.size(); ++i) {
    if (snapshot.owners[i].owned) {
      continue;
    }
    const VmHeapBlock &block = snapshot.heap.blocks[i];
    bytes += block.bytes ? block.size : block.size * IrSlotBytes;
    addresses += (count > 0 ? ",\"" : "\"") + hexAddress(block.address) + "\"";
    ++count;
  }
  out += ",\"no_owner\":{\"count\":" + std::to_string(count) +
         ",\"size_bytes\":" + std::to_string(bytes) + ",\"blocks\":[" + addresses + "]}";
}

} // namespace

bool collectVmStateSnapshot(const VmDebugSession &session,
                            const IrModule &module,
                            VmStateSnapshot &out,
                            std::string &error) {
  out = {};
  out.state = session.snapshot().state;
  out.stoppedTask = session.currentThreadId();
  SourceMap sourceMap;
  sourceMap.reserve(module.instructionSourceMap.size());
  for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
    sourceMap.emplace(entry.debugId, &entry);
  }
  StructLayouts layouts;
  for (const IrStructLayout &layout : module.structLayouts) {
    layouts.emplace(layout.name, &layout);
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
  assignHeapOwners(out, module, [&](uint64_t address, uint64_t &value) {
    return session.readHeapSlot(address, value);
  });
  for (size_t i = 0; i < out.heap.blocks.size() && i < out.owners.size(); ++i) {
    const VmAllocationSite *site = session.allocationSite(out.heap.blocks[i].address);
    if (site != nullptr && site->functionIndex < module.functions.size()) {
      out.owners[i].createdBy = createdBy(*site, module, sourceMap);
    }
  }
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
  appendBlocksJson(out, snapshot.heap.blocks, &snapshot.owners);
  out += ",\"free_runs\":";
  appendBlocksJson(out, snapshot.heap.freeRuns, nullptr);
  appendNoOwnerJson(out, snapshot);
  out += "}}";
  return out;
}

} // namespace primec
