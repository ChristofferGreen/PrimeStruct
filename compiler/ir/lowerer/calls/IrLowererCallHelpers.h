#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "calls/IrLowererCallHelperTypes.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ir/Ir.h"
#include "primec/ast/Ast.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// `stringTableCount` arguments of the string-access emitters may carry this flag
// (set when lowering for the VM target): runtime string indices that are not
// module-table entries then fall back to LoadStringByteDynamic instead of
// faulting.
inline constexpr size_t DynamicStringTableFlag = size_t{1} << 62;

using ResolveDefinitionCallFn = std::function<HirDefinitionPtr(const HirExprView &)>;
using DefinitionExistsFn = std::function<bool(const std::string &)>;

struct CallResolutionAdapters {
  ExprStringFn resolveExprPath{};
  ExprPredicateFn isTailCallCandidate{};
  DefinitionExistsFn definitionExists{};
};
struct EntryCallResolutionSetup {
  CallResolutionAdapters adapters{};
  bool hasTailExecution = false;
};

HirDefinitionPtr
resolveDefinitionCall(const HirExprView &callExpr,
                      const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                      const ExprStringFn &resolveExprPath);
ResolveDefinitionCallFn
makeResolveDefinitionCall(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                          const ExprStringFn &resolveExprPath);

CallResolutionAdapters
makeCallResolutionAdapters(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                           const std::unordered_map<std::string, std::string> &importAliases);
// The call path rules the semantic-product coverage checks (compiler/ir/src/product_validation) share with the lowerer.
bool resolvesToPublishedDefinitionFamilyTarget(const std::string &resolvedPath);
std::string resolveCallPathFromPublishedLookups(const HirExprView &expr);
bool isBridgeHelperCall(const HirExprView &expr, const std::string &resolvedPath);
bool isPublishedCollectionBridgeStdlibSurfaceId(std::optional<StdlibSurfaceId> surfaceId);
bool isResidualBridgeHelperPath(const std::string &resolvedPath);
EntryCallResolutionSetup
buildEntryCallResolutionSetup(const HirDefinitionView &entryDef,
                              bool definitionReturnsVoid,
                              const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                              const std::unordered_map<std::string, std::string> &importAliases);
ExprStringFn
makeResolveCallPathFromScope(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                             const std::unordered_map<std::string, std::string> &importAliases);
ExprPredicateFn
makeIsTailCallCandidate(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                        const ExprStringFn &resolveExprPath);
DefinitionExistsFn
makeDefinitionExistsByPath(const std::unordered_map<std::string, HirDefinitionPtr> &defMap);

std::string
resolveCallPathFromScope(const HirExprView &expr,
                         const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                         const std::unordered_map<std::string, std::string> &importAliases);

bool isTailCallCandidate(const HirExprView &expr,
                         const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                         const ExprStringFn &resolveExprPath);
bool isKeyValueStorageStructPath(std::string_view path);

// A statement that discards the result of a definition it just emitted with `requireValue` false. An inlined callee
// leaves its result on the stack in that case (its last instruction loads the return local), while a real call has
// already popped it, so the pop is only added after an inlined result and a statement keeps one stack depth on both.
void dropInlinedStatementResult(std::vector<IrInstruction> &instructions, bool calleeReturnsVoid);

bool hasTailExecutionCandidate(const HirExprViewRange &statements,
                               bool definitionReturnsVoid,
                               const ExprPredicateFn &isTailCallCandidate);
ResolvedInlineCallResult emitResolvedInlineDefinitionCall(
    const HirExprView &callExpr,
    HirDefinitionPtr callee,
    const std::function<bool(const HirExprView &, const HirDefinitionView &)>
        &emitInlineDefinitionCall,
    std::string &error);
// TODO-5304: test-only. This overload has no LocalMap and no
// isCollectionAccessReceiverExpr classifier, so it always dispatches into
// tryEmitInlineCallWithCountFallbacksImpl with an empty classifier - a call
// shape no production caller ever produces (the sole production entry point
// is tryEmitInlineCallDispatchWithLocals below, which always supplies a real
// classifier via LocalMap-derived receiver facts). Kept only so
// tryEmitInlineCallWithCountFallbacksImpl's own internal fallback logic can
// be unit-tested in isolation from LocalMap plumbing (see TODO-5302 round
// 10's fail-fast note on this exact overload in
// IrLowererInlineNativeCallDispatch.cpp). Do not add a production call site
// for this overload; add one for tryEmitInlineCallDispatchWithLocals
// instead.
InlineCallDispatchResult tryEmitInlineCallWithCountFallbacks(
    const HirExprView &expr,
    const ExprPredicateFn &isArrayCountCall,
    const ExprPredicateFn &isStringCountCall,
    const ExprPredicateFn &isVectorCapacityCall,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &, const HirDefinitionView &)>
        &emitInlineDefinitionCall,
    std::string &error);
InlineCallDispatchResult tryEmitInlineCallWithCountFallbacks(
    const HirExprView &expr,
    const ExprPredicateFn &isArrayCountCall,
    const ExprPredicateFn &isStringCountCall,
    const ExprPredicateFn &isVectorCapacityCall,
    const ExprPredicateFn &isCollectionAccessReceiverExpr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &, const HirDefinitionView &)>
        &emitInlineDefinitionCall,
    std::string &error);
// The semanticProgram default of nullptr exists only so unit tests can
// exercise this function's LocalMap-based dispatch logic in isolation from
// semantic-product plumbing. The sole production call site (in
// IrLowererLowerEmitExprTailDispatch.h) always supplies a real, non-null
// semantic product - IrLowererLower.cpp hard-errors before lowering starts
// when one is absent, so a null-semanticProgram call can never happen in a
// real compiled program.
InlineCallDispatchResult tryEmitInlineCallDispatchWithLocals(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isArrayCountCall,
    const ExprLocalsPredicateFn &isStringCountCall,
    const ExprLocalsPredicateFn &isVectorCapacityCall,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &)>
        &emitInlineDefinitionCall,
    std::string &error,
    const ExprLocalsValueKindFn &inferExprKind = {});
UnsupportedNativeCallResult emitUnsupportedNativeCallDiagnostic(
    const HirExprView &expr,
    const std::function<bool(const HirExprView &, std::string &)> &tryGetPrintBuiltinName,
    std::string &error);
UnsupportedNativeCallResult emitUnsupportedNativeCallDiagnostic(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, std::string &)> &tryGetPrintBuiltinName,
    std::string &error);
BufferBuiltinDispatchResult tryEmitBufferBuiltinDispatchWithLocals(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const std::string &)> &valueKindFromTypeName,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<int32_t(int32_t)> &allocLocalRange,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const EmitInstructionFn &emitInstruction,
    std::string &error);
// Callbacks the native tail dispatch needs from the lowerer. Members a caller does not
// need stay empty (the classifiers) or zero (stringTableCount). The production caller is
// IrLowererLowerEmitExprTailDispatch.h; tests fill only what a case exercises.
struct NativeCallTailDispatchHooks {
  std::function<bool(const HirExprView &, std::string &)> tryGetMathBuiltinName;
  std::function<bool(const std::string &)> isSupportedMathBuiltinName;
  ExprLocalsPredicateFn isArrayCountCall;
  ExprLocalsPredicateFn isVectorCapacityCall;
  ExprLocalsPredicateFn isStringCountCall;
  ExprLocalsPredicateFn isEntryArgsName;
  std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
      resolveStringTableTarget;
  size_t stringTableCount = 0;
  ExprLocalsPredicateFn emitExpr;
  ResolveCallCollectionPairTypeInfoFn resolveCallCollectionPairTypeInfo{};
  ResolveCallArrayVectorAccessTargetInfoFn resolveCallArrayVectorAccessTargetInfo{};
  std::function<bool(const HirExprView &, std::string &)> tryGetPrintBuiltinName;
  ExprLocalsValueKindFn inferExprKind;
  Int32ProviderFn allocTempLocal;
  ActionFn emitStringIndexOutOfBounds;
  ActionFn emitMapKeyNotFound;
  ActionFn emitArrayIndexOutOfBounds;
  SizeProviderFn instructionCount;
  EmitInstructionFn emitInstruction;
  PatchInstructionImmFn patchInstructionImm;
};
// The semanticProgram default of nullptr exists only so unit tests can exercise the shared
// dispatch logic without semantic-product plumbing; the production caller always supplies a
// real semantic product (IrLowererLower.cpp hard-errors before lowering when it is absent).
NativeCallTailDispatchResult
tryEmitNativeCallTailDispatchWithLocals(const HirExprView &expr,
                                        const LocalMap &localsIn,
                                        const NativeCallTailDispatchHooks &hooks,
                                        std::string &error);
CollectionPairTypeInfo resolveCollectionPairTypeInfo(
    const HirExprView &target,
    const LocalMap &localsIn,
    const ResolveCallCollectionPairTypeInfoFn &resolveCallCollectionPairTypeInfo);
CollectionPairTypeInfo resolveCollectionPairTypeInfo(const HirExprView &target,
                                                     const LocalMap &localsIn);
bool inferForwardedCollectionPairTypeInfo(
    const HirExprView &target,
    const HirDefinitionView &callee,
    const LocalMap &localsIn,
    const ResolveCallCollectionPairTypeInfoFn &resolveCallCollectionPairTypeInfo,
    CollectionPairTypeInfo &targetInfoOut);
bool validateCollectionPairTypeInfo(const CollectionPairTypeInfo &targetInfo,
                                 const std::string &accessName,
                                 std::string &error);
SemanticStringAccessTargetKind
classifyAccessTargetSemanticStringKind(const HirExprView &targetExpr);
ArrayVectorAccessTargetInfo resolveArrayVectorAccessTargetInfo(
    const HirExprView &target,
    const LocalMap &localsIn,
    const ResolveCallArrayVectorAccessTargetInfoFn &resolveCallArrayVectorAccessTargetInfo);
ArrayVectorAccessTargetInfo resolveArrayVectorAccessTargetInfo(const HirExprView &target,
                                                               const LocalMap &localsIn);
bool validateArrayVectorAccessTargetInfo(const ArrayVectorAccessTargetInfo &targetInfo, std::string &error);
// Whether `accessExpr` (`at`/`at_unsafe` with a receiver and an index) reads an element of a
// builtin `vector<vector<T>>`: an inline vector record whose address the access yields.
bool isNestedBuiltinVectorElementAccess(const HirExprView &accessExpr, const LocalMap &localsIn);
StringTableAccessEmitResult tryEmitStringTableAccessLoad(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const ActionFn &emitStringIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool emitArrayVectorIndexedAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const ResolveCallArrayVectorAccessTargetInfoFn &resolveCallArrayVectorAccessTargetInfo,
    const ExprLocalsValueKindFn &inferExprKind,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const ActionFn &emitArrayIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool emitArrayVectorIndexedAccess(const std::string &accessName,
                                  const HirExprView &targetExpr,
                                  const HirExprView &indexExpr,
                                  const LocalMap &localsIn,
                                  const ExprLocalsValueKindFn &inferExprKind,
                                  const Int32ProviderFn &allocTempLocal,
                                  const ExprLocalsPredicateFn &emitExpr,
                                  const ActionFn &emitArrayIndexOutOfBounds,
                                  const SizeProviderFn &instructionCount,
                                  const EmitInstructionFn &emitInstruction,
                                  const PatchInstructionImmFn &patchInstructionImm,
                                  std::string &error);
bool emitBuiltinArrayAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    size_t stringTableCount,
    const ResolveCallArrayVectorAccessTargetInfoFn &resolveCallArrayVectorAccessTargetInfo,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const ActionFn &emitStringIndexOutOfBounds,
    const ActionFn &emitArrayIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool emitBuiltinArrayAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ResolveCallArrayVectorAccessTargetInfoFn &resolveCallArrayVectorAccessTargetInfo,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const ActionFn &emitStringIndexOutOfBounds,
    const ActionFn &emitArrayIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool emitBuiltinArrayAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    size_t stringTableCount,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const ActionFn &emitStringIndexOutOfBounds,
    const ActionFn &emitArrayIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool emitBuiltinArrayAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const ActionFn &emitStringIndexOutOfBounds,
    const ActionFn &emitArrayIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
NonLiteralStringAccessTargetResult
validateNonLiteralStringAccessTarget(const HirExprView &targetExpr,
                                     const LocalMap &localsIn,
                                     const ExprLocalsValueKindFn &inferExprKind,
                                     const ExprLocalsPredicateFn &isEntryArgsName,
                                     std::string &error);
bool resolveValidatedAccessIndexKind(const HirExprView &indexExpr,
                                     const LocalMap &localsIn,
                                     const std::string &accessName,
                                     const ExprLocalsValueKindFn &inferExprKind,
                                     LocalInfo::ValueKind &indexKindOut,
                                     std::string &error);
IrOpcode keyValueKeyCompareOpcode(LocalInfo::ValueKind keyValueKeyKind);
KeyValueLookupStringKeyResult tryResolveKeyValueLookupStringKey(
    LocalInfo::ValueKind keyValueKeyKind,
    const HirExprView &lookupKeyExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    int32_t &stringIndexOut,
    std::string &error);
KeyValueLookupKeyLocalEmitResult tryEmitKeyValueLookupStringKeyLocal(
    LocalInfo::ValueKind keyValueKeyKind,
    const HirExprView &lookupKeyExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<void(int32_t)> &emitPushI32,
    const std::function<void(int32_t)> &emitStoreLocal,
    int32_t keyLocal,
    std::string &error);
bool emitKeyValueLookupNonStringKeyLocal(LocalInfo::ValueKind keyValueKeyKind,
                                         const HirExprView &lookupKeyExpr,
                                         const LocalMap &localsIn,
                                         const ExprLocalsValueKindFn &inferExprKind,
                                         const ExprLocalsPredicateFn &emitExpr,
                                         const std::function<void(int32_t)> &emitStoreLocal,
                                         int32_t keyLocal,
                                         std::string &error);
bool emitKeyValueLookupKeyLocal(
    LocalInfo::ValueKind keyValueKeyKind,
    const HirExprView &lookupKeyExpr,
    const LocalMap &localsIn,
    const Int32ProviderFn &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprLocalsPredicateFn &emitExpr,
    const std::function<void(int32_t)> &emitPushI32,
    const std::function<void(int32_t)> &emitStoreLocal,
    int32_t &keyLocalOut,
    std::string &error);
bool emitKeyValueLookupTargetPointerLocal(const HirExprView &targetExpr,
                                          const LocalMap &localsIn,
                                          const Int32ProviderFn &allocTempLocal,
                                          const ExprLocalsPredicateFn &emitExpr,
                                          const std::function<void(int32_t)> &emitStoreLocal,
                                          int32_t &ptrLocalOut);
KeyValueLookupLoopLocals emitKeyValueLookupLoopSearchScaffold(
    int32_t ptrLocal,
    int32_t keyLocal,
    LocalInfo::ValueKind keyValueKeyKind,
    const Int32ProviderFn &allocTempLocal,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm);
void emitKeyValueLookupAccessEpilogue(
    const std::string &accessName,
    int32_t ptrLocal,
    int32_t indexLocal,
    int32_t countLocal,
    const ActionFn &emitMapKeyNotFound,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm);
bool emitKeyValueLookupAccess(
    const std::string &accessName,
    LocalInfo::ValueKind keyValueKeyKind,
    const std::string &mapStructTypeName,
    const HirExprView &targetExpr,
    const HirExprView &lookupKeyExpr,
    const LocalMap &localsIn,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const ActionFn &emitMapKeyNotFound,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool emitKeyValueLookupContains(
    LocalInfo::ValueKind keyValueKeyKind,
    const std::string &mapStructTypeName,
    const HirExprView &targetExpr,
    const HirExprView &lookupKeyExpr,
    const LocalMap &localsIn,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool emitBuiltinCanonicalMapInsertOverwriteOrGrow(
    int32_t valuesLocal,
    int32_t valuesWrapperLocal,
    int32_t ptrLocal,
    int32_t keyLocal,
    int32_t valueLocal,
    LocalInfo::ValueKind keyValueKeyKind,
    const Int32ProviderFn &allocTempLocal,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm);
void emitStringAccessLoad(
    const std::string &accessName,
    int32_t indexLocal,
    LocalInfo::ValueKind indexKind,
    size_t stringLength,
    int32_t stringIndex,
    const ActionFn &emitStringIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm);
void emitArrayVectorAccessLoad(
    const std::string &accessName,
    int32_t ptrLocal,
    int32_t indexLocal,
    LocalInfo::ValueKind indexKind,
    bool isVectorTarget,
    uint64_t arrayHeaderSlots,
    int32_t elementSlotCount,
    bool loadElementValue,
    const Int32ProviderFn &allocTempLocal,
    const ActionFn &emitArrayIndexOutOfBounds,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    bool packedBytes = false);
KeyValueLookupLoopLocals emitKeyValueLookupLoopLocals(
    int32_t ptrLocal,
    const Int32ProviderFn &allocTempLocal,
    const EmitInstructionFn &emitInstruction);
KeyValueLookupLoopConditionAnchors emitKeyValueLookupLoopCondition(
    int32_t indexLocal,
    int32_t countLocal,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction);
KeyValueLookupLoopMatchAnchors emitKeyValueLookupLoopMatchCheck(
    int32_t ptrLocal,
    int32_t indexLocal,
    int32_t keyLocal,
    LocalInfo::ValueKind keyValueKeyKind,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction);
void emitKeyValueLookupLoopAdvanceAndPatch(
    size_t jumpNotMatch,
    size_t jumpLoopEnd,
    size_t jumpFound,
    size_t loopStart,
    int32_t indexLocal,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm);
void emitKeyValueLookupAtKeyNotFoundGuard(
    int32_t indexLocal,
    int32_t countLocal,
    const ActionFn &emitMapKeyNotFound,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm);
void emitKeyValueLookupContainsResult(
    int32_t indexLocal,
    int32_t countLocal,
    const EmitInstructionFn &emitInstruction);
void emitKeyValueLookupValueLoad(
    int32_t ptrLocal,
    int32_t indexLocal,
    const EmitInstructionFn &emitInstruction);
bool emitKeyValueLookupTryAt(
    LocalInfo::ValueKind keyValueKeyKind,
    const std::string &mapStructTypeName,
    const HirExprView &targetExpr,
    const HirExprView &lookupKeyExpr,
    const LocalMap &localsIn,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const PatchInstructionImmFn &patchInstructionImm,
    std::string &error);
bool validateKeyValueLookupKeyKind(LocalInfo::ValueKind keyValueKeyKind,
                              LocalInfo::ValueKind lookupKeyKind,
                              std::string &error);
CountMethodFallbackResult tryEmitNonMethodCountFallback(
    const HirExprView &expr,
    const ExprPredicateFn &isArrayCountCall,
    const ExprPredicateFn &isStringCountCall,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveMethodCallDefinition,
    const std::function<bool(const HirExprView &, const HirDefinitionView &)>
        &emitInlineDefinitionCall,
    std::string &error,
    ExprPredicateFn isCollectionAccessReceiverExpr = {});

bool buildOrderedCallArguments(const HirExprView &callExpr,
                               const HirExprViewRange &params,
                               std::vector<HirExprPtr> &ordered,
                               std::string &error);
bool buildOrderedCallArgumentsWithPackedArgs(const HirExprView &callExpr,
                                             const HirExprViewRange &params,
                                             std::vector<HirExprPtr> &ordered,
                                             std::vector<HirExprPtr> &packedArgs,
                                             size_t &packedParamIndex,
                                             std::string &error);
bool definitionHasTransform(const HirDefinitionView &def, const std::string &transformName);
bool isStructConstructorCallShape(const HirExprView &expr);
bool isStructTransformName(const std::string &name);
bool isStructDefinition(const HirDefinitionView &def);
// The same, answering from the semantic product's type metadata first when the HIR in scope carries it.
bool isStructDefinitionWithProduct(const HirDefinitionView &def);
bool isStructHelperDefinition(const HirDefinitionView &def,
                              const std::unordered_set<std::string> &structNames,
                              std::string &parentStructPathOut);
Expr makeStructHelperThisParam(const std::string &structPath, bool isMutable);
bool isStaticFieldBinding(const HirExprView &expr);
bool collectInstanceStructFieldParams(const HirDefinitionView &structDef,
                                      std::vector<Expr> &paramsOut,
                                      std::string &error);
bool buildInlineCallParameterList(const HirDefinitionView &callee,
                                  const std::unordered_set<std::string> &structNames,
                                  std::vector<Expr> &paramsOut,
                                  std::string &error);
bool buildInlineCallOrderedArguments(const HirExprView &callExpr,
                                     const HirDefinitionView &callee,
                                     const std::unordered_set<std::string> &structNames,
                                     const LocalMap &callerLocals,
                                     std::vector<Expr> &paramsOut,
                                     std::vector<HirExprPtr> &orderedArgsOut,
                                     std::vector<HirExprPtr> &packedArgsOut,
                                     size_t &packedParamIndexOut,
                                     std::string &error);
HirDefinitionPtr
resolveDefinitionByPath(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                        const std::string &definitionPath);
std::string
resolveDefinitionNamespacePrefix(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                                 const std::string &definitionPath);

} // namespace primec::ir_lowerer
