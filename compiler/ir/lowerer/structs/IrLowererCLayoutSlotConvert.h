#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

// What converting between the two layouts of a struct needs to know about its slot layout (one 16-byte slot per field,
// a marker slot first, a nested struct inline).
struct CLayoutSlotLayout {
  // The slot offset, slot count and struct path of the field `field` of the struct `structPath`.
  std::function<bool(const std::string &structPath,
                     const std::string &field,
                     int32_t &slotOffset,
                     int32_t &slotCount,
                     std::string &fieldStructPath)>
      fieldInfo;
};

// The slot layout `resolve` answers for, and the slot count of a struct path.
CLayoutSlotLayout cLayoutSlotLayoutOf(
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolve);
std::function<int32_t(const std::string &)>
cLayoutSlotCountOf(const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolve);

// Copies the slot struct `structPath` whose virtual address is in the local `slotAddressLocal` into the C-layout
// struct `destination` (described by `layout`), field by field.
bool emitCLayoutFromSlots(std::vector<IrInstruction> &instructions,
                          const CLayoutSlotLayout &slots,
                          const std::string &structPath,
                          const CLayoutStructInfo &layout,
                          const LocalInfo &destination,
                          int32_t slotAddressLocal,
                          std::string &error);

// Copies the C-layout struct `source` into the slot struct `structPath` at the virtual address in `slotAddressLocal`,
// setting its marker slots.
bool emitSlotsFromCLayout(std::vector<IrInstruction> &instructions,
                          const CLayoutSlotLayout &slots,
                          const std::string &structPath,
                          const CLayoutStructInfo &layout,
                          const LocalInfo &source,
                          int32_t slotAddressLocal,
                          const std::function<int32_t(const std::string &)> &slotCountOf,
                          std::string &error);

// An element `arg` of the struct `structPath` that holds C bytes (a C-layout local or field, a call result or a
// `Type{...}`), stored into the slot struct whose virtual address is in `destinationLocal`. Nothing when `arg` is not
// such a value or the option is off.
std::optional<bool> tryEmitCLayoutValueIntoSlots(
    const CLayoutSlotLayout &slots,
    const std::function<int32_t(const std::string &)> &slotCountOf,
    const HirExprView &arg,
    const std::string &structPath,
    const LocalMap &locals,
    int32_t &nextLocal,
    int32_t destinationLocal,
    std::vector<IrInstruction> &instructions,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    std::string &error);

} // namespace primec::ir_lowerer
