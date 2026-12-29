#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "access/IrLowererCollectionAccessCalls.h"

#include "inference/IrLowererHirReturnFacts.h"
#include <optional>
#include <utility>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "pipeline/IrLowererLowerStatementsExprHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

// One lowering of a call: the references keep the names the rules read, and each rule answers nothing (not mine),
// true (handled) or false (failed, with the error set).
class CollectionAccessRules {
public:
  CollectionAccessRules(const CollectionAccessServices &services,
                        const HirExprView &callExpr,
                        const LocalMap &locals)
      : expr(callExpr), localsIn(locals), statementsExprHelpers(services.keyValue.helpers),
        emitInlineDefinitionCall(services.keyValue.emitInlineDefinitionCall),
        emitExpr(services.keyValue.emitExpr), resolveExprPath(services.keyValue.resolveExprPath),
        instructions(services.instructions), error(services.error),
        inferExprKind(services.inferExprKind), inferStructExprPath(services.inferStructExprPath),
        allocTempLocal(services.allocTempLocal),
        emitArrayIndexOutOfBounds(services.emitArrayIndexOutOfBounds),
        emitMapKeyNotFound(services.emitMapKeyNotFound),
        resolveStringTableTarget(services.resolveStringTableTarget),
        resolveMethodCallDefinition(services.resolveMethodCallDefinition),
        resolveDefinitionCall(services.resolveDefinitionCall) {
  }

  bool lower() {
    using Rule = RuleResult (CollectionAccessRules::*)();
    static constexpr Rule Rules[] = {&CollectionAccessRules::variadicEntryConstructorRule,
                                     &CollectionAccessRules::vectorCapacityRule,
                                     &CollectionAccessRules::keyValueInsertRule,
                                     &CollectionAccessRules::methodElementAccessRule,
                                     &CollectionAccessRules::elementAccessRule,
                                     &CollectionAccessRules::bareKeyValueAccessRule,
                                     &CollectionAccessRules::vectorMetadataRule};
    for (const Rule rule : Rules) {
      if (const RuleResult result = (this->*rule)(); result.has_value()) {
        return *result;
      }
    }
    return unsupportedCall();
  }

private:
  const HirExprView expr;
  const LocalMap &localsIn;
  StatementsExprContext &statementsExprHelpers;
  const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      &emitInlineDefinitionCall;
  const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr;
  const std::function<std::string(const HirExprView &)> &resolveExprPath;
  std::vector<IrInstruction> &instructions;
  std::string &error;
  const ExprLocalsValueKindFn &inferExprKind;
  const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath;
  const std::function<int32_t()> &allocTempLocal;
  const std::function<void()> &emitArrayIndexOutOfBounds;
  const std::function<void()> &emitMapKeyNotFound;
  const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
      &resolveStringTableTarget;
  const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      &resolveMethodCallDefinition;
  const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall;

  bool unsupportedCall() {
    error = "native backend only supports "
            "arithmetic/comparison/clamp/min/max/abs/sign/saturate/convert/pointer/assign/"
            "increment/decrement calls in expressions (call=" +
            resolveExprPath(expr) + ", name=" + expr.name() +
            ", args=" + std::to_string(expr.args().size()) +
            ", method=" + std::string(expr.isMethodCall ? "true" : "false") + ")";
    return false;
  }

  // A call of the canonical key-value entry constructor with entries is not supported by the native backends.
  RuleResult variadicEntryConstructorRule() {
    if (!expr.isMethodCall && statementsExprHelpers.hasKeyValueEntryCtorArgs(expr) &&
        statementsExprHelpers.isCanonicalKeyValueConstructorPath(resolveExprPath(expr))) {
      error = "native backend does not support variadic entry map constructors";
      return false;
    }
    return std::nullopt;
  }

  // `capacity` of a vector: the definition of a map or vector receiver, or the capacity slot of the vector record.
  RuleResult vectorCapacityRule() {
    if (!expr.isMethodCall && isSimpleCallName(expr, "capacity") && expr.args().size() == 1) {
      std::string receiverCollectionName;
      const bool isDirectVectorConstructor =
          expr.args().front().kind() == HirExprKind::Call &&
          getBuiltinCollectionName(expr.args().front(), receiverCollectionName) &&
          receiverCollectionName == "vector";
      const auto targetInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
          expr.args().front(),
          localsIn,
          [&](const HirExprView &targetCallExpr,
              ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
            return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                targetCallExpr, targetInfoOut, localsIn);
          });
      const std::string structPath = inferStructExprPath(expr.args().front(), localsIn);
      const bool isSemanticVectorTarget =
          (targetInfo.isArrayOrVectorTarget && targetInfo.isVectorTarget) ||
          statementsExprHelpers.isCollectionVectorRecordTypePath(structPath);
      if (!isDirectVectorConstructor &&
          (expr.args().front().kind() == HirExprKind::Call || isSemanticVectorTarget)) {
        if (HirDefinitionPtr directVectorMetadataCallee =
                statementsExprHelpers.resolveDirectHelperDefinition(expr);
            directVectorMetadataCallee != nullptr &&
            !directVectorMetadataCallee->parameters.empty()) {
          std::string receiverTypeName;
          std::vector<std::string> receiverTemplateArgs;
          if (extractFirstBindingTypeTransform(directVectorMetadataCallee->parameters.front(),
                                               receiverTypeName,
                                               receiverTemplateArgs) &&
              (normalizeCollectionBindingTypeName(receiverTypeName) == "map" ||
               normalizeCollectionBindingTypeName(receiverTypeName) == "vector")) {
            return emitInlineDefinitionCall(expr, *directVectorMetadataCallee, localsIn, true);
          }
        }
        if (!emitExpr(expr.args().front(), localsIn)) {
          return false;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
        return true;
      }
    }
    return std::nullopt;
  }

  // The key-value `insert` helper, inlined.
  RuleResult keyValueInsertRule() {
    std::string resolvedKeyValueInsertHelperName;
    const std::string exprPath = resolveExprPath(expr);
    if (!expr.isMethodCall &&
        ((statementsExprHelpers.isCanonicalKeyValueHelperFamilyPath(exprPath) &&
          statementsExprHelpers.resolveKeyValueHelperMemberName(exprPath,
                                                                resolvedKeyValueInsertHelperName) &&
          (primec::collection_helpers::isInsertHelperName(resolvedKeyValueInsertHelperName))) ||
         exprPath.rfind(collection_paths::memberPath(collection_paths::kMapFolder, "insert"), 0) ==
             0)) {
      if (HirDefinitionPtr directCallee = statementsExprHelpers.resolveDirectHelperDefinition(expr);
          directCallee != nullptr) {
        if (!emitInlineDefinitionCall(expr, *directCallee, localsIn, true)) {
          return false;
        }
        return true;
      }
    }
    return std::nullopt;
  }

  // `at` and `at_unsafe` as a method call on a vector, array or key-value map.
  RuleResult methodElementAccessRule() {
    if (expr.isMethodCall && expr.args().size() == 2) {
      std::string vectorAccessName;
      if ((resolveVectorHelperAliasName(expr, vectorAccessName) ||
           getBuiltinArrayAccessName(expr, vectorAccessName) ||
           ((isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe")) &&
            (vectorAccessName = expr.name(), true))) &&
          (vectorAccessName == "at" || vectorAccessName == "at_unsafe")) {
        std::string borrowedAccessName;
        if (HirDefinitionPtr directVectorAccessCallee =
                statementsExprHelpers.resolveDirectHelperDefinition(expr);
            directVectorAccessCallee != nullptr &&
            !ir_lowerer::borrowedVectorElementAccessName(directVectorAccessCallee->fullPath,
                                                         borrowedAccessName)) {
          return emitInlineDefinitionCall(expr, *directVectorAccessCallee, localsIn, true);
        }
        const auto arrayVectorTargetInfo =
            ir_lowerer::resolveArrayVectorAccessTargetInfo(expr.args().front(), localsIn, {});
        const bool localVectorTarget = expr.args().front().kind() == HirExprKind::Name && [&]() {
          auto localIt = localsIn.find(expr.args().front().name());
          return localIt != localsIn.end() &&
                 (localIt->second.kind == LocalInfo::Kind::Vector ||
                  localIt->second.referenceToVector || localIt->second.pointerToVector ||
                  statementsExprHelpers.isCollectionVectorRecordTypePath(
                      localIt->second.structTypeName));
        }();
        if ((arrayVectorTargetInfo.isArrayOrVectorTarget && arrayVectorTargetInfo.isVectorTarget) ||
            localVectorTarget) {
          return ir_lowerer::emitArrayVectorIndexedAccess(
              vectorAccessName,
              expr.args().front(),
              expr.args()[1],
              localsIn,
              [&](const HirExprView &indexExpr, const LocalMap &indexLocals) {
                return inferExprKind(indexExpr, indexLocals);
              },
              [&]() { return allocTempLocal(); },
              [&](const HirExprView &nestedExpr, const LocalMap &nestedLocals) {
                return emitExpr(nestedExpr, nestedLocals);
              },
              [&]() { emitArrayIndexOutOfBounds(); },
              [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
              [&](IrOpcode op, uint64_t imm) {
                IrLowererFunctionEmitter(instructions).emit(op, imm);
              },
              [&](size_t indexToPatch, uint64_t target) {
                patchJumpTarget(instructions, indexToPatch, static_cast<uint64_t>(target));
              },
              error);
        }
        // A genuine named-local `Reference<map<K,V>>`
        // receiver's bracket-index access (`ref[key]`) is desugared by
        // SemanticsValidatorExprDirectCollectionFallbacks.cpp's generic
        // resolveMethodTarget fallback into this same isMethodCall
        // "at"/"at_unsafe" shape, but - unlike the array/vector case
        // above - no monomorphized canonical map `at` Definition
        // ever gets materialized into defMap for it (nothing else
        // triggers that specialization), so the defMap-based method
        // lookup this whole isMethodCall branch otherwise relies on can
        // never resolve it. The `!expr.isMethodCall` bare key-value
        // access path below already has a defMap-free native emission
        // for exactly this call shape (ir_lowerer::emitKeyValueLookupAccess);
        // mirror it here, narrowly scoped to a receiver that
        // resolveKeyValueAccessReceiverInfo actually recognizes as a
        // key-value target, so this does not change resolution for any
        // other method-call "at"/"at_unsafe" shape (e.g. a real
        // user-defined method named "at").
        const auto methodCallKeyValueTargetInfo =
            statementsExprHelpers.resolveKeyValueAccessReceiverInfo(
                expr, expr.args().front(), localsIn);
        if (methodCallKeyValueTargetInfo.isKeyValueTarget) {
          if (expr.args().front().kind() == HirExprKind::Call &&
              !expr.args().front().isFieldAccess && !inferStructExprPath(expr, localsIn).empty()) {
            error = "struct parameter type mismatch";
            return false;
          }
          return ir_lowerer::emitKeyValueLookupAccess(
              vectorAccessName,
              methodCallKeyValueTargetInfo.keyValueKeyKind,
              methodCallKeyValueTargetInfo.structTypeName,
              expr.args().front(),
              expr.args()[1],
              localsIn,
              [&]() { return allocTempLocal(); },
              [&](const HirExprView &nestedExpr, const ir_lowerer::LocalMap &nestedLocals) {
                return emitExpr(nestedExpr, nestedLocals);
              },
              resolveStringTableTarget,
              [&](const HirExprView &nestedExpr, const ir_lowerer::LocalMap &nestedLocals) {
                return inferExprKind(nestedExpr, nestedLocals);
              },
              [&]() { emitMapKeyNotFound(); },
              [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
              [&](IrOpcode op, uint64_t imm) {
                IrLowererFunctionEmitter(instructions).emit(op, imm);
              },
              [&](size_t indexToPatch, uint64_t target) {
                patchJumpTarget(instructions, indexToPatch, static_cast<uint64_t>(target));
              },
              error);
        }
      }
    } // end if (expr.isMethodCall && expr.args.size() == 2)
    return std::nullopt;
  }

  // `at` and `at_unsafe` of a vector or array as a plain call.
  RuleResult elementAccessRule() {
    if (!expr.isMethodCall && expr.args().size() == 2) {
      std::string vectorAccessName;
      const std::string vectorAccessPath = resolveExprPath(expr);
      if (!statementsExprHelpers.isCanonicalKeyValueHelperFamilyPath(vectorAccessPath) &&
          (resolveVectorHelperAliasName(expr, vectorAccessName) ||
           getBuiltinArrayAccessName(expr, vectorAccessName) ||
           (vectorAccessPath == primec::collection_helpers::kCanonicalVectorAt &&
            (vectorAccessName = "at", true)) ||
           (vectorAccessPath == primec::collection_helpers::kCanonicalVectorAtUnsafe &&
            (vectorAccessName = "at_unsafe", true))) &&
          (vectorAccessName == "at" || vectorAccessName == "at_unsafe")) {
        // A same-path user definition overriding the canonical
        // canonical dynamic-array at(_unsafe) helper must win over the
        // native indexed-access fast path below - otherwise a
        // struct-returning override's call sites get the builtin
        // scalar-element access pattern instead of the user's own
        // body, corrupting the IR for any subsequent struct handling. Mirrors the same guard already applied to
        // the method-call form immediately above.
        std::string borrowedAccessName;
        if (HirDefinitionPtr directVectorAccessCallee =
                statementsExprHelpers.resolveDirectHelperDefinition(expr);
            directVectorAccessCallee != nullptr &&
            !ir_lowerer::borrowedVectorElementAccessName(directVectorAccessCallee->fullPath,
                                                         borrowedAccessName)) {
          return emitInlineDefinitionCall(expr, *directVectorAccessCallee, localsIn, true);
        }
        const auto keyValueTargetInfo = statementsExprHelpers.resolveKeyValueAccessReceiverInfo(
            expr, expr.args().front(), localsIn);
        const auto arrayVectorTargetInfo =
            ir_lowerer::resolveArrayVectorAccessTargetInfo(expr.args().front(), localsIn, {});
        if (!keyValueTargetInfo.isKeyValueTarget && arrayVectorTargetInfo.isArrayOrVectorTarget) {
          return ir_lowerer::emitArrayVectorIndexedAccess(
              vectorAccessName,
              expr.args().front(),
              expr.args()[1],
              localsIn,
              {},
              [&](const HirExprView &indexExpr, const LocalMap &indexLocals) {
                return inferExprKind(indexExpr, indexLocals);
              },
              [&]() { return allocTempLocal(); },
              [&](const HirExprView &nestedExpr, const LocalMap &nestedLocals) {
                return emitExpr(nestedExpr, nestedLocals);
              },
              [&]() { emitArrayIndexOutOfBounds(); },
              [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
              [&](IrOpcode op, uint64_t imm) {
                IrLowererFunctionEmitter(instructions).emit(op, imm);
              },
              [&](size_t indexToPatch, uint64_t target) {
                patchJumpTarget(instructions, indexToPatch, static_cast<uint64_t>(target));
              },
              error);
        }
      }
    } // end if (!expr.isMethodCall && expr.args.size() == 2)
    return std::nullopt;
  }

  // `at` and `at_unsafe` of a key-value map as a plain call, and the canonical map access on a vector or array.
  RuleResult bareKeyValueAccessRule() {
    std::string bareKeyValueAccessName;
    const std::string bareKeyValueAccessPath = resolveExprPath(expr);
    std::string bareKeyValueAccessLeaf = bareKeyValueAccessPath;
    if (const size_t leafStart = bareKeyValueAccessLeaf.find_last_of('/');
        leafStart != std::string::npos) {
      bareKeyValueAccessLeaf = bareKeyValueAccessLeaf.substr(leafStart + 1);
    }
    if (const size_t generatedSuffix = bareKeyValueAccessLeaf.find("__");
        generatedSuffix != std::string::npos) {
      bareKeyValueAccessLeaf.erase(generatedSuffix);
    }
    const bool isCanonicalBareKeyValueAccess =
        (bareKeyValueAccessPath.rfind(primec::collection_helpers::kCanonicalMapAt, 0) == 0 ||
         bareKeyValueAccessPath.rfind(primec::collection_helpers::kCanonicalMapAtBare, 0) == 0);
    if (!expr.isMethodCall && expr.args().size() == 2 &&
        ((getBuiltinArrayAccessName(expr, bareKeyValueAccessName) &&
          (bareKeyValueAccessName == "at" || bareKeyValueAccessName == "at_unsafe")) ||
         (resolveKeyValueHelperAliasName(expr, bareKeyValueAccessName) &&
          (bareKeyValueAccessName == "at" || bareKeyValueAccessName == "at_unsafe" ||
           bareKeyValueAccessName == primec::collection_helpers::kAtRef ||
           bareKeyValueAccessName == primec::collection_helpers::kAtUnsafeRef)) ||
         (isCanonicalBareKeyValueAccess &&
          (bareKeyValueAccessName = bareKeyValueAccessLeaf, true)) ||
         ((isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe")) &&
          (bareKeyValueAccessName = expr.name(), true))) &&
        (primec::collection_helpers::isAtHelperName(bareKeyValueAccessName) ||
         primec::collection_helpers::isAtUnsafeHelperName(bareKeyValueAccessName))) {
      if (bareKeyValueAccessName == primec::collection_helpers::kAtRef) {
        bareKeyValueAccessName = "at";
      } else if (bareKeyValueAccessName == primec::collection_helpers::kAtUnsafeRef) {
        bareKeyValueAccessName = "at_unsafe";
      }
      auto resolveAccessTargetInfo = [&](const HirExprView &receiverExpr) {
        return statementsExprHelpers.resolveKeyValueAccessReceiverInfo(
            expr, receiverExpr, localsIn);
      };
      auto targetInfo = resolveAccessTargetInfo(expr.args().front());
      size_t receiverArgIndex = 0;
      if (!targetInfo.isKeyValueTarget && expr.args().size() > 1) {
        auto alternateTargetInfo = resolveAccessTargetInfo(expr.args()[1]);
        if (alternateTargetInfo.isKeyValueTarget) {
          targetInfo = std::move(alternateTargetInfo);
          receiverArgIndex = 1;
        }
      }
      if (isCanonicalBareKeyValueAccess && !targetInfo.isKeyValueTarget) {
        const auto arrayVectorTargetInfo =
            ir_lowerer::resolveArrayVectorAccessTargetInfo(expr.args().front(), localsIn, {});
        if (arrayVectorTargetInfo.isArrayOrVectorTarget) {
          return ir_lowerer::emitArrayVectorIndexedAccess(
              bareKeyValueAccessName,
              expr.args().front(),
              expr.args()[1],
              localsIn,
              [&](const HirExprView &indexExpr, const LocalMap &indexLocals) {
                return inferExprKind(indexExpr, indexLocals);
              },
              [&]() { return allocTempLocal(); },
              [&](const HirExprView &nestedExpr, const LocalMap &nestedLocals) {
                return emitExpr(nestedExpr, nestedLocals);
              },
              [&]() { emitArrayIndexOutOfBounds(); },
              [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
              [&](IrOpcode op, uint64_t imm) {
                IrLowererFunctionEmitter(instructions).emit(op, imm);
              },
              [&](size_t indexToPatch, uint64_t target) {
                patchJumpTarget(instructions, indexToPatch, static_cast<uint64_t>(target));
              },
              error);
        }
      }
      if (targetInfo.isKeyValueTarget) {
        HirBuiltExpr accessExpr = expr.toExpr();
        if (receiverArgIndex != 0 && accessExpr.args().size() > receiverArgIndex) {
          std::swap(accessExpr.mutableArgs()[0], accessExpr.mutableArgs()[receiverArgIndex]);
        }
        if (bareKeyValueAccessName == "at" || bareKeyValueAccessName == "at_unsafe") {
          if (accessExpr.args().front().kind() == HirExprKind::Call &&
              !accessExpr.args().front().isFieldAccess &&
              !inferStructExprPath(expr, localsIn).empty()) {
            error = "struct parameter type mismatch";
            return false;
          }
          if (!ir_lowerer::emitKeyValueLookupAccess(
                  bareKeyValueAccessName,
                  targetInfo.keyValueKeyKind,
                  targetInfo.structTypeName,
                  accessExpr.args().front(),
                  accessExpr.args()[1],
                  localsIn,
                  [&]() { return allocTempLocal(); },
                  [&](const HirExprView &nestedExpr, const ir_lowerer::LocalMap &nestedLocals) {
                    return emitExpr(nestedExpr, nestedLocals);
                  },
                  resolveStringTableTarget,
                  [&](const HirExprView &nestedExpr, const ir_lowerer::LocalMap &nestedLocals) {
                    return inferExprKind(nestedExpr, nestedLocals);
                  },
                  [&]() { emitMapKeyNotFound(); },
                  [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
                  [&](IrOpcode op, uint64_t imm) {
                    IrLowererFunctionEmitter(instructions).emit(op, imm);
                  },
                  [&](size_t indexToPatch, uint64_t target) {
                    patchJumpTarget(instructions, indexToPatch, static_cast<uint64_t>(target));
                  },
                  error)) {
            return false;
          }
          return true;
        }
        const std::string priorError = error;
        if (HirDefinitionPtr directCallee =
                statementsExprHelpers.resolveDirectHelperDefinition(accessExpr);
            directCallee != nullptr && !isCanonicalBareKeyValueAccess) {
          error = priorError;
          return emitInlineDefinitionCall(accessExpr, *directCallee, localsIn, true);
        }
        std::string receiverStructPath = targetInfo.structTypeName;
        if (receiverStructPath.empty()) {
          receiverStructPath = inferStructExprPath(accessExpr.args().front(), localsIn);
        }
        HirBuiltExpr methodExpr = accessExpr;
        methodExpr.setName(statementsExprHelpers.keyValueImplementationMethodSpelling(
            receiverStructPath, bareKeyValueAccessName));
        methodExpr.mutableNamespacePrefix().clear();
        methodExpr.isMethodCall = true;
        methodExpr.markRewritten();
        auto emitAccessMethodCall = [&](const HirDefinitionView &methodCallee) -> bool {
          if (!receiverStructPath.empty() &&
              methodCallee.parameters.size() + 1 == methodExpr.args().size()) {
            HirBuiltDefinition calleeWithThis = methodCallee.toBuiltDefinition();
            calleeWithThis.isNested = false;
            calleeWithThis.parameters.insert(
                calleeWithThis.parameters.begin(),
                ir_lowerer::makeStructHelperThisParam(receiverStructPath,
                                                      definitionHasTransform(methodCallee, "mut")));
            return emitInlineDefinitionCall(methodExpr, calleeWithThis, localsIn, true);
          }
          return emitInlineDefinitionCall(methodExpr, methodCallee, localsIn, true);
        };
        if (HirDefinitionPtr methodCallee = callsProgramFunctionInHir(accessExpr)
                                                ? nullptr
                                                : resolveMethodCallDefinition(methodExpr, localsIn);
            methodCallee != nullptr) {
          error = priorError;
          return emitAccessMethodCall(*methodCallee);
        }
        if (!receiverStructPath.empty()) {
          HirBuiltExpr methodLookup;
          methodLookup.setKind(HirExprKind::Call);
          methodLookup.setName(receiverStructPath + "/" + methodExpr.name());
          if (HirDefinitionPtr methodCallee = resolveDefinitionCall(methodLookup);
              methodCallee != nullptr) {
            error = priorError;
            return emitAccessMethodCall(*methodCallee);
          }
        }
        error = priorError;
        return emitExpr(methodExpr, localsIn);
      } // end if (targetInfo.isKeyValueTarget)
    }
    return std::nullopt;
  }

  // `count` and `capacity` of a vector (or a string `count`) as a plain call.
  RuleResult vectorMetadataRule() {
    if (!expr.isMethodCall && expr.args().size() == 1) {
      std::string vectorMetadataHelperName;
      const std::string vectorMetadataPath = resolveExprPath(expr);
      if (((resolveVectorHelperAliasName(expr, vectorMetadataHelperName) &&
            (vectorMetadataHelperName == "count" || vectorMetadataHelperName == "capacity")) ||
           (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCount &&
            (vectorMetadataHelperName = "count", true)) ||
           (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCapacity &&
            (vectorMetadataHelperName = "capacity", true)))) {
        if (HirDefinitionPtr directVectorMetadataCallee =
                statementsExprHelpers.resolveDirectHelperDefinition(expr);
            directVectorMetadataCallee != nullptr &&
            !directVectorMetadataCallee->parameters.empty()) {
          std::string receiverTypeName;
          std::vector<std::string> receiverTemplateArgs;
          if (extractFirstBindingTypeTransform(directVectorMetadataCallee->parameters.front(),
                                               receiverTypeName,
                                               receiverTemplateArgs) &&
              (normalizeCollectionBindingTypeName(receiverTypeName) == "map" ||
               normalizeCollectionBindingTypeName(receiverTypeName) == "vector")) {
            return emitInlineDefinitionCall(expr, *directVectorMetadataCallee, localsIn, true);
          }
        }
        auto metadataTargetReturnsString = [&]() {
          if (vectorMetadataHelperName != "count" || !hasHirPublishedFacts()) {
            return false;
          }
          const HirExprView targetExpr = expr.args().front();
          if (inferExprKind(targetExpr, localsIn) == LocalInfo::ValueKind::String) {
            return true;
          }
          const auto *queryFact = ir_lowerer::findHirQueryFact(targetExpr);
          if (queryFact == nullptr) {
            return false;
          }
          auto resolveFactTypeText = [&](SymbolId typeTextId, const std::string &fallback) {
            if (typeTextId != InvalidSymbolId) {
              const std::string resolvedTypeText = std::string(hirString(typeTextId));
              if (!resolvedTypeText.empty()) {
                return trimTemplateTypeText(resolvedTypeText);
              }
            }
            return trimTemplateTypeText(fallback);
          };
          const std::string queryType =
              resolveFactTypeText(queryFact->queryTypeTextId, queryFact->queryTypeText);
          const std::string bindingType =
              resolveFactTypeText(queryFact->bindingTypeTextId, queryFact->bindingTypeText);
          return queryType == "string" || queryType == primec::collection_helpers::kRootedString ||
                 bindingType == "string" ||
                 bindingType == primec::collection_helpers::kRootedString;
        };
        if (metadataTargetReturnsString()) {
          if (HirDefinitionPtr stringCountCallee = statementsExprHelpers.findDirectHelperDefinition(
                  primec::collection_helpers::kRootedStringCount);
              stringCountCallee != nullptr) {
            HirBuiltExpr stringCountExpr = expr.toExpr();
            stringCountExpr.setName(primec::collection_helpers::kRootedStringCount);
            stringCountExpr.mutableNamespacePrefix().clear();
            stringCountExpr.markRewritten();
            return emitInlineDefinitionCall(stringCountExpr, *stringCountCallee, localsIn, true);
          }
          if (!emitExpr(expr.args().front(), localsIn)) {
            return false;
          }
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadStringLength, 0);
          return true;
        }
        if (!emitExpr(expr.args().front(), localsIn)) {
          return false;
        }
        if (vectorMetadataHelperName == "capacity") {
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
        return true;
      }
    } // end if (!expr.isMethodCall && expr.args.size() == 1) [vector count/capacity fast path]
    return std::nullopt;
  }
};

} // namespace

bool lowerCollectionAccessCall(const CollectionAccessServices &services,
                               const HirExprView &expr,
                               const LocalMap &localsIn) {
  return CollectionAccessRules(services, expr, localsIn).lower();
}

} // namespace primec::ir_lowerer
