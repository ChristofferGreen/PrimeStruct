#include "primec/runtime/VmHeapOwners.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <unordered_map>

namespace primec {
namespace {

constexpr uint64_t SlotBytes = IrSlotBytes;
constexpr uint64_t TagBit = uint64_t{1} << 63;
// The VM's builtin vector record (a header slot, the count, the capacity, the data pointer and the owns-data flag).
constexpr uint64_t VectorRecordSlots = 5;
constexpr uint64_t VectorCountSlot = 1;
constexpr uint64_t VectorDataSlot = 3;
constexpr uint64_t VectorOwnsDataSlot = 4;
constexpr size_t MaxPathDepth = 64;

bool startsWith(const std::string &text, const char *prefix) {
  return text.rfind(prefix, 0) == 0;
}

// `inner` of `prefix<inner>`; false when `text` is not that form.
bool unwrap(const std::string &text, const char *prefix, std::string &inner) {
  if (!startsWith(text, prefix) || text.empty() || text.back() != '>') {
    return false;
  }
  const size_t open = std::char_traits<char>::length(prefix);
  inner = text.substr(open, text.size() - open - 1);
  return true;
}

// The type a `Pointer<T>`, `Reference<T>` or `Ref<T>` points to, without `uninitialized<>` storage wrapping.
bool pointeeOf(const std::string &typeName, std::string &pointee) {
  if (!unwrap(typeName, "Pointer<", pointee) && !unwrap(typeName, "Reference<", pointee) &&
      !unwrap(typeName, "Ref<", pointee)) {
    return false;
  }
  std::string inner;
  while (unwrap(pointee, "uninitialized<", inner)) {
    pointee = inner;
  }
  return true;
}

bool vectorElementOf(const std::string &typeName, std::string &element) {
  return unwrap(typeName, collection_helpers::kVectorTypeTextPrefix, element) ||
         unwrap(typeName, collection_helpers::kStdlibVectorTypeTextPrefix, element);
}

// The slot shape of struct types: the frame block of a struct is a header slot and then the slots of its fields,
// a nested struct inline with its own header (IrLowererLocalDebugNames.h); the packed byte offsets of
// `IrStructLayout` do not apply, only the field order and the field types.
class SlotShapes {
public:
  struct Field {
    std::string name;
    std::string typeName;
    uint64_t slotOffset = 0;
  };

  explicit SlotShapes(const IrModule &module) {
    for (const IrStructLayout &layout : module.structLayouts) {
      layouts_.emplace(layout.name, &layout);
    }
  }

  const IrStructLayout *layoutOf(const std::string &typeName) const {
    auto found = layouts_.find(typeName);
    if (found == layouts_.end() && !typeName.empty() && typeName.front() != '/') {
      found = layouts_.find("/" + typeName);
    }
    return found == layouts_.end() ? nullptr : found->second;
  }

  // How many slots one value of `typeName` takes.
  uint64_t slotsOf(const std::string &typeName, size_t depth = 0) const {
    std::string element;
    if (vectorElementOf(typeName, element)) {
      return VectorRecordSlots;
    }
    const IrStructLayout *layout = layoutOf(typeName);
    if (layout == nullptr || depth > MaxPathDepth) {
      return 1;
    }
    uint64_t total = 1;
    for (const IrStructField &field : layout->fields) {
      if (!field.isStatic) {
        total += slotsOf(field.envelope, depth + 1);
      }
    }
    return total;
  }

  std::vector<Field> fieldsOf(const std::string &typeName) const {
    std::vector<Field> out;
    const IrStructLayout *layout = layoutOf(typeName);
    if (layout == nullptr) {
      return out;
    }
    uint64_t offset = 1;
    for (const IrStructField &field : layout->fields) {
      if (field.isStatic) {
        continue;
      }
      out.push_back({field.name, field.envelope, offset});
      offset += slotsOf(field.envelope);
    }
    return out;
  }

private:
  std::unordered_map<std::string, const IrStructLayout *> layouts_;
};

// Where a slot address of one task lives: the heap, or a slot of one of the task's frames.
class TaskMemory {
public:
  TaskMemory(const VmStateTask &task, const VmHeapSlotReader &readHeap) : readHeap_(readHeap) {
    uint64_t base = 0;
    for (size_t i = task.frames.size(); i > 0; --i) {
      const VmStateFrame &frame = task.frames[i - 1];
      bases_.push_back({base, &frame});
      base += frame.slots.size();
    }
  }

  // The address of slot `slot` of the frame at `ordinal` (0 = innermost).
  uint64_t frameSlotAddress(size_t ordinal, uint32_t slot, size_t frameCount) const {
    const size_t outermostFirst = frameCount - 1 - ordinal;
    return (bases_[outermostFirst].first + slot + 1) * SlotBytes;
  }

  bool read(uint64_t address, uint64_t &value) const {
    if ((address & TagBit) != 0) {
      return readHeap_(address, value);
    }
    if (address == 0 || address % SlotBytes != 0) {
      return false;
    }
    const uint64_t number = address / SlotBytes - 1;
    for (const auto &entry : bases_) {
      const uint64_t base = entry.first;
      const std::vector<uint64_t> &slots = entry.second->slots;
      if (number >= base && number < base + slots.size()) {
        value = slots[number - base];
        return true;
      }
    }
    return false;
  }

private:
  const VmHeapSlotReader &readHeap_;
  // Outermost frame first: its base and the frame.
  std::vector<std::pair<uint64_t, const VmStateFrame *>> bases_;
};

class OwnerWalk {
public:
  OwnerWalk(VmStateSnapshot &snapshot, const IrModule &module, const VmHeapSlotReader &readSlot)
      : snapshot_(snapshot), shapes_(module), readSlot_(readSlot) {
    snapshot_.owners.assign(snapshot_.heap.blocks.size(), {});
    for (size_t i = 0; i < snapshot_.heap.blocks.size(); ++i) {
      const VmHeapBlock &block = snapshot_.heap.blocks[i];
      sorted_.push_back({block.address & AddressMask, i});
    }
    std::sort(sorted_.begin(), sorted_.end());
  }

  void run() {
    // Two passes: the first follows what owns (struct locals, vector records that own their buffer); the second adds
    // the raw pointers and the views, which take the blocks the first pass did not reach.
    for (pass_ = 0; pass_ < 2; ++pass_) {
      for (const VmStateTask &task : snapshot_.tasks) {
        TaskMemory memory(task, readSlot_);
        memory_ = &memory;
        task_ = &task;
        for (size_t ordinal = 0; ordinal < task.frames.size(); ++ordinal) {
          const VmStateFrame &frame = task.frames[ordinal];
          function_ = &frame.function;
          for (const VmStateValue &local : frame.locals) {
            std::string pointee;
            if (pass_ == 0 && pointeeOf(local.typeName, pointee)) {
              continue;
            }
            const uint64_t address =
                memory.frameSlotAddress(ordinal, local.slot, task.frames.size());
            walkLocal(local, address, local.name, false);
          }
        }
      }
    }
    memory_ = nullptr;
    // A block is discovered after the block it is reached through, so the reverse order adds children to parents.
    for (size_t i = discovered_.size(); i > 0; --i) {
      const size_t index = discovered_[i - 1];
      const int64_t parent = parent_[index];
      if (parent >= 0) {
        snapshot_.owners[static_cast<size_t>(parent)].retainedBytes +=
            snapshot_.owners[index].retainedBytes;
      }
    }
  }

private:
  static constexpr uint64_t AddressMask = (uint64_t{1} << 48) - 1;

  // A named local or field of a frame: a struct has its own fields in the tree, a leaf is read by its type.
  void
  walkLocal(const VmStateValue &value, uint64_t address, const std::string &path, bool isField) {
    // A struct with a known layout is read through its field types: a frame slot of a field is named with the type
    // its value kind has (a pointer field is an `i64`), the layout has the declared one.
    if (!isField && shapes_.layoutOf(value.typeName) != nullptr) {
      // The block is the slots from the header (a local the lowerer names field by field) or, without fields in the
      // tree, the block the slot's address names.
      uint64_t block = address;
      if (!value.fields.empty() || !memory_->read(address, block) || block == 0 ||
          (block & TagBit) != 0) {
        block = address;
      }
      walkStruct(value.typeName, block, path, 0);
      return;
    }
    std::string vectorElement;
    if (vectorElementOf(value.typeName, vectorElement)) {
      // The fields of a vector value are its record slots, which the walk reads whole.
      walkSlot(value.typeName, address, path, 0, isField);
      return;
    }
    if (!value.fields.empty()) {
      for (const VmStateValue &field : value.fields) {
        const uint64_t fieldAddress =
            address + (static_cast<uint64_t>(field.slot) - value.slot) * SlotBytes;
        walkLocal(field, fieldAddress, path + "." + field.name, true);
      }
      return;
    }
    walkSlot(value.typeName, address, path, 0, isField);
  }

  // The value of type `typeName` that starts at the slot at `address`.
  void walkSlot(const std::string &typeName,
                uint64_t address,
                const std::string &path,
                size_t depth,
                bool inlineRecord) {
    if (depth > MaxPathDepth) {
      return;
    }
    std::string pointee;
    std::string element;
    uint64_t raw = 0;
    if (pointeeOf(typeName, pointee)) {
      if (memory_->read(address, raw)) {
        reach(raw, pointee, path, depth, ~uint64_t{0});
      }
    } else if (vectorElementOf(typeName, element)) {
      // The slot of a vector local holds the address of its record; a vector field is the record inline.
      if (inlineRecord) {
        walkVectorRecord(address, element, path, depth);
      } else if (memory_->read(address, raw) && raw != 0) {
        walkVectorRecord(raw, element, path, depth);
      }
    } else if (shapes_.layoutOf(typeName) != nullptr) {
      walkStruct(typeName, address, path, depth);
    }
  }

  void
  walkStruct(const std::string &typeName, uint64_t address, const std::string &path, size_t depth) {
    const std::vector<SlotShapes::Field> fields = shapes_.fieldsOf(typeName);
    const SlotShapes::Field *count = nullptr;
    const SlotShapes::Field *data = nullptr;
    const SlotShapes::Field *ownsData = nullptr;
    for (const SlotShapes::Field &field : fields) {
      if (field.name == "fieldCount" || field.name == "count") {
        count = &field;
      } else if (field.name == "data") {
        data = &field;
      } else if (field.name == "ownsData") {
        ownsData = &field;
      }
    }
    uint64_t flag = 1;
    if (ownsData != nullptr && memory_->read(address + ownsData->slotOffset * SlotBytes, flag) &&
        flag == 0 && pass_ == 0) {
      return;
    }
    std::string element;
    if (count != nullptr && data != nullptr && pointeeOf(data->typeName, element)) {
      // A stdlib vector: only the first `count` slots of its buffer hold elements.
      uint64_t used = 0;
      uint64_t buffer = 0;
      if (memory_->read(address + count->slotOffset * SlotBytes, used) &&
          memory_->read(address + data->slotOffset * SlotBytes, buffer)) {
        reach(buffer, element, path, depth, static_cast<uint32_t>(used));
      }
      return;
    }
    for (const SlotShapes::Field &field : fields) {
      walkSlot(field.typeName,
               address + field.slotOffset * SlotBytes,
               path + "." + field.name,
               depth + 1,
               true);
    }
  }

  void walkVectorRecord(uint64_t record,
                        const std::string &element,
                        const std::string &path,
                        size_t depth) {
    uint64_t count = 0;
    uint64_t data = 0;
    if (!memory_->read(record + VectorCountSlot * SlotBytes, count) ||
        !memory_->read(record + VectorDataSlot * SlotBytes, data)) {
      return;
    }
    uint64_t flag = 1;
    if (memory_->read(record + VectorOwnsDataSlot * SlotBytes, flag) && flag == 0 && pass_ == 0) {
      return;
    }
    reach(data, element, path, depth, static_cast<uint32_t>(count));
  }

  // The index into `snapshot_.heap.blocks` of the live block that holds `address`, or -1.
  int64_t blockAt(uint64_t address) const {
    if ((address & TagBit) == 0) {
      return -1;
    }
    const uint64_t offset = address & AddressMask;
    auto after =
        std::upper_bound(sorted_.begin(), sorted_.end(), std::make_pair(offset, ~size_t{0}));
    while (after != sorted_.begin()) {
      --after;
      const VmHeapBlock &block = snapshot_.heap.blocks[after->second];
      const uint64_t length = block.bytes ? block.size : block.size * SlotBytes;
      if (offset >= after->first + length) {
        return -1;
      }
      if ((block.address >> 48) == (address >> 48)) {
        return static_cast<int64_t>(after->second);
      }
    }
    return -1;
  }

  // `address` is held by a typed value whose pointee is `pointee`: the block it lands in is owned by `path` (when no
  // path has it yet) and its elements are walked. `limit` is how many elements are in use (a vector's count).
  void reach(uint64_t address,
             const std::string &pointee,
             const std::string &path,
             size_t depth,
             uint64_t limit) {
    const int64_t found = blockAt(address);
    if (found < 0) {
      return;
    }
    const size_t index = static_cast<size_t>(found);
    VmHeapBlockOwner &owner = snapshot_.owners[index];
    if (owner.owned) {
      return;
    }
    const VmHeapBlock &block = snapshot_.heap.blocks[index];
    owner.owned = true;
    owner.task = task_->id;
    owner.function = *function_;
    owner.path = path;
    owner.typeName = pointee;
    parent_.emplace(index, open_.empty() ? -1 : static_cast<int64_t>(open_.back()));
    discovered_.push_back(index);
    const uint64_t blockBytes = block.bytes ? block.size : block.size * SlotBytes;
    owner.retainedBytes = blockBytes;
    const uint64_t elementSlots = shapes_.slotsOf(pointee);
    owner.elements = block.bytes ? block.size : block.size / elementSlots;
    if (block.bytes) {
      return;
    }
    // Retained bytes of blocks reached from this one are added to it when they are found.
    open_.push_back(index);
    const uint64_t used = std::min<uint64_t>(owner.elements, limit);
    for (uint64_t element = 0; element < used; ++element) {
      const uint64_t elementAddress = (block.address) + element * elementSlots * SlotBytes;
      walkSlot(
          pointee, elementAddress, path + "[" + std::to_string(element) + "]", depth + 1, true);
    }
    open_.pop_back();
  }

  VmStateSnapshot &snapshot_;
  SlotShapes shapes_;
  const VmHeapSlotReader &readSlot_;
  std::vector<std::pair<uint64_t, size_t>> sorted_;
  std::vector<size_t> open_;
  std::vector<size_t> discovered_;
  std::unordered_map<size_t, int64_t> parent_;
  const TaskMemory *memory_ = nullptr;
  int pass_ = 0;
  const VmStateTask *task_ = nullptr;
  const std::string *function_ = nullptr;
};

} // namespace

void assignHeapOwners(VmStateSnapshot &snapshot,
                      const IrModule &module,
                      const VmHeapSlotReader &readSlot) {
  OwnerWalk walk(snapshot, module, readSlot);
  walk.run();
}

} // namespace primec
