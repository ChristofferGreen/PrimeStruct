#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "access/IrLowererCountAccessCalls.h"

#include <algorithm>
#include <utility>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "pipeline/IrLowererLowerStatementsExprHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

// One lowering of a call: the references keep the names the rules read, and each rule answers nothing (not mine),
// true (handled) or false (failed, with the error set).
class CountAccessRules {
public:
  CountAccessRules(const CountAccessServices &services,
                   const HirExprView &callExpr,
                   const LocalMap &locals)
      : expr(callExpr), localsIn(locals), statementsExprHelpers(services.keyValue.helpers),
        emitInlineDefinitionCall(services.keyValue.emitInlineDefinitionCall),
        emitExpr(services.keyValue.emitExpr), resolveExprPath(services.keyValue.resolveExprPath),
        instructions(services.instructions), error(services.error),
        inferExprKind(services.inferExprKind), inferStructExprPath(services.inferStructExprPath),
        valueKindFromTypeName(services.valueKindFromTypeName),
        resolveStringTableTarget(services.resolveStringTableTarget),
        resolveMethodCallDefinition(services.resolveMethodCallDefinition),
        isArrayCountCall(services.isArrayCountCall),
        isVectorCapacityCall(services.isVectorCapacityCall),
        isStringCountCall(services.isStringCountCall), isEntryArgsName(services.isEntryArgsName),
        emitArrayIndexOutOfBounds(services.emitArrayIndexOutOfBounds),
        emitStringIndexOutOfBounds(services.emitStringIndexOutOfBounds),
        allocTempLocal(services.allocTempLocal) {
  }

  RuleResult lower() {
    using Rule = RuleResult (CountAccessRules::*)();
    static constexpr Rule Rules[] = {&CountAccessRules::primitiveDefaultRule,
                                     &CountAccessRules::builtinAccessRule,
                                     &CountAccessRules::methodStringCountRule,
                                     &CountAccessRules::stringCountTargetRule,
                                     &CountAccessRules::countAccessRule};
    for (const Rule rule : Rules) {
      if (const RuleResult result = (this->*rule)(); result.has_value()) {
        return result;
      }
    }
    return std::nullopt;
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
  const std::function<LocalInfo::ValueKind(const std::string &)> &valueKindFromTypeName;
  const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
      &resolveStringTableTarget;
  const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      &resolveMethodCallDefinition;
  const ExprLocalsPredicateFn &isArrayCountCall;
  const ExprLocalsPredicateFn &isVectorCapacityCall;
  const ExprLocalsPredicateFn &isStringCountCall;
  const ExprLocalsPredicateFn &isEntryArgsName;
  const std::function<void()> &emitArrayIndexOutOfBounds;
  const std::function<void()> &emitStringIndexOutOfBounds;
  const std::function<int32_t()> &allocTempLocal;

  // A generated call of a primitive type name with no arguments is the default value of the type.
  RuleResult primitiveDefaultRule() {
    auto generatedPrimitiveDefaultKind = [&]() {
      const std::string resolvedPrimitivePath = resolveExprPath(expr);
      const size_t slash = resolvedPrimitivePath.find_last_of('/');
      const std::string leaf = slash == std::string::npos ? resolvedPrimitivePath
                                                          : resolvedPrimitivePath.substr(slash + 1);
      if (leaf == "int" || leaf == "i32" || leaf == "i64" || leaf == "u64" || leaf == "u8" ||
          leaf == "float" || leaf == "f32" || leaf == "f64" || leaf == "bool") {
        return valueKindFromTypeName(leaf);
      }
      return LocalInfo::ValueKind::Unknown;
    };
    if (!expr.isMethodCall && expr.args().empty() && expr.templateArgs().empty() &&
        !expr.hasBodyArguments && expr.bodyArguments().empty()) {
      switch (generatedPrimitiveDefaultKind()) {
      case LocalInfo::ValueKind::Int32:
      case LocalInfo::ValueKind::Bool:
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
        return true;
      case LocalInfo::ValueKind::Int64:
      case LocalInfo::ValueKind::UInt64:
      case LocalInfo::ValueKind::UInt8:
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
        return true;
      case LocalInfo::ValueKind::Float32:
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushF32, 0);
        return true;
      case LocalInfo::ValueKind::Float64:
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushF64, 0);
        return true;
      default:
        break;
      }
    }

    return std::nullopt;
  }

  // The builtin `at` and `at_unsafe` element access of arrays, vectors and strings, unless a definition or the
  // key-value access path takes the call.
  RuleResult builtinAccessRule() {
    std::string accessName;
    if (statementsExprHelpers.resolveBuiltinAccessName(expr, accessName)) {
      const bool isMethodCallTempReceiver = expr.isMethodCall && !expr.args().empty() &&
                                            expr.args().front().kind() == HirExprKind::Call &&
                                            (accessName == "at" || accessName == "at_unsafe");
      bool tempReceiverSupportsBuiltinAccess = false;
      if (isMethodCallTempReceiver) {
        ir_lowerer::ArrayVectorAccessTargetInfo targetInfo;
        tempReceiverSupportsBuiltinAccess =
            statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                expr.args().front(), targetInfo, localsIn);
      }
      // A bare/builtin `at`/`at_unsafe` whose receiver is a key-value map must
      // be lowered through the key-value access path below, not the raw
      // array/vector emitter. This matters in particular for canonical
      // `/std/collections/ma p/at_unsafe` calls that get rewritten into a bare
      // builtin access form and re-emitted here.
      // hasKeyValueKinds/isKeyValueTarget alone can't tell
      // apart the stdlib map constructor's own internal
      // `args<Entry<K, V>>` pack parameter (which must keep deferring
      // here - that path already works) from a user-level
      // `args<map<K, V>>` pack element (which does not - it needs
      // emitBuiltinArrayAccess below instead). `isMapArgsPackElement`
      // (see IrLowererSharedTypes.h) names the distinguishing signal: a
      // bare `args<map<K,V>>` pack element's LocalInfo carries
      // keyValueKeyKind/keyValueValueKind but an EMPTY structTypeName,
      // unlike `args<Entry<K, V>>` (the map constructor's own internal
      // pack), whose structTypeName is always populated with a concrete
      // monomorphized entry-struct path. See docs/ReceiverTargetResolutionConsolidation.md.
      // This structTypeName-
      // emptiness check only covers a bare `Name`-kind receiver (a
      // direct args-pack-of-map local). The emission-side twin of this
      // gap - `isMapArgsPackElementTarget` in
      // IrLowererIndexedAccessEmit.cpp's emitBuiltinArrayAccess - covers
      // a `Call`-kind receiver (a nested pack-element access) instead,
      // and does NOT apply an equivalent structTypeName check there; see
      // that call site's comment. Neither `resolveCollectionPairTypeInfo`
      // nor `resolveArrayVectorAccessTargetInfo` bakes this
      // Name-vs-Call/structTypeName distinction into their own
      // args-pack-element resolution helpers - it is only applied here,
      // ad hoc, for the Name-receiver case.
      const bool isKeyValueAccessReceiverArgsPackOfMap =
          expr.args().front().kind() == HirExprKind::Name && [&]() {
            auto receiverLocalIt = localsIn.find(expr.args().front().name());
            return receiverLocalIt != localsIn.end() && receiverLocalIt->second.isArgsPack &&
                   isMapArgsPackElement(receiverLocalIt->second);
          }();
      const bool isKeyValueAccessTarget =
          (accessName == "at" || accessName == "at_unsafe") && !expr.args().empty() &&
          !isKeyValueAccessReceiverArgsPackOfMap &&
          ir_lowerer::resolveCollectionPairTypeInfo(expr.args().front(), localsIn, {})
              .isKeyValueTarget;
      // A same-path user definition overriding the canonical
      // canonical dynamic-array at(_unsafe) (or bare at/at_unsafe alias)
      // helper must win over the builtin raw array/vector access below -
      // otherwise a struct-returning override's call sites get the
      // builtin scalar-element access pattern instead of the user's own
      // body, corrupting the IR for any subsequent struct handling.
      HirDefinitionPtr directBuiltinAccessOverrideCallee =
          (accessName == "at" || accessName == "at_unsafe")
              ? statementsExprHelpers.resolveDirectHelperDefinition(expr)
              : nullptr;
      if (directBuiltinAccessOverrideCallee != nullptr) {
        if (!emitInlineDefinitionCall(expr, *directBuiltinAccessOverrideCallee, localsIn, true)) {
          return false;
        }
        return true;
      } else if (isKeyValueAccessTarget) {
        // Fall through to the key-value access handling further below.
      } else if (isMethodCallTempReceiver && !tempReceiverSupportsBuiltinAccess) {
        // Let normal helper lowering handle method calls on constructor- or
        // helper-backed temporaries instead of forcing builtin raw access.
      } else {
        if (expr.args().size() != 2) {
          error = accessName + " requires exactly two arguments";
          return false;
        }
        if (!emitBuiltinArrayAccess(
                accessName,
                expr.args()[0],
                expr.args()[1],
                localsIn,
                resolveStringTableTarget,
                0,
                [&](const HirExprView &targetCallExpr,
                    ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                  return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                      targetCallExpr, targetInfoOut, localsIn);
                },
                inferExprKind,
                isEntryArgsName,
                allocTempLocal,
                [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
                  return emitExpr(valueExpr, valueLocals);
                },
                emitStringIndexOutOfBounds,
                emitArrayIndexOutOfBounds,
                [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
                [&](IrOpcode opcode, uint64_t imm) {
                  IrLowererFunctionEmitter(instructions).emit(opcode, imm);
                },
                [&](size_t instructionIndex, uint64_t imm) {
                  patchJumpTarget(instructions, instructionIndex, static_cast<uint64_t>(imm));
                },
                error)) {
          return false;
        }
        return true;
      } // end if/else-if/else (directBuiltinAccessOverrideCallee != nullptr)
    } // end if (statementsExprHelpers.resolveBuiltinAccessName(expr, accessName))

    return std::nullopt;
  }

  // `count` of a string, as a method call the semantic product names or whose receiver it types as a string.
  RuleResult methodStringCountRule() {
    auto semanticQueryExprReturnsString = [&](const HirExprView &candidate) {
      if (!hasHirPublishedFacts()) {
        return false;
      }
      const auto *queryFact = ir_lowerer::findHirQueryFact(candidate);
      if (queryFact == nullptr) {
        return false;
      }
      const std::string queryType =
          resolveHirTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
      const std::string bindingType =
          resolveHirTypeText(queryFact->bindingTypeText, queryFact->bindingTypeTextId);
      return queryType == "string" || queryType == primec::collection_helpers::kRootedString ||
             bindingType == "string" || bindingType == primec::collection_helpers::kRootedString;
    };
    if (expr.isMethodCall && expr.args().size() == 1 &&
        (findHirMethodCallTarget(expr) == primec::collection_helpers::kRootedStringCount ||
         (isSimpleCallName(expr, "count") &&
          semanticQueryExprReturnsString(expr.args().front())))) {
      if (HirDefinitionPtr stringCountCallee = statementsExprHelpers.findDirectHelperDefinition(
              primec::collection_helpers::kRootedStringCount);
          stringCountCallee != nullptr) {
        HirBuiltExpr directStringCountExpr = expr.toExpr();
        directStringCountExpr.isMethodCall = false;
        directStringCountExpr.isFieldAccess = false;
        directStringCountExpr.mutableNamespacePrefix().clear();
        directStringCountExpr.setName(primec::collection_helpers::kRootedStringCount);
        directStringCountExpr.markRewritten();
        if (!emitInlineDefinitionCall(directStringCountExpr, *stringCountCallee, localsIn, true)) {
          return false;
        }
        return true;
      }
    }

    return std::nullopt;
  }

  // `count` of a string-valued receiver written as a method call: the stdlib helper, or the string length.
  RuleResult stringCountTargetRule() {
    if (expr.isMethodCall && expr.args().size() == 1 &&
        (resolveExprPath(expr) == primec::collection_helpers::kRootedStringCount ||
         isSimpleCallName(expr, "count"))) {
      const HirExprView stringCountTarget = expr.args().front();
      std::string stringAccessName;
      // `map.at(key)` returns the stored value (which may itself be a
      // string); a chained `.count()` on it must not be rewritten as a
      // string-character index of the map. Only treat the inner access as a
      // string index when its receiver is not a key/value map.
      const bool stringCountTargetIsKeyValueAccess =
          stringCountTarget.kind() == HirExprKind::Call && stringCountTarget.args().size() == 2 &&
          ir_lowerer::resolveCollectionPairTypeInfo(stringCountTarget.args().front(), localsIn, {})
              .isKeyValueTarget;
      if (!stringCountTargetIsKeyValueAccess && stringCountTarget.kind() == HirExprKind::Call &&
          stringCountTarget.args().size() == 2 &&
          getBuiltinArrayAccessName(stringCountTarget, stringAccessName) &&
          (stringAccessName == "at" || stringAccessName == "at_unsafe")) {
        HirBuiltExpr rewrittenStringTarget = stringCountTarget.toExpr();
        rewrittenStringTarget.isMethodCall = false;
        rewrittenStringTarget.isFieldAccess = false;
        rewrittenStringTarget.mutableNamespacePrefix().clear();
        rewrittenStringTarget.setName(canonicalKeyValueHelperPath(stringAccessName));
        if (!emitExpr(rewrittenStringTarget, localsIn)) {
          return false;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadStringLength, 0);
        return true;
      }
      auto semanticFactTypeText = [&](SymbolId typeTextId, const std::string &fallback) {
        if (hasHirPublishedFacts() && typeTextId != InvalidSymbolId) {
          const std::string resolvedTypeText = std::string(hirString(typeTextId));
          if (!resolvedTypeText.empty()) {
            return trimTemplateTypeText(resolvedTypeText);
          }
        }
        return trimTemplateTypeText(fallback);
      };
      auto semanticQueryReturnsString = [&]() {
        if (!hasHirPublishedFacts()) {
          return false;
        }
        const auto *queryFact = ir_lowerer::findHirQueryFact(stringCountTarget);
        if (queryFact == nullptr) {
          return false;
        }
        const std::string queryType =
            semanticFactTypeText(queryFact->queryTypeTextId, queryFact->queryTypeText);
        const std::string bindingType =
            semanticFactTypeText(queryFact->bindingTypeTextId, queryFact->bindingTypeText);
        return queryType == "string" || queryType == primec::collection_helpers::kRootedString ||
               bindingType == "string" || bindingType == primec::collection_helpers::kRootedString;
      };
      const bool hasDirectStringCountTarget =
          ((stringCountTarget.kind() == HirExprKind::Name ||
            stringCountTarget.kind() == HirExprKind::StringLiteral ||
            stringCountTarget.kind() == HirExprKind::Call) &&
           inferExprKind(stringCountTarget, localsIn) == LocalInfo::ValueKind::String) ||
          semanticQueryReturnsString();
      if (hasDirectStringCountTarget) {
        HirDefinitionPtr stringCountCallee = resolveMethodCallDefinition(expr, localsIn);
        if (stringCountCallee == nullptr) {
          stringCountCallee = statementsExprHelpers.findDirectHelperDefinition(
              primec::collection_helpers::kRootedStringCount);
        }
        if (stringCountCallee != nullptr) {
          HirBuiltExpr directStringCountExpr = expr.toExpr();
          directStringCountExpr.isMethodCall = false;
          directStringCountExpr.isFieldAccess = false;
          directStringCountExpr.mutableNamespacePrefix().clear();
          directStringCountExpr.setName(primec::collection_helpers::kRootedStringCount);
          directStringCountExpr.markRewritten();
          if (!emitInlineDefinitionCall(
                  directStringCountExpr, *stringCountCallee, localsIn, true)) {
            return false;
          }
          return true;
        }
        if (!emitExpr(stringCountTarget, localsIn)) {
          return false;
        }
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadStringLength, 0);
        return true;
      }
    }

    return std::nullopt;
  }

  // `count` and `capacity` of the builtin collections, with the key-value and vector metadata fast paths first.
  RuleResult countAccessRule() {
    HirBuiltExpr countAccessExpr = expr.toExpr();
    if (!expr.isMethodCall && expr.args().size() == 1) {
      auto resolveSourceQueryPath = [&](const HirExprView &callExpr) {
        if (!hasHirPublishedFacts()) {
          return std::string{};
        }
        std::vector<std::pair<int, int>> sourcePositions;
        if (callExpr.sourceLine != 0 && callExpr.sourceColumn != 0) {
          sourcePositions.emplace_back(callExpr.sourceLine, callExpr.sourceColumn);
        }
        if (!callExpr.args().empty() && callExpr.args().front().sourceLine != 0 &&
            callExpr.args().front().sourceColumn != 0) {
          sourcePositions.emplace_back(callExpr.args().front().sourceLine,
                                       callExpr.args().front().sourceColumn);
        }
        for (const auto &queryFact : hirQueryFacts()) {
          const bool sameSourcePosition = std::any_of(
              sourcePositions.begin(), sourcePositions.end(), [&](const auto &sourcePosition) {
                return queryFact.sourceLine == sourcePosition.first &&
                       queryFact.sourceColumn == sourcePosition.second;
              });
          if (!sameSourcePosition) {
            continue;
          }
          const std::string_view callName = queryFact.callNameId != InvalidSymbolId
                                                ? hirString(queryFact.callNameId)
                                                : std::string_view(queryFact.callName);
          if (callName != callExpr.name() &&
              (callExpr.sourceName().empty() || callName != callExpr.sourceName())) {
            continue;
          }
          if (queryFact.resolvedPathId == InvalidSymbolId) {
            return std::string{};
          }
          return std::string(hirString(queryFact.resolvedPathId));
        }
        return std::string{};
      };
      if (const auto *metadata = statementsExprHelpers.keyValueHelperMetadata();
          metadata != nullptr) {
        std::string semanticHelperName;
        const std::string semanticResolvedPath = resolveSourceQueryPath(expr);
        if (!semanticResolvedPath.empty() &&
            resolvePublishedStdlibSurfaceMemberName(
                semanticResolvedPath, metadata->id, semanticHelperName) &&
            semanticHelperName == "count") {
          if (HirDefinitionPtr semanticCountDef =
                  statementsExprHelpers.findDirectHelperDefinition(semanticResolvedPath);
              semanticCountDef != nullptr) {
            HirBuiltExpr directCountExpr = expr.toExpr();
            directCountExpr.setName(semanticResolvedPath);
            directCountExpr.mutableNamespacePrefix().clear();
            directCountExpr.markRewritten();
            if (!emitInlineDefinitionCall(directCountExpr, *semanticCountDef, localsIn, true)) {
              return false;
            }
            return true;
          }
        }
      }

      if (bool keyValueCountHandled = false; !statementsExprHelpers.tryEmitKeyValueCountFastPath(
              expr, countAccessExpr, localsIn, emitInlineDefinitionCall, keyValueCountHandled)) {
        return false;
      } else if (keyValueCountHandled) {
        return true;
      }
    } // end if (!expr.isMethodCall && expr.args.size() == 1) [key-value count fast path]

    if (!countAccessExpr.isMethodCall && countAccessExpr.args().size() == 1) {
      std::string vectorMetadataHelperName;
      const std::string vectorMetadataPath = resolveExprPath(countAccessExpr);
      if ((resolveVectorHelperAliasName(countAccessExpr, vectorMetadataHelperName) &&
           (vectorMetadataHelperName == "count" || vectorMetadataHelperName == "capacity")) ||
          (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCount &&
           (vectorMetadataHelperName = "count", true)) ||
          (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCapacity &&
           (vectorMetadataHelperName = "capacity", true))) {
        if (HirDefinitionPtr directVectorMetadataCallee =
                statementsExprHelpers.resolveDirectHelperDefinition(countAccessExpr);
            directVectorMetadataCallee != nullptr &&
            !directVectorMetadataCallee->parameters.empty()) {
          std::string receiverTypeName;
          std::vector<std::string> receiverTemplateArgs;
          if (extractFirstBindingTypeTransform(directVectorMetadataCallee->parameters.front(),
                                               receiverTypeName,
                                               receiverTemplateArgs) &&
              normalizeCollectionBindingTypeName(receiverTypeName) == "map") {
            if (!emitInlineDefinitionCall(
                    countAccessExpr, *directVectorMetadataCallee, localsIn, true)) {
              return false;
            }
            return true;
          }
        }
      }
    }

    const auto countAccessResult = tryEmitCountAccessCall(
        countAccessExpr,
        localsIn,
        isArrayCountCall,
        isVectorCapacityCall,
        isStringCountCall,
        isEntryArgsName,
        [&](const HirExprView &targetExpr, const LocalMap &targetLocals) {
          if (hasHirPublishedFacts()) {
            if (const auto *queryFact = ir_lowerer::findHirQueryFact(targetExpr);
                queryFact != nullptr) {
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
              if (queryType == "string" || queryType == primec::collection_helpers::kRootedString ||
                  bindingType == "string" ||
                  bindingType == primec::collection_helpers::kRootedString) {
                return false;
              }
            }
          }
          const auto targetInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              [&](const HirExprView &targetCallExpr,
                  ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                    targetCallExpr, targetInfoOut, targetLocals);
              });
          const std::string structPath = inferStructExprPath(targetExpr, targetLocals);
          const bool isCollectionVectorTarget =
              statementsExprHelpers.isCollectionVectorRecordTypePath(structPath);
          const bool isExperimentalKeyValueTarget =
              structPath == keyValueStorageStructRootPath() ||
              statementsExprHelpers.matchesGeneratedSpecializedType(structPath, "map", "Map");
          const bool isSemanticKeyValueTarget =
              ir_lowerer::resolveCollectionPairTypeInfo(targetExpr, targetLocals, {})
                  .isKeyValueTarget;
          const bool isExperimentalSoaVectorTarget =
              structPath == collection_paths::memberPath(collection_paths::kSoaFolder,
                                                         collection_paths::kSoaVectorTypeName) ||
              structPath.rfind(
                  collection_paths::specializedTypePrefix(collection_paths::kSoaFolder,
                                                          collection_paths::kSoaVectorTypeName),
                  0) == 0;
          return targetInfo.isArrayOrVectorTarget ||
                 structPath == primec::collection_helpers::kRootedArray ||
                 structPath == primec::collection_helpers::kRootedVector ||
                 structPath == "/Buffer" || structPath == primec::collection_helpers::kRootedMap ||
                 structPath == primec::collection_helpers::kRootedSoa || isCollectionVectorTarget ||
                 isExperimentalKeyValueTarget || isSemanticKeyValueTarget ||
                 isExperimentalSoaVectorTarget;
        },
        [&](const HirExprView &targetExpr, const LocalMap &targetLocals) {
          const auto targetInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              [&](const HirExprView &targetCallExpr,
                  ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                    targetCallExpr, targetInfoOut, targetLocals);
              });
          const std::string structPath = inferStructExprPath(targetExpr, targetLocals);
          return (targetInfo.isArrayOrVectorTarget && targetInfo.isVectorTarget) ||
                 statementsExprHelpers.isCollectionVectorRecordTypePath(structPath);
        },
        [&](const HirExprView &targetExpr, const LocalMap &targetLocals) {
          const auto targetInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              [&](const HirExprView &targetCallExpr,
                  ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                    targetCallExpr, targetInfoOut, targetLocals);
              });
          const std::string structPath = inferStructExprPath(targetExpr, targetLocals);
          return (targetInfo.isArrayOrVectorTarget && targetInfo.isVectorTarget) ||
                 statementsExprHelpers.isCollectionVectorRecordTypePath(structPath);
        },
        inferExprKind,
        resolveStringTableTarget,
        [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
          return emitExpr(valueExpr, valueLocals);
        },
        [&](IrOpcode opcode, uint64_t imm) {
          IrLowererFunctionEmitter(instructions).emit(opcode, imm);
        },
        error);
    if (countAccessResult == CountAccessCallEmitResult::Emitted) {
      return true;
    }
    if (countAccessResult == CountAccessCallEmitResult::Error) {
      return false;
    }
    const auto countFallbackResult = tryEmitNonMethodCountFallback(
        expr,
        [&](const HirExprView &callExpr) { return isArrayCountCall(callExpr, localsIn); },
        [&](const HirExprView &callExpr) { return isStringCountCall(callExpr, localsIn); },
        [&](const HirExprView &callExpr) {
          return resolveMethodCallDefinition(callExpr, localsIn);
        },
        [&](const HirExprView &callExpr, const HirDefinitionView &callee) {
          return emitInlineDefinitionCall(callExpr, callee, localsIn, true);
        },
        error);
    if (countFallbackResult == CountMethodFallbackResult::Emitted) {
      return true;
    }
    if (countFallbackResult == CountMethodFallbackResult::Error) {
      return false;
    }
    return std::nullopt;
  }
};

} // namespace

std::optional<bool> tryLowerCountAccessCall(const CountAccessServices &services,
                                            const HirExprView &expr,
                                            const LocalMap &localsIn) {
  return CountAccessRules(services, expr, localsIn).lower();
}

} // namespace primec::ir_lowerer
