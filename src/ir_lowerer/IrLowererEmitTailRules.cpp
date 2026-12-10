#include "IrLowererEmitTailRules.h"

#include <string_view>

#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/ir_lowerer/IrLowererBindingTransformHelpers.h"
#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSemanticProductTargetAdapters.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererStructTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

std::optional<bool> tryEmitSoaCountRule(const Expr &inlineDispatchExpr,
                                        const std::string &inlineDispatchRawPath,
                                        const LocalMap &localsIn,
                                        const EmitTailRuleContext &ctx) {
  [[maybe_unused]] auto &tailDispatchHelpers = ctx.helpers;
  [[maybe_unused]] const SemanticProgram *semanticProgram = ctx.semanticProgram;
  [[maybe_unused]] const SemanticProductIndex *tailDispatchSemanticIndexPtr = ctx.semanticIndex;
  [[maybe_unused]] IrFunction &function = ctx.function;
  [[maybe_unused]] std::string &error = ctx.error;
  [[maybe_unused]] const auto &defMap = ctx.defMap;
  [[maybe_unused]] const auto &emitExpr = ctx.emitExpr;
  [[maybe_unused]] const auto &inferExprKind = ctx.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = ctx.allocTempLocal;
  [[maybe_unused]] const auto &emitArrayIndexOutOfBounds = ctx.emitArrayIndexOutOfBounds;
  [[maybe_unused]] const auto &resolveExprPath = ctx.resolveExprPath;
  [[maybe_unused]] const auto &resolveStructTypeName = ctx.resolveStructTypeName;
  [[maybe_unused]] const auto &resolveStructSlotLayout = ctx.resolveStructSlotLayout;
  // The AST's own call name is already resolved by semantics to whichever definition actually applies, including a
  // same-path user override such as "/soa/count" that shadows the canonical "/std/collections/soa/count" helper. The
  // semantic-product lookups instead report a "surface match" fact that can name the canonical stdlib path even
  // when the AST already resolved to a distinct user definition, so a canonical fast path yields when a real
  // definition exists at the AST's own (non-canonical) call name or path.
  auto hasNonCanonicalSoaDefinition = [&](const std::string &canonicalPath) {
    auto isRealNonCanonical = [&](const std::string &path) {
      if (path.empty() || path == canonicalPath) {
        return false;
      }
      auto defIt = defMap.find(path);
      return defIt != defMap.end() && defIt->second != nullptr;
    };
    return isRealNonCanonical(inlineDispatchExpr.name()) ||
           isRealNonCanonical(inlineDispatchRawPath);
  };
  if (!inlineDispatchExpr.isMethodCall && inlineDispatchExpr.args().size() == 1 &&
      !hasNonCanonicalSoaDefinition(primec::collection_helpers::kCanonicalSoaCount) &&
      (inlineDispatchRawPath == primec::collection_helpers::kCanonicalSoaCount ||
       findSemanticProductDirectCallTarget(semanticProgram, inlineDispatchExpr) ==
           primec::collection_helpers::kCanonicalSoaCount)) {
    if (!emitExpr(inlineDispatchExpr.args().front(), localsIn)) {
      return false;
    }
    function.instructions.push_back({IrOpcode::PushI64, 2ull * IrSlotBytes});
    function.instructions.push_back({IrOpcode::AddI64, 0});
    function.instructions.push_back({IrOpcode::LoadIndirect, 0});
    return true;
  }
  if (inlineDispatchExpr.isMethodCall && inlineDispatchExpr.args().size() == 1 &&
      inlineDispatchExpr.args().front().kind() == Expr::Kind::Name &&
      [&]() {
        auto localIt = localsIn.find(inlineDispatchExpr.args().front().name());
        return localIt != localsIn.end() && localIt->second.isSoaVector;
      }() &&
      !hasNonCanonicalSoaDefinition(primec::collection_helpers::kCanonicalSoaCount) &&
      (inlineDispatchRawPath == "count" ||
       inlineDispatchRawPath == primec::collection_helpers::kCanonicalSoaCount ||
       findSemanticProductMethodCallTarget(semanticProgram, inlineDispatchExpr) ==
           primec::collection_helpers::kCanonicalSoaCount)) {
    if (!emitExpr(inlineDispatchExpr.args().front(), localsIn)) {
      return false;
    }
    function.instructions.push_back({IrOpcode::PushI64, 2ull * IrSlotBytes});
    function.instructions.push_back({IrOpcode::AddI64, 0});
    function.instructions.push_back({IrOpcode::LoadIndirect, 0});
    return true;
  }
  return std::nullopt;
}

std::optional<bool> tryEmitSoaElementRule(const Expr &inlineDispatchExpr,
                                          const std::string &inlineDispatchRawPath,
                                          const LocalMap &localsIn,
                                          const EmitTailRuleContext &ctx) {
  [[maybe_unused]] auto &tailDispatchHelpers = ctx.helpers;
  [[maybe_unused]] const SemanticProgram *semanticProgram = ctx.semanticProgram;
  [[maybe_unused]] const SemanticProductIndex *tailDispatchSemanticIndexPtr = ctx.semanticIndex;
  [[maybe_unused]] IrFunction &function = ctx.function;
  [[maybe_unused]] std::string &error = ctx.error;
  [[maybe_unused]] const auto &defMap = ctx.defMap;
  [[maybe_unused]] const auto &emitExpr = ctx.emitExpr;
  [[maybe_unused]] const auto &inferExprKind = ctx.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = ctx.allocTempLocal;
  [[maybe_unused]] const auto &emitArrayIndexOutOfBounds = ctx.emitArrayIndexOutOfBounds;
  [[maybe_unused]] const auto &resolveExprPath = ctx.resolveExprPath;
  [[maybe_unused]] const auto &resolveStructTypeName = ctx.resolveStructTypeName;
  [[maybe_unused]] const auto &resolveStructSlotLayout = ctx.resolveStructSlotLayout;
  // The AST's own call name is already resolved by semantics to whichever definition actually applies, including a
  // same-path user override such as "/soa/count" that shadows the canonical "/std/collections/soa/count" helper. The
  // semantic-product lookups instead report a "surface match" fact that can name the canonical stdlib path even
  // when the AST already resolved to a distinct user definition, so a canonical fast path yields when a real
  // definition exists at the AST's own (non-canonical) call name or path.
  auto hasNonCanonicalSoaDefinition = [&](const std::string &canonicalPath) {
    auto isRealNonCanonical = [&](const std::string &path) {
      if (path.empty() || path == canonicalPath) {
        return false;
      }
      auto defIt = defMap.find(path);
      return defIt != defMap.end() && defIt->second != nullptr;
    };
    return isRealNonCanonical(inlineDispatchExpr.name()) ||
           isRealNonCanonical(inlineDispatchRawPath);
  };
  if (!inlineDispatchExpr.isMethodCall && inlineDispatchExpr.args().size() == 2 &&
      !hasNonCanonicalSoaDefinition(primec::collection_helpers::kCanonicalSoaGet) &&
      !hasNonCanonicalSoaDefinition(primec::collection_helpers::kCanonicalSoaRef) &&
      (inlineDispatchRawPath == primec::collection_helpers::kCanonicalSoaGet ||
       inlineDispatchRawPath == primec::collection_helpers::kCanonicalSoaRef ||
       findSemanticProductDirectCallTarget(semanticProgram, inlineDispatchExpr) ==
           primec::collection_helpers::kCanonicalSoaGet ||
       findSemanticProductDirectCallTarget(semanticProgram, inlineDispatchExpr) ==
           primec::collection_helpers::kCanonicalSoaRef)) {
    const bool returnsReference =
        inlineDispatchRawPath == primec::collection_helpers::kCanonicalSoaRef ||
        findSemanticProductDirectCallTarget(semanticProgram, inlineDispatchExpr) ==
            primec::collection_helpers::kCanonicalSoaRef;
    const auto targetInfo =
        ir_lowerer::resolveArrayVectorAccessTargetInfo(inlineDispatchExpr.args().front(),
                                                       localsIn,
                                                       {},
                                                       semanticProgram,
                                                       tailDispatchSemanticIndexPtr);
    const int32_t storagePtrLocal = allocTempLocal();
    if (!emitExpr(inlineDispatchExpr.args().front(), localsIn)) {
      return false;
    }
    function.instructions.push_back({IrOpcode::PushI64, IrSlotBytes});
    function.instructions.push_back({IrOpcode::AddI64, 0});
    function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(storagePtrLocal)});
    const int32_t indexLocal = allocTempLocal();
    if (!emitExpr(inlineDispatchExpr.args()[1], localsIn)) {
      return false;
    }
    function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal)});
    // targetInfo.elemSlotCount reflects the SoaVector<T> local's own
    // slot metadata, not the element type T's slot count, so it is
    // almost always 0/1 here even when T is a multi-slot struct.
    // Resolve T's real slot count via the "storage" field's template
    // argument (SoaVector<T>.storage : SoaColumn<T>) so indexing into
    // the backing buffer uses T's actual per-element stride.
    int32_t elementSlotCount = targetInfo.elemSlotCount > 0 ? targetInfo.elemSlotCount : 1;
    std::string soaContainerStructTypeName = targetInfo.structTypeName;
    if (soaContainerStructTypeName.empty() &&
        inlineDispatchExpr.args().front().kind() == Expr::Kind::Name) {
      auto receiverLocalIt = localsIn.find(inlineDispatchExpr.args().front().name());
      if (receiverLocalIt != localsIn.end()) {
        soaContainerStructTypeName = receiverLocalIt->second.structTypeName;
      }
    }
    // Walk SoaVector<T>.storage (: SoaColumn<T>) -> SoaColumn<T>.data
    // (: Pointer<uninitialized<T>>) to recover T's own struct path, since
    // after monomorphization these field bindings carry already-specialized
    // type names rather than template-argument text.
    auto resolveFieldStructPath = [&](const std::string &ownerStructPath,
                                      const std::string &fieldName,
                                      std::string &fieldStructPathOut) {
      auto ownerDefIt = defMap.find(ownerStructPath);
      if (ownerDefIt == defMap.end() || ownerDefIt->second == nullptr) {
        return false;
      }
      for (const auto &fieldExpr : ownerDefIt->second->statements) {
        if (!fieldExpr.isBinding || fieldExpr.name() != fieldName) {
          continue;
        }
        std::string fieldTypeName;
        std::vector<std::string> fieldTemplateArgs;
        if (!ir_lowerer::extractFirstBindingTypeTransform(
                fieldExpr, fieldTypeName, fieldTemplateArgs)) {
          return false;
        }
        if (fieldTemplateArgs.empty()) {
          // Already-specialized field type (e.g. SoaColumn__tHASH).
          fieldStructPathOut = fieldTypeName;
          if (!fieldStructPathOut.empty() && fieldStructPathOut.front() != '/') {
            fieldStructPathOut.insert(fieldStructPathOut.begin(), '/');
          }
          return !fieldStructPathOut.empty();
        }
        return resolveStructTypeName(
            ir_lowerer::trimTemplateTypeText(fieldTemplateArgs.front()), "", fieldStructPathOut);
      }
      return false;
    };
    if (targetInfo.elemKind == LocalInfo::ValueKind::Unknown &&
        !soaContainerStructTypeName.empty()) {
      std::string columnStructPath;
      if (resolveFieldStructPath(soaContainerStructTypeName, "storage", columnStructPath)) {
        auto columnDefIt = defMap.find(columnStructPath);
        if (columnDefIt != defMap.end() && columnDefIt->second != nullptr) {
          for (const auto &fieldExpr : columnDefIt->second->statements) {
            if (!fieldExpr.isBinding || fieldExpr.name() != "data") {
              continue;
            }
            std::string dataTypeName;
            std::vector<std::string> dataTemplateArgs;
            if (ir_lowerer::extractFirstBindingTypeTransform(
                    fieldExpr, dataTypeName, dataTemplateArgs) &&
                dataTemplateArgs.size() == 1) {
              std::string elementTypeText = dataTemplateArgs.front();
              ir_lowerer::extractTopLevelUninitializedTypeText(elementTypeText, elementTypeText);
              std::string elementStructPath;
              if (resolveStructTypeName(
                      ir_lowerer::trimTemplateTypeText(elementTypeText), "", elementStructPath)) {
                ir_lowerer::StructSlotLayoutInfo elementLayout;
                if (resolveStructSlotLayout(elementStructPath, elementLayout) &&
                    elementLayout.totalSlots > 0) {
                  elementSlotCount = elementLayout.totalSlots;
                }
              }
            }
            break;
          }
        }
      }
    }
    ir_lowerer::emitArrayVectorAccessLoad(
        "at",
        storagePtrLocal,
        indexLocal,
        inferExprKind(inlineDispatchExpr.args()[1], localsIn),
        true,
        1,
        elementSlotCount,
        !returnsReference && targetInfo.elemKind != LocalInfo::ValueKind::Unknown,
        [&]() { return allocTempLocal(); },
        [&]() { emitArrayIndexOutOfBounds(); },
        [&]() { return function.instructions.size(); },
        [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
        [&](size_t indexToPatch, uint64_t target) {
          function.instructions[indexToPatch].imm = target;
        });
    return true;
  }
  return std::nullopt;
}

std::optional<bool> tryEmitInternalSoaMetadataRule(const Expr &inlineDispatchExpr,
                                                   const LocalMap &localsIn,
                                                   const EmitTailRuleContext &ctx) {
  [[maybe_unused]] auto &tailDispatchHelpers = ctx.helpers;
  [[maybe_unused]] const SemanticProgram *semanticProgram = ctx.semanticProgram;
  [[maybe_unused]] const SemanticProductIndex *tailDispatchSemanticIndexPtr = ctx.semanticIndex;
  [[maybe_unused]] IrFunction &function = ctx.function;
  [[maybe_unused]] std::string &error = ctx.error;
  [[maybe_unused]] const auto &defMap = ctx.defMap;
  [[maybe_unused]] const auto &emitExpr = ctx.emitExpr;
  [[maybe_unused]] const auto &inferExprKind = ctx.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = ctx.allocTempLocal;
  [[maybe_unused]] const auto &emitArrayIndexOutOfBounds = ctx.emitArrayIndexOutOfBounds;
  [[maybe_unused]] const auto &resolveExprPath = ctx.resolveExprPath;
  [[maybe_unused]] const auto &resolveStructTypeName = ctx.resolveStructTypeName;
  [[maybe_unused]] const auto &resolveStructSlotLayout = ctx.resolveStructSlotLayout;
  auto metadataLeaf = [](const Expr &callExpr) {
    std::string path = callExpr.name();
    if (path.find('/') == std::string::npos && !callExpr.namespacePrefix().empty()) {
      path =
          callExpr.namespacePrefix() == "/" ? "/" + path : callExpr.namespacePrefix() + "/" + path;
    }
    const size_t leafStart = path.find_last_of('/');
    std::string leaf = leafStart == std::string::npos ? path : path.substr(leafStart + 1);
    const size_t generatedSuffix = leaf.find("__");
    if (generatedSuffix != std::string::npos) {
      leaf.erase(generatedSuffix);
    }
    if (leaf == "field_count" || leaf == "field_capacity") {
      return leaf;
    }
    return std::string{};
  }(inlineDispatchExpr);
  if (metadataLeaf.empty() || inlineDispatchExpr.args().size() != 1) {
    return std::nullopt;
  }
  auto normalizeInternalSoaType = [](std::string typeText) {
    typeText = ir_lowerer::trimTemplateTypeText(typeText);
    for (std::string_view wrapper : {"Reference<", "Pointer<"}) {
      if (typeText.rfind(wrapper, 0) == 0 && typeText.size() > wrapper.size() &&
          typeText.back() == '>') {
        typeText = ir_lowerer::trimTemplateTypeText(
            typeText.substr(wrapper.size(), typeText.size() - wrapper.size() - 1));
        break;
      }
    }
    const size_t templateStart = typeText.find('<');
    if (templateStart != std::string::npos) {
      typeText.erase(templateStart);
    }
    const size_t leafStart = typeText.find_last_of('/');
    const size_t suffixStart =
        typeText.find("__", leafStart == std::string::npos ? 0 : leafStart + 1);
    if (suffixStart != std::string::npos) {
      typeText.erase(suffixStart);
    }
    return typeText;
  };
  auto isInternalSoaType = [&](const std::string &typeText) {
    const std::string normalized = normalizeInternalSoaType(typeText);
    return normalized == collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                                      collection_paths::kSoaColumnTypeName) ||
           normalized == collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                                      "SoaFieldView");
  };
  const Expr &receiverExpr = inlineDispatchExpr.args().front();
  auto classifyInternalReceiverFromSemanticFacts = [&]() -> std::optional<bool> {
    if (semanticProgram == nullptr || tailDispatchSemanticIndexPtr == nullptr) {
      return std::nullopt;
    }
    if (const auto *queryFact = ir_lowerer::findSemanticProductQueryFact(
            semanticProgram, *tailDispatchSemanticIndexPtr, inlineDispatchExpr);
        queryFact != nullptr) {
      return isInternalSoaType(tailDispatchHelpers.resolveSemanticReceiverTypeText(
          queryFact->receiverBindingTypeText, queryFact->receiverBindingTypeTextId));
    }
    return std::nullopt;
  };
  bool hasInternalReceiver = false;
  if (const std::optional<bool> semanticInternalReceiver =
          classifyInternalReceiverFromSemanticFacts();
      semanticInternalReceiver.has_value()) {
    hasInternalReceiver = *semanticInternalReceiver;
  } else if (receiverExpr.kind() == Expr::Kind::Name) {
    auto localIt = localsIn.find(receiverExpr.name());
    hasInternalReceiver =
        localIt != localsIn.end() && isInternalSoaType(localIt->second.structTypeName);
  }
  if (!hasInternalReceiver) {
    return std::nullopt;
  }
  if (!emitExpr(receiverExpr, localsIn)) {
    return false;
  }
  const uint64_t slotOffset = metadataLeaf == "field_capacity" ? IrSlotBytes * 2 : IrSlotBytes;
  function.instructions.push_back({IrOpcode::PushI64, slotOffset});
  function.instructions.push_back({IrOpcode::AddI64, 0});
  function.instructions.push_back({IrOpcode::LoadIndirect, 0});
  return true;
}

std::optional<bool> tryEmitVectorIndexedAccessRule(const Expr &inlineDispatchExpr,
                                                   const LocalMap &localsIn,
                                                   const EmitTailRuleContext &ctx) {
  [[maybe_unused]] auto &tailDispatchHelpers = ctx.helpers;
  [[maybe_unused]] const SemanticProgram *semanticProgram = ctx.semanticProgram;
  [[maybe_unused]] const SemanticProductIndex *tailDispatchSemanticIndexPtr = ctx.semanticIndex;
  [[maybe_unused]] IrFunction &function = ctx.function;
  [[maybe_unused]] std::string &error = ctx.error;
  [[maybe_unused]] const auto &defMap = ctx.defMap;
  [[maybe_unused]] const auto &emitExpr = ctx.emitExpr;
  [[maybe_unused]] const auto &inferExprKind = ctx.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = ctx.allocTempLocal;
  [[maybe_unused]] const auto &emitArrayIndexOutOfBounds = ctx.emitArrayIndexOutOfBounds;
  [[maybe_unused]] const auto &resolveExprPath = ctx.resolveExprPath;
  [[maybe_unused]] const auto &resolveStructTypeName = ctx.resolveStructTypeName;
  [[maybe_unused]] const auto &resolveStructSlotLayout = ctx.resolveStructSlotLayout;
  if (inlineDispatchExpr.kind() != Expr::Kind::Call || inlineDispatchExpr.args().size() != 2) {
    return std::nullopt;
  }
  std::string accessName;
  const std::string resolvedAccessPath = resolveExprPath(inlineDispatchExpr);
  if (!(getBuiltinArrayAccessName(inlineDispatchExpr, accessName) ||
        resolveVectorHelperAliasName(inlineDispatchExpr, accessName) ||
        (resolvedAccessPath == primec::collection_helpers::kCanonicalVectorAt &&
         (accessName = "at", true)) ||
        (resolvedAccessPath == primec::collection_helpers::kCanonicalVectorAtUnsafe &&
         (accessName = "at_unsafe", true)))) {
    return std::nullopt;
  }
  if (accessName != "at" && accessName != "at_unsafe") {
    return std::nullopt;
  }
  const auto targetInfo =
      ir_lowerer::resolveArrayVectorAccessTargetInfo(inlineDispatchExpr.args().front(),
                                                     localsIn,
                                                     {},
                                                     semanticProgram,
                                                     tailDispatchSemanticIndexPtr);
  if (!targetInfo.isArrayOrVectorTarget || !targetInfo.isVectorTarget) {
    return std::nullopt;
  }
  if (inlineDispatchExpr.isMethodCall) {
    const std::string methodResolvedPath =
        findSemanticProductMethodCallTarget(semanticProgram, inlineDispatchExpr);
    const Definition *methodCallee =
        tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(inlineDispatchExpr);
    if (!methodResolvedPath.empty() && methodCallee != nullptr &&
        (!methodCallee->statements.empty() || methodCallee->hasReturnStatement ||
         methodCallee->returnExpr.has_value())) {
      return std::nullopt;
    }
    if (!methodResolvedPath.empty() &&
        !semanticKeyValueAccessHelperKeepsBuiltinReturn(semanticProgram, methodResolvedPath)) {
      return std::nullopt;
    }
  } else {
    // A same-path user definition overriding the canonical
    // /std/collections/vector/at(_unsafe) direct-call helper must
    // win over the builtin indexed-access fast path below, exactly
    // like the method-call form just above - otherwise a
    // struct-returning override's call sites get the builtin
    // scalar-element access pattern instead of the user's own
    // body, corrupting the IR for any subsequent struct handling
    // (see TODO-4804).
    std::string borrowedAccessName;
    const Definition *directCallee =
        tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(inlineDispatchExpr);
    // The stdlib's borrowed accessor has a body too, but reads the element like a builtin vector.
    if (directCallee != nullptr &&
        !ir_lowerer::borrowedVectorElementAccessName(directCallee->fullPath, borrowedAccessName) &&
        (!directCallee->statements.empty() || directCallee->hasReturnStatement ||
         directCallee->returnExpr.has_value())) {
      return std::nullopt;
    }
  }
  return ir_lowerer::emitArrayVectorIndexedAccess(
      accessName,
      inlineDispatchExpr.args().front(),
      inlineDispatchExpr.args()[1],
      localsIn,
      {},
      [&](const Expr &indexExpr, const ir_lowerer::LocalMap &indexLocals) {
        return inferExprKind(indexExpr, indexLocals);
      },
      [&]() { return allocTempLocal(); },
      [&](const Expr &nestedExpr, const ir_lowerer::LocalMap &nestedLocals) {
        return emitExpr(nestedExpr, nestedLocals);
      },
      [&]() { emitArrayIndexOutOfBounds(); },
      [&]() { return function.instructions.size(); },
      [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
      [&](size_t indexToPatch, uint64_t target) {
        function.instructions[indexToPatch].imm = target;
      },
      error,
      semanticProgram,
      tailDispatchSemanticIndexPtr);
}

} // namespace primec::ir_lowerer
