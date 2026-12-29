#include "core/IrLowererFunctionEmitter.h"
#include "emit/IrLowererEmitTailCallDispatch.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "collections/IrLowererCollectionTypeNames.h"

#include <string>
#include <vector>

#include "primec/support/StdlibCollectionPaths.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererCallHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

// The key-value helper spellings (`insert`, `count`, canonical and explicit helper paths) are rewritten to the form
// the later rules match, in this order.
void rewriteKeyValueHelperSpellings(HirRewriteChain &call,
                                    const LocalMap &localsIn,
                                    TailDispatchContext &tailDispatchHelpers) {
  if (HirBuiltExpr rewritten;
      tailDispatchHelpers.rewriteSameFamilyKeyValueCountExpr(call.view(), rewritten, localsIn)) {
    call.replace(std::move(rewritten));
  }
  if (HirBuiltExpr rewritten;
      tailDispatchHelpers.rewriteCanonicalKeyValueHelperForExperimentalReceiverExpr(
          call.view(), rewritten, localsIn)) {
    call.replace(std::move(rewritten));
  }
  if (HirBuiltExpr rewritten; tailDispatchHelpers.rewriteExplicitKeyValueHelperBuiltinExpr(
          call.view(), rewritten, localsIn)) {
    call.replace(std::move(rewritten));
  }
  if (HirBuiltExpr rewritten; tailDispatchHelpers.rewriteCanonicalKeyValueHelperDefinitionExpr(
          call.view(), rewritten, localsIn)) {
    call.replace(std::move(rewritten));
  }
}

// `count` and `capacity` of a vector, array or map receiver whose helper is a real definition: the definition is
// inlined.
std::optional<bool> tryEmitVectorMetadataHelperRule(const HirExprView &inlineDispatchExpr,
                                                    const LocalMap &localsIn,
                                                    const TailCallServices &services) {
  TailDispatchContext &tailDispatchHelpers = services.rules.helpers;
  const auto &defMap = services.rules.defMap;
  const auto &resolveExprPath = services.rules.resolveExprPath;
  const auto &emitInlineDefinitionCall = services.emitInlineDefinitionCall;
  if (!inlineDispatchExpr.isMethodCall && inlineDispatchExpr.args().size() == 1) {
    std::string vectorMetadataHelperName;
    const std::string vectorMetadataPath = resolveExprPath(inlineDispatchExpr);
    if ((resolveVectorHelperAliasName(inlineDispatchExpr, vectorMetadataHelperName) &&
         (vectorMetadataHelperName == "count" || vectorMetadataHelperName == "capacity")) ||
        (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCount &&
         (vectorMetadataHelperName = "count", true)) ||
        (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCapacity &&
         (vectorMetadataHelperName = "capacity", true))) {
      HirDefinitionPtr directVectorMetadataCallee =
          tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(inlineDispatchExpr);
      if (directVectorMetadataCallee == nullptr) {
        auto directDefIt = defMap.find(vectorMetadataPath);
        if (directDefIt != defMap.end()) {
          directVectorMetadataCallee = directDefIt->second;
        }
      }
      if (directVectorMetadataCallee != nullptr &&
          inlineDispatchExpr.args().front().kind() == HirExprKind::Call) {
        if (!emitInlineDefinitionCall(
                inlineDispatchExpr, *directVectorMetadataCallee, localsIn, true)) {
          return false;
        }
        return true;
      }
      if (directVectorMetadataCallee != nullptr &&
          !directVectorMetadataCallee->parameters.empty()) {
        std::string receiverTypeName;
        std::vector<std::string> receiverTemplateArgs;
        if (ir_lowerer::extractFirstBindingTypeTransform(
                directVectorMetadataCallee->parameters.front(),
                receiverTypeName,
                receiverTemplateArgs) &&
            (ir_lowerer::normalizeCollectionBindingTypeName(receiverTypeName) == "map" ||
             ir_lowerer::normalizeCollectionBindingTypeName(receiverTypeName) == "vector" ||
             ir_lowerer::isBuiltinCollectionTypeName(receiverTypeName, "array"))) {
          if (!emitInlineDefinitionCall(
                  inlineDispatchExpr, *directVectorMetadataCallee, localsIn, true)) {
            return false;
          }
          return true;
        }
      }
    }
  }
  return std::nullopt;
}

// A call whose callee is a definition (direct helper or method) is inlined, unless it is one of the builtin count
// and capacity calls.
std::optional<bool> tryEmitInlineCallDispatchRule(const HirExprView &inlineDispatchExpr,
                                                  const LocalMap &localsIn,
                                                  const TailCallServices &services) {
  TailDispatchContext &tailDispatchHelpers = services.rules.helpers;
  std::string &error = services.rules.error;
  const bool hasEntryArgs = services.hasEntryArgs;
  const std::string &entryArgsName = services.entryArgsName;
  const auto &resolveMethodCallDefinition = services.resolveMethodCallDefinition;
  const auto &emitInlineDefinitionCall = services.emitInlineDefinitionCall;
  const auto &inferExprKind = services.rules.inferExprKind;
  const auto inlineDispatchResult = ir_lowerer::tryEmitInlineCallDispatchWithLocals(
      inlineDispatchExpr,
      localsIn,
      [&](const HirExprView &callExpr, const ir_lowerer::LocalMap &localMap) {
        return primec::ir_lowerer::isArrayCountCall(
            callExpr, localMap, hasEntryArgs, entryArgsName);
      },
      [&](const HirExprView &callExpr, const ir_lowerer::LocalMap &localMap) {
        return primec::ir_lowerer::isStringCountCall(callExpr, localMap);
      },
      [&](const HirExprView &callExpr, const ir_lowerer::LocalMap &localMap) {
        return primec::ir_lowerer::isVectorCapacityCall(callExpr, localMap);
      },
      [&](const HirExprView &callExpr, const ir_lowerer::LocalMap &localMap) {
        return resolveMethodCallDefinition(callExpr, localMap);
      },
      [&](const HirExprView &callExpr) {
        return tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(callExpr);
      },
      [&](const HirExprView &callExpr,
          const HirDefinitionView &callee,
          const ir_lowerer::LocalMap &localMap) {
        return emitInlineDefinitionCall(callExpr, callee, localMap, true);
      },
      error,
      [&](const HirExprView &candidateExpr, const ir_lowerer::LocalMap &localMap) {
        return inferExprKind(candidateExpr, localMap);
      });
  if (inlineDispatchResult == ir_lowerer::InlineCallDispatchResult::Emitted) {
    return true;
  }
  if (inlineDispatchResult == ir_lowerer::InlineCallDispatchResult::Error) {
    if (error.empty()) {
      if (inlineDispatchExpr.isMethodCall && hasHirPublishedFacts()) {
        const std::string semanticTarget = findHirMethodCallTarget(inlineDispatchExpr);
        if (!semanticTarget.empty()) {
          error =
              "semantic-product method-call target missing lowered definition: " + semanticTarget;
        }
      }
      if (error.empty()) {
        error = "inline dispatch failed without diagnostic: " + inlineDispatchExpr.name();
      }
    }
    return false;
  }
  return std::nullopt;
}

// `field_count` and `field_capacity` of the internal soa storage, after the native-tail rewrites.
std::optional<bool> tryEmitInternalSoaMetadataCall(const HirExprView &nativeTailExpr,
                                                   const LocalMap &localsIn,
                                                   const TailCallServices &services) {
  TailDispatchContext &tailDispatchHelpers = services.rules.helpers;
  IrFunction &function = services.rules.function;
  const auto &emitExpr = services.rules.emitExpr;
  const std::string metadataLeaf = tailDispatchHelpers.internalSoaMetadataCallLeaf(nativeTailExpr);
  if (metadataLeaf.empty() || nativeTailExpr.args().size() != 1 ||
      !tailDispatchHelpers.isInternalSoaMetadataReceiver(
          nativeTailExpr.args().front(), nativeTailExpr, localsIn)) {
    return std::nullopt;
  }
  if (!emitExpr(nativeTailExpr.args().front(), localsIn)) {
    return false;
  }
  const uint64_t slotOffset = metadataLeaf == "field_capacity" ? IrSlotBytes * 2 : IrSlotBytes;
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, slotOffset);
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::LoadIndirect, 0);
  return true;
}

// The builtin calls that have no definition: math, count, capacity, `at`, print and the map and string accessors.
std::optional<bool> tryEmitNativeCallTailRule(const HirExprView &nativeTailExpr,
                                              const LocalMap &localsIn,
                                              const TailCallServices &services) {
  TailDispatchContext &tailDispatchHelpers = services.rules.helpers;
  IrFunction &function = services.rules.function;
  std::string &error = services.rules.error;
  const bool hasEntryArgs = services.hasEntryArgs;
  const std::string &entryArgsName = services.entryArgsName;
  const auto &emitExpr = services.rules.emitExpr;
  const auto &inferExprKind = services.rules.inferExprKind;
  const auto &allocTempLocal = services.rules.allocTempLocal;
  const auto &emitArrayIndexOutOfBounds = services.rules.emitArrayIndexOutOfBounds;
  const auto &emitStringIndexOutOfBounds = services.emitStringIndexOutOfBounds;
  const auto &emitMapKeyNotFound = services.emitMapKeyNotFound;
  const auto &isEntryArgsName = services.isEntryArgsName;
  const auto &resolveStringTableTarget = services.resolveStringTableTarget;
  const size_t stringTableCount =
      services.stringTable.size() |
      (services.allowDynamicStrings ? DynamicStringTableFlag : size_t{0});
  const auto nativeTailResult = ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
      nativeTailExpr,
      localsIn,
      NativeCallTailDispatchHooks{
          .tryGetMathBuiltinName =
              [&](const HirExprView &callExpr, std::string &mathBuiltinName) {
                return tailDispatchHelpers.resolveCanonicalMathBuiltinName(callExpr,
                                                                           mathBuiltinName);
              },
          .isSupportedMathBuiltinName =
              [&](const std::string &mathBuiltinName) {
                return ir_lowerer::isSupportedMathBuiltinName(mathBuiltinName);
              },
          .isArrayCountCall =
              [&](const HirExprView &callExpr, const ir_lowerer::LocalMap &localMap) {
                return primec::ir_lowerer::isArrayCountCall(
                    callExpr, localMap, hasEntryArgs, entryArgsName);
              },
          .isVectorCapacityCall =
              [&](const HirExprView &callExpr, const ir_lowerer::LocalMap &localMap) {
                return primec::ir_lowerer::isVectorCapacityCall(callExpr, localMap);
              },
          .isStringCountCall =
              [&](const HirExprView &callExpr, const ir_lowerer::LocalMap &localMap) {
                return primec::ir_lowerer::isStringCountCall(callExpr, localMap);
              },
          .isEntryArgsName =
              [&](const HirExprView &targetExpr, const ir_lowerer::LocalMap &localMap) {
                return isEntryArgsName(targetExpr, localMap);
              },
          .resolveStringTableTarget =
              [&](const HirExprView &targetExpr,
                  const ir_lowerer::LocalMap &localMap,
                  int32_t &stringIndexOut,
                  size_t &lengthOut) {
                return resolveStringTableTarget(targetExpr, localMap, stringIndexOut, lengthOut);
              },
          .stringTableCount = stringTableCount,
          .emitExpr =
              [&](const HirExprView &valueExpr, const ir_lowerer::LocalMap &localMap) {
                return emitExpr(valueExpr, localMap);
              },
          .resolveCallCollectionPairTypeInfo =
              [&](const HirExprView &targetCallExpr,
                  ir_lowerer::CollectionPairTypeInfo &targetInfoOut) {
                targetInfoOut = ir_lowerer::resolveCollectionPairTypeInfo(
                    targetCallExpr,
                    localsIn,
                    [&](const HirExprView &keyValueTargetExpr,
                        ir_lowerer::CollectionPairTypeInfo &keyValueTargetInfoOut) {
                      return tailDispatchHelpers.inferCallKeyValueTargetInfo(
                          keyValueTargetExpr, keyValueTargetInfoOut, localsIn);
                    });
                return targetInfoOut.isKeyValueTarget;
              },
          .resolveCallArrayVectorAccessTargetInfo =
              [&](const HirExprView &targetCallExpr,
                  ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return ir_lowerer::resolveNativeTailArrayVectorTarget(
                    targetCallExpr, localsIn, services.arrayVector, targetInfoOut);
              },
          .tryGetPrintBuiltinName =
              [&](const HirExprView &callExpr, std::string &builtinName) {
                PrintBuiltin printBuiltin;
                if (!getPrintBuiltin(callExpr, printBuiltin)) {
                  return false;
                }
                builtinName = printBuiltin.name;
                return true;
              },
          .inferExprKind =
              [&](const HirExprView &lookupKeyExpr, const ir_lowerer::LocalMap &localMap) {
                return inferExprKind(lookupKeyExpr, localMap);
              },
          .allocTempLocal = [&]() { return allocTempLocal(); },
          .emitStringIndexOutOfBounds = [&]() { emitStringIndexOutOfBounds(); },
          .emitMapKeyNotFound = [&]() { emitMapKeyNotFound(); },
          .emitArrayIndexOutOfBounds = [&]() { emitArrayIndexOutOfBounds(); },
          .instructionCount =
              [&]() { return IrLowererFunctionEmitter(function.instructions).currentPosition(); },
          .emitInstruction =
              [&](IrOpcode op, uint64_t imm) {
                IrLowererFunctionEmitter(function.instructions).emit(op, imm);
              },
          .patchInstructionImm =
              [&](size_t instructionIndex, uint64_t imm) {
                patchJumpTarget(function, instructionIndex, static_cast<uint64_t>(imm));
              }},
      error);
  if (nativeTailResult == ir_lowerer::NativeCallTailDispatchResult::Emitted) {
    return true;
  }
  if (nativeTailResult == ir_lowerer::NativeCallTailDispatchResult::Error) {
    return false;
  }
  return std::nullopt;
}

// A method call whose semantic-product target has no lowered definition is an error unless a builtin bridge form
// handles it further down.
std::optional<bool> rejectUnloweredMethodTarget(const HirExprView &expr,
                                                const TailCallServices &services) {
  std::string &error = services.rules.error;
  if (expr.isMethodCall && hasHirPublishedFacts()) {
    const std::string semanticTarget = findHirMethodCallTarget(expr);
    if (!semanticTarget.empty()) {
      if (((semanticTarget == primec::collection_helpers::kRootedStringCount ||
            semanticTarget == primec::collection_helpers::kCanonicalVectorCount) &&
           expr.args().size() == 1 && isSimpleCallName(expr, "count")) ||
          (semanticTarget == primec::collection_helpers::kCanonicalVectorCapacity &&
           expr.args().size() == 1 && isSimpleCallName(expr, "capacity")) ||
          (semanticTarget == primec::collection_helpers::kCanonicalSoaToAos &&
           expr.args().size() == 1 && isSimpleCallName(expr, primec::collection_helpers::kToAos))) {
        // Builtin bridge forms are emitted by fallback paths below.
      } else {
        error = "semantic-product method-call target missing lowered definition: " + semanticTarget;
        return false;
      }
    }
  }
  return std::nullopt;
}

} // namespace

std::optional<bool> emitCallTailDispatch(const HirExprView &expr,
                                         const LocalMap &localsIn,
                                         const TailCallServices &services) {
  const EmitTailRuleContext &rules = services.rules;
  TailDispatchContext &tailDispatchHelpers = rules.helpers;
  HirRewriteChain dispatchCall(expr);
  HirBuiltExpr rewrittenBuiltinKeyValueInsertBuiltinExpr;
  if (tailDispatchHelpers.rewriteBuiltinKeyValueInsertBuiltinExpr(
          expr, rewrittenBuiltinKeyValueInsertBuiltinExpr, localsIn)) {
    dispatchCall.replace(std::move(rewrittenBuiltinKeyValueInsertBuiltinExpr));
  }
  std::string inlineDispatchRawPath =
      tailDispatchHelpers.resolveTailDispatchDirectHelperPath(dispatchCall.view());
  if (const size_t generatedSuffix =
          inlineDispatchRawPath.find("__", inlineDispatchRawPath.find_last_of('/') + 1);
      generatedSuffix != std::string::npos) {
    inlineDispatchRawPath.erase(generatedSuffix);
  }
  if (const std::optional<bool> soaCountResult =
          tryEmitSoaCountRule(dispatchCall.view(), inlineDispatchRawPath, localsIn, rules);
      soaCountResult.has_value()) {
    return soaCountResult;
  }
  if (const std::optional<bool> soaElementResult =
          tryEmitSoaElementRule(dispatchCall.view(), inlineDispatchRawPath, localsIn, rules);
      soaElementResult.has_value()) {
    return soaElementResult;
  }
  rewriteKeyValueHelperSpellings(dispatchCall, localsIn, tailDispatchHelpers);
  if (const std::optional<bool> metadataResult =
          tryEmitInternalSoaMetadataRule(dispatchCall.view(), localsIn, rules);
      metadataResult.has_value()) {
    return metadataResult;
  }
  if (const std::optional<bool> vectorAccessResult =
          tryEmitVectorIndexedAccessRule(dispatchCall.view(), localsIn, rules);
      vectorAccessResult.has_value()) {
    return vectorAccessResult;
  }
  if (const std::optional<bool> vectorMetadataResult =
          tryEmitVectorMetadataHelperRule(dispatchCall.view(), localsIn, services);
      vectorMetadataResult.has_value()) {
    return vectorMetadataResult;
  }
  if (const std::optional<bool> inlineResult =
          tryEmitInlineCallDispatchRule(dispatchCall.view(), localsIn, services);
      inlineResult.has_value()) {
    return inlineResult;
  }
  HirBuiltExpr rewrittenExplicitKeyValueHelperExpr;
  if (tailDispatchHelpers.rewriteExplicitKeyValueHelperBuiltinExpr(
          dispatchCall.view(), rewrittenExplicitKeyValueHelperExpr, localsIn)) {
    dispatchCall.replace(std::move(rewrittenExplicitKeyValueHelperExpr));
  }
  HirBuiltExpr rewrittenBorrowedKeyValueReceiverExpr;
  if (tailDispatchHelpers.rewriteImplicitBorrowedKeyValueReceiverExpr(
          dispatchCall.view(), rewrittenBorrowedKeyValueReceiverExpr, localsIn)) {
    dispatchCall.replace(std::move(rewrittenBorrowedKeyValueReceiverExpr));
  }
  if (const std::optional<bool> metadataResult =
          tryEmitInternalSoaMetadataCall(dispatchCall.view(), localsIn, services);
      metadataResult.has_value()) {
    return metadataResult;
  }
  if (const std::optional<bool> nativeResult =
          tryEmitNativeCallTailRule(dispatchCall.view(), localsIn, services);
      nativeResult.has_value()) {
    return nativeResult;
  }
  return rejectUnloweredMethodTarget(expr, services);
}

} // namespace primec::ir_lowerer
