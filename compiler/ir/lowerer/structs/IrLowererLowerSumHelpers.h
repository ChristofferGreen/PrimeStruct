#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using StructSlotLayout = StructSlotLayoutInfo;

struct LoweredSumVariantSelection {
  HirDefinitionPtr sumDef = nullptr;
  const HirSumVariant *variant = nullptr;
  HirExprPtr payloadExpr = nullptr;
  LocalInfo::ValueKind payloadKind = LocalInfo::ValueKind::Unknown;
  std::string payloadStructPath;
  std::string payloadLifecyclePath;
  int32_t payloadSlotCount = 1;
  bool payloadIsAggregate = false;
};

struct LoweredSumPayloadStorageInfo {
  LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
  std::string structPath;
  // The path the copy and destroy helpers of the payload are found by: `structPath`, or the
  // builtin vector element path of a `vector<T>` payload, whose record owns a buffer.
  std::string lifecyclePath;
  int32_t slotCount = 1;
  bool isAggregate = false;
  // TODO-5248: Pointer<T>/Reference<T> payloads (e.g. Maybe<Pointer<T>>)
  // store as a single Int64 address slot (valueKind above), but reading
  // the payload back out (pick binding) needs the pointee element type
  // to reconstruct a proper Kind::Pointer local, not just a raw Int64.
  bool isPointerLike = false;
  std::string pointerElementTypeText;
};

enum class LoweredSumPickEmitResult {
  NotMatched,
  Emitted,
  Error,
};

class SumHelpersContext {
public:
  SumHelpersContext(LowerSetupStageState &setupStage,
                    LowerReturnEmitStageState &stateOut,
                    const CallResolutionAdapters &callResolutionAdapters,
                    std::string &error);

  bool isLowerableSumDefinition(const HirDefinitionView &def);
  const HirSumVariant *findSumVariantByName(const HirDefinitionView &sumDef,
                                            const std::string &variantName);
  bool isStdlibResultSumDefinition(const HirDefinitionView &sumDef);
  bool isLegacyResultOkCall(const HirExprView &expr);
  std::string stripGeneratedResultHelperSuffix(std::string helperPath);
  bool isStdlibResultVariantHelperCall(const HirExprView &expr, const std::string &variantName);
  unsigned stdlibResultVariantHelperPayloadIndex(const HirExprView &expr);
  bool isLegacyResultMapCall(const HirExprView &expr);
  bool isLegacyResultAndThenCall(const HirExprView &expr);
  bool isLegacyResultMap2Call(const HirExprView &expr);
  std::string sumPayloadTypeText(const HirSumVariant &variant);
  bool splitPointerLikePayloadTypeText(const std::string &typeText, std::string &elementTypeTextOut);
  LocalInfo::ValueKind pointerLikePayloadValueKind(const std::string &typeText);
  LocalInfo::ValueKind valueKindOrPointerLikeFromTypeName(const std::string &typeText);
  void applyStdlibResultSumInfoToLocal(const HirDefinitionView &sumDef, LocalInfo &info);
  HirDefinitionPtr declaredStdlibResultSumReturn(const HirDefinitionView &def);
  bool resolveSumPayloadStorageInfo(const HirDefinitionView &sumDef,
                                    const HirSumVariant &variant,
                                    LoweredSumPayloadStorageInfo &infoOut);
  bool
  resolvePublishedSumPayloadStorageInfo(const HirDefinitionView &sumDef,
                                        const SemanticProgramSumVariantMetadata &publishedVariant,
                                        LoweredSumPayloadStorageInfo &infoOut);
  HirDefinitionPtr resolveSumDefinitionByPath(const std::string &path);
  HirDefinitionPtr resolveSumDefinitionForTypeText(const std::string &typeText,
                                                   const std::string &namespacePrefix);
  HirDefinitionPtr resolveSumDefinitionForLocalInfo(const LocalInfo &info);
  std::string unsupportedSumPayloadError(const HirDefinitionView &sumDef,
                                         const HirSumVariant &variant);
  bool resolveSemanticProductSumVariantMetadata(
      const HirDefinitionView &sumDef,
      const HirSumVariant &variant,
      std::string_view operationLabel,
      const SemanticProgramSumVariantMetadata *&publishedVariantOut);
  bool resolveSemanticProductSumVariantTag(const HirDefinitionView &sumDef,
                                           const HirSumVariant &variant,
                                           std::string_view operationLabel,
                                           int32_t &tagValueOut);
  bool resolveSemanticProductSumPayloadStorageInfo(const HirDefinitionView &sumDef,
                                                   const HirSumVariant &variant,
                                                   std::string_view operationLabel,
                                                   LoweredSumPayloadStorageInfo &infoOut);
  bool loweredSumSlotCount(const HirDefinitionView &sumDef, int32_t &totalSlotsOut);
  const HirSumVariant *defaultUnitVariant(const HirDefinitionView &sumDef);
  const HirSumVariant *unitVariantForNameExpr(const HirDefinitionView &sumDef,
                                              const HirExprView &expr);
  const HirSumVariant *unitVariantForConstructorArg(const HirDefinitionView &sumDef,
                                                    const HirExprView &arg);
  const HirSumVariant *payloadVariantForConstructorArg(const HirDefinitionView &sumDef,
                                                       const HirExprView &arg);
  const HirSumVariant *firstUnsupportedSumPayloadVariant(const HirDefinitionView &sumDef);
  bool selectExplicitSumVariantForConstructor(const HirExprView &initializer,
                                              const HirDefinitionView &targetSum,
                                              LoweredSumVariantSelection &selectionOut);
  bool selectSumVariantForInitializer(const HirExprView &initializer,
                                      const HirDefinitionView &targetSum,
                                      const LocalMap &valueLocals,
                                      LoweredSumVariantSelection &selectionOut);
  void emitLoweredSumHeader(int32_t baseLocal, int32_t totalSlots);
  // Keeps every slot of a sum block of `structPath` inside the frame of the function that copies it (a no-op for a
  // struct).
  void emitKeepSumBlockInFrame(const std::string &structPath);
  std::optional<bool> emitPackedResultIntoSum(const HirDefinitionView &sumDef,
                                              int32_t baseLocal,
                                              const std::function<bool()> &emitPackedValue);
  bool emitLoweredSumConstructionIntoLocal(int32_t baseLocal,
                                           const HirDefinitionView &sumDef,
                                           const HirExprView &initializer,
                                           const LocalMap &valueLocals);
  // A legacy `Result.ok(x)` that feeds a parameter of the stdlib Result sum `targetPath`: builds the sum in
  // fresh locals and pushes its address. nullopt when `arg` is no such call or the target no such sum.
  std::optional<bool> emitLegacyResultOkAsSumPointer(const HirExprView &arg,
                                                     const std::string &targetPath,
                                                     const LocalMap &valueLocals);
  bool tryEmitLoweredSumConstructorExpr(const HirExprView &expr, const LocalMap &valueLocals);
  std::string describePickTargetName(const HirExprView &targetExpr);
  HirDefinitionPtr resolveSemanticProductPickTargetSumDefinition(const HirExprView &targetExpr,
                                                                 const LocalMap &valueLocals);
  HirDefinitionPtr resolvePickTargetSumDefinition(const HirExprView &targetExpr,
                                                  const LocalMap &valueLocals);
  void emitLoadSumSlotIndirect(int32_t sumPtrLocal, int32_t slotOffset);
  void emitSumTagComparison(int32_t sumPtrLocal, int32_t tagValue);
  HirDefinitionPtr findSumPayloadMoveHelper(const std::string &structPath);
  HirDefinitionPtr findSumPayloadDestroyHelper(const std::string &structPath);
  bool emitActiveSumPayloadDestroyFromSumPtr(const HirDefinitionView &sumDef,
                                             int32_t sourceSumPtrLocal,
                                             const LocalMap &valueLocals);
  bool sumPayloadsNeedDestroy(const HirDefinitionView &sumDef);
  // After a slot copy of the sum at `sourceSumPtrLocal` to `destSumPtrLocal`: gives the copy an active payload of
  // its own (the payload's `Copy` helpers, a vector's buffer).
  bool emitActiveSumPayloadCopyFromSumPtrs(const HirDefinitionView &sumDef,
                                           int32_t destSumPtrLocal,
                                           int32_t sourceSumPtrLocal,
                                           const LocalMap &valueLocals);
  bool emitActiveSumPayloadMoveFromSumPtr(int32_t destBaseLocal,
                                          const HirDefinitionView &sumDef,
                                          int32_t sourceSumPtrLocal,
                                          const LocalMap &valueLocals);
  bool tryEmitLoweredSumMoveIntoLocal(int32_t baseLocal,
                                      const HirDefinitionView &sumDef,
                                      const HirExprView &initializer,
                                      const LocalMap &valueLocals,
                                      bool &emittedOut);
  bool isMutableLocalExpr(const HirExprView &candidate, const LocalMap &localsIn);
  bool makePickPayloadLocalInfo(const HirDefinitionView &sumDef,
                                const HirSumVariant &variant,
                                LocalInfo &payloadInfoOut);
  bool bindPickPayload(const HirDefinitionView &sumDef,
                       const HirSumVariant &variant,
                       const HirExprView &binderExpr,
                       int32_t sumPtrLocal,
                       LocalMap &branchLocals,
                       bool isMutable,
                       int32_t ownerDropFlagLocal);
  bool isOwnedTemporaryPickSubject(const HirExprView &subject, const LocalMap &valueLocals);
  int32_t pickSubjectDropFlagLocal(const HirExprView &subject, const LocalMap &valueLocals);
  bool beginOwnedPickSubjectScope(const HirExprView &subject,
                                  const HirDefinitionView &sumDef,
                                  int32_t sumPtrLocal,
                                  const LocalMap &valueLocals,
                                  int32_t &dropFlagLocalOut);
  void endOwnedPickSubjectScope();
  bool isPickCall(const HirExprView &candidate);
  bool isPickArmEnvelopeBase(const HirExprView &candidate);
  bool isPayloadPickArmEnvelope(const HirExprView &candidate);
  bool isUnitCallPickArmEnvelope(const HirExprView &candidate);
  bool isUnitBindingPickArmEnvelope(const HirExprView &candidate);
  bool isSupportedPickArmEnvelope(const HirExprView &candidate);
  std::vector<HirExprPtr> pickArmBodyExprs(const HirExprView &arm);
  HirExprPtr findPickArmValueExpr(const HirExprView &arm);
  const HirSumVariant *resolvePickArmVariant(const HirDefinitionView &sumDef,
                                             const HirExprView &arm);
  bool
  emitPickArmPrefixStatements(const HirExprView &arm, HirExprPtr valueExpr, LocalMap &branchLocals);
  // `vectorLifecyclePathOut` gets the builtin vector element path when the arm yields a `vector<T>`, whose
  // result is the vector record `structPathOut` names.
  std::optional<bool>
  resolveSemanticProductPickAggregateResultStructPath(const HirExprView &valueExpr,
                                                      const HirDefinitionView &sumDef,
                                                      const HirSumVariant &variant,
                                                      std::string &structPathOut,
                                                      std::string &vectorLifecyclePathOut);
  bool inferPickAggregateResult(const HirExprView &expr,
                                const HirDefinitionView &sumDef,
                                const LocalMap &valueLocals,
                                std::string &structPathOut,
                                StructSlotLayout &layoutOut,
                                std::string &vectorLifecyclePathOut);
  LoweredSumPickEmitResult tryEmitPickExpr(const HirExprView &expr, const LocalMap &valueLocals);
  LoweredSumPickEmitResult tryEmitPickStatement(const HirExprView &stmt, LocalMap &localsIn);

private:
  LowerSetupStageState &setupStage;
  LowerReturnEmitStageState &returnEmitStage;
  const CallResolutionAdapters &callResolutionAdapters;
  std::string &error;
  IrFunction &function;
  int32_t &nextLocal;
  std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr;
  const std::function<bool(const HirExprView &, LocalMap &)> &emitStatement;
  const std::function<int32_t()> &allocTempLocal;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const std::function<bool(const std::string &, const std::string &, std::string &)> &resolveStructTypeName;
  const std::function<bool(const std::string &, StructSlotLayout &)> &resolveStructSlotLayout;
  const ExprStringFn &resolveExprPath;
  const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind;
  const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath;
  const std::function<bool(int32_t, int32_t, int32_t)> &emitStructCopyFromPtrs;
  const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      &emitInlineDefinitionCall;
};

} // namespace primec::ir_lowerer
