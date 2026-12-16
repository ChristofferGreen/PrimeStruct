#include "emit/IrLowererEmitTailCallDispatch.h"
#include "collections/IrLowererCollectionTypeNames.h"

#include <string>
#include <vector>

#include "primec/support/StdlibCollectionPaths.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererCallHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

// The key-value helper spellings (`insert`, `count`, canonical and explicit helper paths) are rewritten to the form
// the later rules match, in this order.
Expr rewriteKeyValueHelperSpellings(const Expr &callExpr,
                                    const LocalMap &localsIn,
                                    TailDispatchContext &tailDispatchHelpers) {
  Expr inlineDispatchExpr = callExpr;
  Expr rewrittenSameFamilyKeyValueCountExpr;
  if (tailDispatchHelpers.rewriteSameFamilyKeyValueCountExpr(
          inlineDispatchExpr, rewrittenSameFamilyKeyValueCountExpr, localsIn)) {
    inlineDispatchExpr = rewrittenSameFamilyKeyValueCountExpr;
  }
  Expr rewrittenCanonicalExperimentalKeyValueHelperExpr;
  if (tailDispatchHelpers.rewriteCanonicalKeyValueHelperForExperimentalReceiverExpr(
          inlineDispatchExpr, rewrittenCanonicalExperimentalKeyValueHelperExpr, localsIn)) {
    inlineDispatchExpr = rewrittenCanonicalExperimentalKeyValueHelperExpr;
  }
  Expr rewrittenInlineExplicitKeyValueHelperExpr;
  if (tailDispatchHelpers.rewriteExplicitKeyValueHelperBuiltinExpr(
          inlineDispatchExpr, rewrittenInlineExplicitKeyValueHelperExpr, localsIn)) {
    inlineDispatchExpr = rewrittenInlineExplicitKeyValueHelperExpr;
  }
  Expr rewrittenMethodCanonicalKeyValueHelperDefinitionExpr;
  if (tailDispatchHelpers.rewriteCanonicalKeyValueHelperDefinitionExpr(
          inlineDispatchExpr, rewrittenMethodCanonicalKeyValueHelperDefinitionExpr, localsIn)) {
    inlineDispatchExpr = rewrittenMethodCanonicalKeyValueHelperDefinitionExpr;
  }
  return inlineDispatchExpr;
}

// `count` and `capacity` of a vector, array or map receiver whose helper is a real definition: the definition is
// inlined.
std::optional<bool> tryEmitVectorMetadataHelperRule(const Expr &inlineDispatchExpr,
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
      const Definition *directVectorMetadataCallee =
          tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(inlineDispatchExpr);
      if (directVectorMetadataCallee == nullptr) {
        auto directDefIt = defMap.find(vectorMetadataPath);
        if (directDefIt != defMap.end()) {
          directVectorMetadataCallee = directDefIt->second;
        }
      }
      if (directVectorMetadataCallee != nullptr &&
          inlineDispatchExpr.args().front().kind() == Expr::Kind::Call) {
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
std::optional<bool> tryEmitInlineCallDispatchRule(const Expr &inlineDispatchExpr,
                                                  const LocalMap &localsIn,
                                                  const TailCallServices &services) {
  TailDispatchContext &tailDispatchHelpers = services.rules.helpers;
  const SemanticProgram *const semanticProgram = services.rules.semanticProgram;
  const SemanticProductIndex *const tailDispatchSemanticIndexPtr = services.rules.semanticIndex;
  std::string &error = services.rules.error;
  const bool hasEntryArgs = services.hasEntryArgs;
  const std::string &entryArgsName = services.entryArgsName;
  const auto &resolveMethodCallDefinition = services.resolveMethodCallDefinition;
  const auto &emitInlineDefinitionCall = services.emitInlineDefinitionCall;
  const auto &inferExprKind = services.rules.inferExprKind;
  const auto inlineDispatchResult = ir_lowerer::tryEmitInlineCallDispatchWithLocals(
      inlineDispatchExpr,
      localsIn,
      [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
        return primec::ir_lowerer::isArrayCountCall(callExpr,
                                                    localMap,
                                                    hasEntryArgs,
                                                    entryArgsName,
                                                    semanticProgram,
                                                    tailDispatchSemanticIndexPtr);
      },
      [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
        return primec::ir_lowerer::isStringCountCall(
            callExpr, localMap, semanticProgram, tailDispatchSemanticIndexPtr);
      },
      [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
        return primec::ir_lowerer::isVectorCapacityCall(
            callExpr, localMap, semanticProgram, tailDispatchSemanticIndexPtr);
      },
      [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
        return resolveMethodCallDefinition(callExpr, localMap);
      },
      [&](const Expr &callExpr) {
        return tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(callExpr);
      },
      [&](const Expr &callExpr, const Definition &callee, const ir_lowerer::LocalMap &localMap) {
        return emitInlineDefinitionCall(callExpr, callee, localMap, true);
      },
      error,
      semanticProgram,
      [&](const Expr &candidateExpr, const ir_lowerer::LocalMap &localMap) {
        return inferExprKind(candidateExpr, localMap);
      },
      tailDispatchSemanticIndexPtr);
  if (inlineDispatchResult == ir_lowerer::InlineCallDispatchResult::Emitted) {
    return true;
  }
  if (inlineDispatchResult == ir_lowerer::InlineCallDispatchResult::Error) {
    if (error.empty()) {
      if (inlineDispatchExpr.isMethodCall && semanticProgram != nullptr) {
        const std::string semanticTarget =
            findSemanticProductMethodCallTarget(semanticProgram, inlineDispatchExpr);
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
std::optional<bool> tryEmitInternalSoaMetadataCall(const Expr &nativeTailExpr,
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
  function.instructions.push_back({IrOpcode::PushI64, slotOffset});
  function.instructions.push_back({IrOpcode::AddI64, 0});
  function.instructions.push_back({IrOpcode::LoadIndirect, 0});
  return true;
}

// The builtin calls that have no definition: math, count, capacity, `at`, print and the map and string accessors.
std::optional<bool> tryEmitNativeCallTailRule(const Expr &nativeTailExpr,
                                              const LocalMap &localsIn,
                                              const TailCallServices &services) {
  TailDispatchContext &tailDispatchHelpers = services.rules.helpers;
  const SemanticProgram *const semanticProgram = services.rules.semanticProgram;
  const SemanticProductIndex *const tailDispatchSemanticIndexPtr = services.rules.semanticIndex;
  const SemanticProductIndex *const tailDispatchKeyValueSemanticIndexPtr =
      tailDispatchSemanticIndexPtr;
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
              [&](const Expr &callExpr, std::string &mathBuiltinName) {
                return tailDispatchHelpers.resolveCanonicalMathBuiltinName(callExpr,
                                                                           mathBuiltinName);
              },
          .isSupportedMathBuiltinName =
              [&](const std::string &mathBuiltinName) {
                return ir_lowerer::isSupportedMathBuiltinName(mathBuiltinName);
              },
          .isArrayCountCall =
              [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
                return primec::ir_lowerer::isArrayCountCall(callExpr,
                                                            localMap,
                                                            hasEntryArgs,
                                                            entryArgsName,
                                                            semanticProgram,
                                                            tailDispatchSemanticIndexPtr);
              },
          .isVectorCapacityCall =
              [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
                return primec::ir_lowerer::isVectorCapacityCall(
                    callExpr, localMap, semanticProgram, tailDispatchSemanticIndexPtr);
              },
          .isStringCountCall =
              [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
                return primec::ir_lowerer::isStringCountCall(
                    callExpr, localMap, semanticProgram, tailDispatchSemanticIndexPtr);
              },
          .isEntryArgsName =
              [&](const Expr &targetExpr, const ir_lowerer::LocalMap &localMap) {
                return isEntryArgsName(targetExpr, localMap);
              },
          .resolveStringTableTarget =
              [&](const Expr &targetExpr,
                  const ir_lowerer::LocalMap &localMap,
                  int32_t &stringIndexOut,
                  size_t &lengthOut) {
                return resolveStringTableTarget(targetExpr, localMap, stringIndexOut, lengthOut);
              },
          .stringTableCount = stringTableCount,
          .emitExpr =
              [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
                return emitExpr(valueExpr, localMap);
              },
          .resolveCallCollectionPairTypeInfo =
              [&](const Expr &targetCallExpr, ir_lowerer::CollectionPairTypeInfo &targetInfoOut) {
                targetInfoOut = ir_lowerer::resolveCollectionPairTypeInfo(
                    targetCallExpr,
                    localsIn,
                    [&](const Expr &keyValueTargetExpr,
                        ir_lowerer::CollectionPairTypeInfo &keyValueTargetInfoOut) {
                      return tailDispatchHelpers.inferCallKeyValueTargetInfo(
                          keyValueTargetExpr, keyValueTargetInfoOut, localsIn);
                    },
                    semanticProgram,
                    tailDispatchKeyValueSemanticIndexPtr);
                return targetInfoOut.isKeyValueTarget;
              },
          .resolveCallArrayVectorAccessTargetInfo =
              [&](const Expr &targetCallExpr,
                  ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return ir_lowerer::resolveNativeTailArrayVectorTarget(
                    targetCallExpr, localsIn, services.arrayVector, targetInfoOut);
              },
          .tryGetPrintBuiltinName =
              [&](const Expr &callExpr, std::string &builtinName) {
                PrintBuiltin printBuiltin;
                if (!getPrintBuiltin(callExpr, printBuiltin)) {
                  return false;
                }
                builtinName = printBuiltin.name;
                return true;
              },
          .inferExprKind =
              [&](const Expr &lookupKeyExpr, const ir_lowerer::LocalMap &localMap) {
                return inferExprKind(lookupKeyExpr, localMap);
              },
          .allocTempLocal = [&]() { return allocTempLocal(); },
          .emitStringIndexOutOfBounds = [&]() { emitStringIndexOutOfBounds(); },
          .emitMapKeyNotFound = [&]() { emitMapKeyNotFound(); },
          .emitArrayIndexOutOfBounds = [&]() { emitArrayIndexOutOfBounds(); },
          .instructionCount = [&]() { return function.instructions.size(); },
          .emitInstruction = [&](IrOpcode op,
                                 uint64_t imm) { function.instructions.push_back({op, imm}); },
          .patchInstructionImm =
              [&](size_t instructionIndex, uint64_t imm) {
                function.instructions[instructionIndex].imm = imm;
              }},
      error,
      semanticProgram,
      tailDispatchSemanticIndexPtr);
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
std::optional<bool> rejectUnloweredMethodTarget(const Expr &expr,
                                                const TailCallServices &services) {
  const SemanticProgram *const semanticProgram = services.rules.semanticProgram;
  std::string &error = services.rules.error;
  if (expr.isMethodCall && semanticProgram != nullptr) {
    const std::string semanticTarget = findSemanticProductMethodCallTarget(semanticProgram, expr);
    if (!semanticTarget.empty()) {
      if (((semanticTarget == primec::collection_helpers::kRootedStringCount ||
            semanticTarget == primec::collection_helpers::kCanonicalVectorCount) &&
           expr.args().size() == 1 && isSimpleCallName(expr, "count")) ||
          (semanticTarget == primec::collection_helpers::kCanonicalVectorCapacity &&
           expr.args().size() == 1 && isSimpleCallName(expr, "capacity")) ||
          (semanticTarget == primec::collection_helpers::kCanonicalSoaToAos &&
           expr.args().size() == 1 && isSimpleCallName(expr, "to_aos"))) {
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

std::optional<bool>
emitCallTailDispatch(const Expr &expr, const LocalMap &localsIn, const TailCallServices &services) {
  const EmitTailRuleContext &rules = services.rules;
  TailDispatchContext &tailDispatchHelpers = rules.helpers;
  Expr inlineDispatchExpr = expr;
  Expr rewrittenBuiltinKeyValueInsertBuiltinExpr;
  if (tailDispatchHelpers.rewriteBuiltinKeyValueInsertBuiltinExpr(
          expr, rewrittenBuiltinKeyValueInsertBuiltinExpr, localsIn)) {
    inlineDispatchExpr = rewrittenBuiltinKeyValueInsertBuiltinExpr;
  }
  std::string inlineDispatchRawPath =
      tailDispatchHelpers.resolveTailDispatchDirectHelperPath(inlineDispatchExpr);
  if (const size_t generatedSuffix =
          inlineDispatchRawPath.find("__", inlineDispatchRawPath.find_last_of('/') + 1);
      generatedSuffix != std::string::npos) {
    inlineDispatchRawPath.erase(generatedSuffix);
  }
  if (const std::optional<bool> soaCountResult =
          tryEmitSoaCountRule(inlineDispatchExpr, inlineDispatchRawPath, localsIn, rules);
      soaCountResult.has_value()) {
    return soaCountResult;
  }
  if (const std::optional<bool> soaElementResult =
          tryEmitSoaElementRule(inlineDispatchExpr, inlineDispatchRawPath, localsIn, rules);
      soaElementResult.has_value()) {
    return soaElementResult;
  }
  inlineDispatchExpr =
      rewriteKeyValueHelperSpellings(inlineDispatchExpr, localsIn, tailDispatchHelpers);
  if (const std::optional<bool> metadataResult =
          tryEmitInternalSoaMetadataRule(inlineDispatchExpr, localsIn, rules);
      metadataResult.has_value()) {
    return metadataResult;
  }
  if (const std::optional<bool> vectorAccessResult =
          tryEmitVectorIndexedAccessRule(inlineDispatchExpr, localsIn, rules);
      vectorAccessResult.has_value()) {
    return vectorAccessResult;
  }
  if (const std::optional<bool> vectorMetadataResult =
          tryEmitVectorMetadataHelperRule(inlineDispatchExpr, localsIn, services);
      vectorMetadataResult.has_value()) {
    return vectorMetadataResult;
  }
  if (const std::optional<bool> inlineResult =
          tryEmitInlineCallDispatchRule(inlineDispatchExpr, localsIn, services);
      inlineResult.has_value()) {
    return inlineResult;
  }
  Expr nativeTailExpr = inlineDispatchExpr;
  Expr rewrittenExplicitKeyValueHelperExpr;
  if (tailDispatchHelpers.rewriteExplicitKeyValueHelperBuiltinExpr(
          nativeTailExpr, rewrittenExplicitKeyValueHelperExpr, localsIn)) {
    nativeTailExpr = rewrittenExplicitKeyValueHelperExpr;
  }
  Expr rewrittenBorrowedKeyValueReceiverExpr;
  if (tailDispatchHelpers.rewriteImplicitBorrowedKeyValueReceiverExpr(
          nativeTailExpr, rewrittenBorrowedKeyValueReceiverExpr, localsIn)) {
    nativeTailExpr = rewrittenBorrowedKeyValueReceiverExpr;
  }
  if (const std::optional<bool> metadataResult =
          tryEmitInternalSoaMetadataCall(nativeTailExpr, localsIn, services);
      metadataResult.has_value()) {
    return metadataResult;
  }
  if (const std::optional<bool> nativeResult =
          tryEmitNativeCallTailRule(nativeTailExpr, localsIn, services);
      nativeResult.has_value()) {
    return nativeResult;
  }
  return rejectUnloweredMethodTarget(expr, services);
}

} // namespace primec::ir_lowerer
