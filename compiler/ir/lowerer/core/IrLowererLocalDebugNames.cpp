#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererLocalDebugNames.h"
#include "core/IrLowererHirExprView.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace primec::ir_lowerer {
namespace {

constexpr int MaxNestedStructDepth = 16;

std::string wrapPointerType(LocalInfo::Kind kind, const std::string &inner) {
  if (kind == LocalInfo::Kind::Pointer) {
    return "Pointer<" + inner + ">";
  }
  if (kind == LocalInfo::Kind::Reference) {
    return "Reference<" + inner + ">";
  }
  return inner;
}

// The type the program wrote for a binding (`vector<i32>`, `Pointer<Point>`), empty without a declaration.
std::string declaredTypeText(HirExprPtr declaration) {
  std::string typeName;
  std::vector<std::string> templateArgs;
  if (declaration == nullptr || !extractFirstBindingTypeTransform(*declaration, typeName, templateArgs)) {
    return "";
  }
  if (!templateArgs.empty()) {
    typeName += "<";
    for (size_t i = 0; i < templateArgs.size(); ++i) {
      typeName += (i > 0 ? ", " : "") + templateArgs[i];
    }
    typeName += ">";
  }
  return typeName;
}

// The type text of a local: a struct by its path, a scalar by its name, else the type the program wrote. A builtin
// vector is named by what the program wrote (`vector<Bag>`): its struct path is an instance name without the
// element type, which the heap walk of a debugger needs.
std::string localTypeText(HirExprPtr declaration, const LocalInfo &info) {
  if (info.kind == LocalInfo::Kind::Vector) {
    const std::string declared = declaredTypeText(declaration);
    if (!declared.empty()) {
      return declared;
    }
  }
  if (!info.structTypeName.empty()) {
    return wrapPointerType(info.kind, info.structTypeName);
  }
  const std::string scalar = typeNameForValueKind(info.valueKind);
  if ((info.kind == LocalInfo::Kind::Value || info.kind == LocalInfo::Kind::Pointer ||
       info.kind == LocalInfo::Kind::Reference) &&
      !scalar.empty()) {
    return wrapPointerType(info.kind, scalar);
  }
  return declaredTypeText(declaration);
}

void addSlot(IrFunction &function, int32_t slot, std::string name, std::string typeName) {
  if (slot < 0) {
    return;
  }
  function.localDebugSlots.push_back({static_cast<uint32_t>(slot), std::move(name), std::move(typeName)});
}

// A struct block at frame slot `base`: its header slot, then the slots of its fields in layout order.
void addStructBlock(IrFunction &function,
                    const std::string &name,
                    const std::string &structPath,
                    int32_t base,
                    const ResolveStructSlotLayoutFn &resolveStructSlotLayout,
                    int depth) {
  addSlot(function, base, name, structPath);
  StructSlotLayoutInfo layout;
  if (depth >= MaxNestedStructDepth || !resolveStructSlotLayout(structPath, layout)) {
    return;
  }
  for (const StructSlotFieldInfo &field : layout.fields) {
    const std::string fieldName = name + "." + field.name;
    const int32_t slot = base + field.slotOffset;
    StructSlotLayoutInfo nested;
    if (!field.structPath.empty() && depth + 1 < MaxNestedStructDepth &&
        resolveStructSlotLayout(field.structPath, nested) && !nested.fields.empty()) {
      addStructBlock(function, fieldName, field.structPath, slot, resolveStructSlotLayout, depth + 1);
      continue;
    }
    std::string typeName = !field.structPath.empty() ? field.structPath : typeNameForValueKind(field.valueKind);
    addSlot(function, slot, fieldName, std::move(typeName));
    for (int32_t extra = 1; extra < field.slotCount; ++extra) {
      addSlot(function, slot + extra, fieldName + "#" + std::to_string(extra), "u64");
    }
  }
}

// The frame slot a statement made into the address of its own block: the `AddressOfLocal` the binding stores into
// the local's slot. -1 when the local only holds the address of a block that lives elsewhere.
int32_t ownedBlockBase(const IrFunction &function, size_t firstInstruction, int32_t localSlot) {
  for (size_t i = firstInstruction; i + 1 < emittedInstructionCount(function); ++i) {
    const IrInstruction &address = instructionAt(function, i);
    const IrInstruction &store = instructionAt(function, i + 1);
    if (address.op == IrOpcode::AddressOfLocal && store.op == IrOpcode::StoreLocal &&
        static_cast<int32_t>(store.imm) == localSlot) {
      return static_cast<int32_t>(address.imm);
    }
  }
  return -1;
}

} // namespace

void recordBindingDebugSlots(IrFunction &function,
                             const HirExprView &stmt,
                             const LocalMap &locals,
                             size_t firstInstruction,
                             const ResolveStructSlotLayoutFn &resolveStructSlotLayout) {
  const auto found = locals.find(stmt.name());
  if (found == locals.end() || stmt.name().empty()) {
    return;
  }
  const LocalInfo &info = found->second;
  if (!info.structTypeName.empty() && info.kind == LocalInfo::Kind::Value) {
    const int32_t base = ownedBlockBase(function, firstInstruction, info.index);
    if (base >= 0 && resolveStructSlotLayout) {
      addStructBlock(function, stmt.name(), info.structTypeName, base, resolveStructSlotLayout, 0);
      addSlot(function, info.index, "", hiddenSlotType(1, "address of " + stmt.name()));
      return;
    }
    // The local holds the address of a block that lives elsewhere.
    addSlot(function, info.index, stmt.name(), "Reference<" + info.structTypeName + ">");
    return;
  }
  addSlot(function, info.index, stmt.name(), localTypeText(HirExprPtr(stmt), info));
}

void recordInlinedBodySlots(IrFunction &function,
                            const std::string &calleePath,
                            int32_t firstSlot,
                            int32_t endSlot) {
  if (firstSlot < 0 || endSlot <= firstSlot) {
    return;
  }
  addSlot(function,
          firstSlot,
          "",
          inlinedBodySlotType(static_cast<uint32_t>(endSlot - firstSlot), calleePath));
}

void recordInlinedParameterSlots(IrFunction &function,
                                 const std::string &calleePath,
                                 const HirExprViewRange &callParams,
                                 const LocalMap &calleeLocals,
                                 int32_t firstSlot) {
  if (calleePath.rfind("/std/", 0) == 0) {
    return;
  }
  const size_t leafStart = calleePath.find_last_of('/');
  const std::string calleeName = leafStart == std::string::npos ? calleePath : calleePath.substr(leafStart + 1);
  for (const HirExprView param : callParams) {
    const auto found = calleeLocals.find(param.name());
    if (found == calleeLocals.end() || found->second.index < firstSlot || param.name().empty()) {
      continue;
    }
    recordParameterDebugSlot(
        function, calleeName + "." + param.name(), HirExprPtr(param), found->second);
  }
}

void recordStatementTemporarySlots(IrFunction &function,
                                   size_t firstEntry,
                                   int32_t firstSlot,
                                   int32_t endSlot) {
  if (firstSlot < 0 || endSlot <= firstSlot) {
    return;
  }
  std::vector<bool> covered(static_cast<size_t>(endSlot - firstSlot), false);
  for (size_t i = firstEntry; i < function.localDebugSlots.size(); ++i) {
    const IrLocalDebugSlot &slot = function.localDebugSlots[i];
    const uint32_t count = std::max<uint32_t>(inlinedBodySlotCount(slot), 1);
    for (uint32_t offset = 0; offset < count; ++offset) {
      const int64_t index = static_cast<int64_t>(slot.slotIndex) + offset - firstSlot;
      if (index >= 0 && index < static_cast<int64_t>(covered.size())) {
        covered[static_cast<size_t>(index)] = true;
      }
    }
  }
  for (size_t i = 0; i < covered.size();) {
    if (covered[i]) {
      ++i;
      continue;
    }
    size_t end = i;
    while (end < covered.size() && !covered[end]) {
      ++end;
    }
    addSlot(function,
            firstSlot + static_cast<int32_t>(i),
            "",
            hiddenSlotType(static_cast<uint32_t>(end - i), "statement temporary"));
    i = end;
  }
}

void recordParameterDebugSlot(IrFunction &function,
                              const std::string &name,
                              HirExprPtr declaration,
                              const LocalInfo &info) {
  if (name.empty()) {
    return;
  }
  if (!info.structTypeName.empty() && info.kind == LocalInfo::Kind::Value) {
    // A struct parameter arrives as the address of the caller's block.
    addSlot(function, info.index, name, "Reference<" + info.structTypeName + ">");
    return;
  }
  addSlot(function, info.index, name, localTypeText(declaration, info));
}

} // namespace primec::ir_lowerer
