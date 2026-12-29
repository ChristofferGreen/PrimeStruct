#include "SsaTypeTable.h"

#include <algorithm>

namespace primec {
namespace {

bool isLocalOpcode(IrOpcode op) {
  return op == IrOpcode::LoadLocal || op == IrOpcode::StoreLocal ||
         op == IrOpcode::AddressOfLocal || op == IrOpcode::AddressOfLocalBytes ||
         op == IrOpcode::FileReadByte;
}

} // namespace

SsaTypeTable::SsaTypeTable(const IrModule &module) {
  params_.resize(module.functions.size());
  slots_.resize(module.functions.size());
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const IrFunction &function = module.functions[index];
    params_[index].assign(function.parameterCount, static_cast<uint8_t>(SsaType::Void));
    uint64_t slotCount = 0;
    for (const IrInstruction &instruction : function.instructions) {
      if (isLocalOpcode(instruction.op)) {
        slotCount = std::max(slotCount, instruction.imm + 1);
      }
    }
    // A slot index the instructions do not bound is a malformed module; the validator rejects it, and a table of that
    // size would not fit in memory.
    slots_[index].assign(static_cast<size_t>(std::min<uint64_t>(slotCount, 1u << 24)),
                         static_cast<uint8_t>(SsaType::Void));
  }
}

void SsaTypeTable::merge(uint8_t &state, SsaType type) {
  const uint8_t value = static_cast<uint8_t>(type);
  if (state == static_cast<uint8_t>(SsaType::Void)) {
    state = value;
  } else if (state != value) {
    state = Conflict;
  }
}

SsaType SsaTypeTable::resolve(uint8_t state) {
  if (state == static_cast<uint8_t>(SsaType::Void) || state == Conflict) {
    return SsaType::I64;
  }
  return static_cast<SsaType>(state);
}

void SsaTypeTable::seedFromTypedIr(const IrModule &module) {
  for (size_t index = 0; index < module.functions.size() && index < params_.size(); ++index) {
    const IrFunction &function = module.functions[index];
    if (!function.hasTypedSignature) {
      continue;
    }
    const size_t paramCount = std::min(params_[index].size(), function.parameterTypes.size());
    for (size_t param = 0; param < paramCount; ++param) {
      const IrValueType irType = function.parameterTypes[param];
      if (irType != IrValueType::Void) {
        params_[index][param] = static_cast<uint8_t>(irType);
      }
    }
    const size_t slotCount = std::min(slots_[index].size(), function.localTypes.size());
    for (size_t slot = 0; slot < slotCount; ++slot) {
      const IrValueType irType = function.localTypes[slot];
      if (irType != IrValueType::Void) {
        slots_[index][slot] = static_cast<uint8_t>(irType);
      }
    }
  }
}

void SsaTypeTable::observeParam(size_t function, size_t index, SsaType type) {
  if (function < params_.size() && index < params_[function].size()) {
    merge(params_[function][index], type);
  }
}

void SsaTypeTable::observeSlot(size_t function, uint64_t slot, SsaType type) {
  if (function < slots_.size() && slot < slots_[function].size()) {
    merge(slots_[function][static_cast<size_t>(slot)], type);
  }
}

void SsaTypeTable::pinParams(size_t function) {
  if (function < params_.size()) {
    std::fill(params_[function].begin(), params_[function].end(), Conflict);
  }
}

void SsaTypeTable::pinSlot(size_t function, uint64_t slot) {
  if (function < slots_.size() && slot < slots_[function].size()) {
    slots_[function][static_cast<size_t>(slot)] = Conflict;
  }
}

SsaType SsaTypeTable::paramType(size_t function, size_t index) const {
  if (function < params_.size() && index < params_[function].size()) {
    return resolve(params_[function][index]);
  }
  return SsaType::I64;
}

SsaType SsaTypeTable::slotType(size_t function, uint64_t slot) const {
  if (function < slots_.size() && slot < slots_[function].size()) {
    return resolve(slots_[function][static_cast<size_t>(slot)]);
  }
  return SsaType::I64;
}

bool SsaTypeTable::sameAnswers(const SsaTypeTable &other) const {
  const auto same = [](const std::vector<std::vector<uint8_t>> &left,
                       const std::vector<std::vector<uint8_t>> &right) {
    if (left.size() != right.size()) {
      return false;
    }
    for (size_t function = 0; function < left.size(); ++function) {
      if (left[function].size() != right[function].size()) {
        return false;
      }
      for (size_t index = 0; index < left[function].size(); ++index) {
        if (resolve(left[function][index]) != resolve(right[function][index])) {
          return false;
        }
      }
    }
    return true;
  };
  return same(params_, other.params_) && same(slots_, other.slots_);
}

} // namespace primec
