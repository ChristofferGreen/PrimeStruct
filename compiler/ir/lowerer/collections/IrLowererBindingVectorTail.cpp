#include "core/IrLowererFunctionEmitter.h"
#include "collections/IrLowererBindingVectorTail.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>

#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

bool lowerBuiltinVectorBindingTail(const HirExprView &stmt,
                                   const HirExprView &init,
                                   const HirExprView &bindingTypeExpr,
                                   LocalInfo &info,
                                   const LocalMap &locals,
                                   bool initMakesFreshVector,
                                   int32_t &nextLocal,
                                   std::vector<IrInstruction> &instructions,
                                   LowerSetupStageState &setupStage,
                                   const BuiltinVectorBindingServices &services,
                                   std::string &error) {
  // The element struct of a `vector<T>` binding, when `T` is a struct.
  std::string vectorElementStructPath;
  bool vectorElementTypeFound = false;
  bool vectorElementPackedBytes = info.valueKind == LocalInfo::ValueKind::UInt8;
  if (info.kind == LocalInfo::Kind::Vector && !info.isSoaVector) {
    // The declared type, or the one semantics inferred for a binding without one.
    for (const auto &transform : bindingTypeExpr.transforms()) {
      if (transform.templateArgs.size() == 1 &&
          normalizeCollectionBindingTypeName(transform.name) == "vector") {
        // A struct, a builtin vector ("/vector<E>") or a scalar; another collection has no
        // known element copy.
        vectorElementPackedBytes = vectorElementPackedBytes ||
                                   trimTemplateTypeText(transform.templateArgs.front()) == "u8";
        vectorElementTypeFound = ir_lowerer::resolveBuiltinVectorElementStructPath(
            transform.templateArgs.front(),
            stmt.namespacePrefix(),
            [&](const std::string &typeName,
                const std::string &namespacePrefix,
                std::string &pathOut) {
              return services.resolveStructTypeName(typeName, namespacePrefix, pathOut);
            },
            vectorElementStructPath);
        break;
      }
    }
  }
  // A mutable `vector<T>` binding initialized from another vector local, a field or an element
  // of a vector of vectors owns a copy of its elements (docs/spec/value-lifecycle.md, Copies);
  // a read-only one stays a view of it, unless the place is in a vector temporary that ends with the
  // statement.
  bool copiedNamedVector = false;
  if (vectorElementTypeFound && info.isMutable && !setupStage.fileScopeStack.empty() &&
      init.kind() == HirExprKind::Name) {
    const auto sourceIt = locals.find(init.name());
    copiedNamedVector = sourceIt != locals.end() &&
                        sourceIt->second.kind == LocalInfo::Kind::Vector &&
                        !sourceIt->second.isSoaVector;
  } else if (vectorElementTypeFound &&
             (info.isMutable || services.isPlaceInStatementVectorTemporary(init, locals)) &&
             !setupStage.fileScopeStack.empty() && init.kind() == HirExprKind::Call &&
             (init.isFieldAccess || ir_lowerer::isElementAccessCopySourceExpr(init)) &&
             !services.isTemporaryStructCopySource(init, locals)) {
    copiedNamedVector = true;
  }
  if (copiedNamedVector) {
    constexpr int32_t VectorRecordSlots = 5;
    const int32_t recordBaseLocal = nextLocal;
    nextLocal += VectorRecordSlots;
    if (!services.emitStructCopySlots(recordBaseLocal, info.index, VectorRecordSlots)) {
      return false;
    }
    const int32_t recordPtrLocal = services.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(recordBaseLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(recordPtrLocal));
    if (!ir_lowerer::emitBuiltinVectorCopyFromPtrs(
            recordPtrLocal,
            info.index,
            vectorElementStructPath,
            [&](const std::string &path) -> HirDefinitionPtr {
              auto copyIt = services.defMap.find(path + "/Copy");
              return copyIt == services.defMap.end() ? nullptr : copyIt->second;
            },
            [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
              return services.resolveStructSlotLayout(path, layoutOut);
            },
            [&]() { return services.allocTempLocal(); },
            instructions,
            locals,
            services.emitInlineDefinitionCall,
            error,
            vectorElementPackedBytes)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(recordPtrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
  }
  // A builtin vector local that owns its record destroys its elements and frees its buffer
  // at scope end, like an owning stdlib vector local (docs/spec/value-lifecycle.md).
  if (copiedNamedVector || initMakesFreshVector) {
    std::string elementStructPath;
    if (!vectorElementStructPath.empty() &&
        ir_lowerer::structNeedsDestroyHelpers(
            vectorElementStructPath,
            [&](const std::string &path) {
              return ir_lowerer::findStackDestroyHelper(services.defMap, path);
            },
            [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
              return services.resolveStructSlotLayout(path, layoutOut);
            })) {
      elementStructPath = vectorElementStructPath;
    }
    info.dropFlagLocal = services.allocTempLocal();
    ir_lowerer::emitSetI32Local(instructions, info.dropFlagLocal, 1);
    LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, elementStructPath};
    entry.builtinVectorElementSlots = std::max<int32_t>(1, info.vectorStructElementSlotCount);
    if (vectorElementTypeFound) {
      entry.builtinVectorElementCopyPath = vectorElementStructPath;
    } else if (info.valueKind != LocalInfo::ValueKind::Unknown && info.structTypeName.empty() &&
               info.vectorStructElementSlotCount == 0) {
      // A vector of scalars whose type text names no element.
      entry.builtinVectorElementCopyPath = std::string{};
    }
    info.vectorElementLifecyclePath = entry.builtinVectorElementCopyPath;
    setupStage.dropEntries.push_back(std::move(entry));
    setupStage.fileScopeStack.back().push_back(
        -static_cast<int32_t>(setupStage.dropEntries.size()));
  }
  return true;
}

} // namespace primec::ir_lowerer
