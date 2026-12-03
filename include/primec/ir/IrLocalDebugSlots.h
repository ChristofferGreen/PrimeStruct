#pragma once

#include <cstdint>
#include <string>

#include "primec/ir/Ir.h"

namespace primec {

// A debugger compile inlines a call into its caller's frame. The slots the inlined body took (its locals, its
// parameters, the temporaries of its arguments) are not locals of the caller: the lowerer records one range of them
// as a slot with an empty name and the type `inline:<count>:<callee path>`, which covers the `count` slots from
// `slotIndex`. A debugger lists none of those slots unless a named slot of the caller claims the same one (a struct
// the caller binds from the call's result). The mark uses the existing fields, so the serialized form does not change.
inline constexpr const char *InlinedBodySlotTypePrefix = "inline:";

// The type text of the range mark of `count` slots taken by an inlined call to `calleePath`.
inline std::string inlinedBodySlotType(uint32_t count, const std::string &calleePath) {
  return std::string(InlinedBodySlotTypePrefix) + std::to_string(count) + ":" + calleePath;
}

// The type text of a mark for `count` slots the compiler took for its own bookkeeping, not for a local of the program
// (the slot that holds the address of a struct local's block); `what` says which. A debugger lists none of them.
inline std::string hiddenSlotType(uint32_t count, const std::string &what) {
  return inlinedBodySlotType(count, what);
}

// The number of slots a range mark covers; 0 for a slot that is not one.
inline uint32_t inlinedBodySlotCount(const IrLocalDebugSlot &slot) {
  const std::string prefix = InlinedBodySlotTypePrefix;
  if (!slot.name.empty() || slot.typeName.rfind(prefix, 0) != 0) {
    return 0;
  }
  uint64_t count = 0;
  for (size_t i = prefix.size(); i < slot.typeName.size() && slot.typeName[i] != ':'; ++i) {
    const char digit = slot.typeName[i];
    if (digit < '0' || digit > '9' || count > UINT32_MAX) {
      return 0;
    }
    count = count * 10 + static_cast<uint64_t>(digit - '0');
  }
  return count > UINT32_MAX ? 0 : static_cast<uint32_t>(count);
}

} // namespace primec
