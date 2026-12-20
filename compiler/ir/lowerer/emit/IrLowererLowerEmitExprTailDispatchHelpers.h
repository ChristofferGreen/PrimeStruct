#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "calls/IrLowererCallHelpers.h"
#include "calls/IrLowererCallHelperTypes.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "operators/IrLowererSetupMathHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

class TailDispatchContext {
public:
  TailDispatchContext(LowerSetupStageState &setupStage,
                      LowerReturnEmitStageState &stateOut,
                      const CallResolutionAdapters &callResolutionAdapters,
                      std::string &error);

  std::string resolveTailDispatchDirectHelperPath(const HirExprView &candidate);
  HirDefinitionPtr resolveTailDispatchDirectHelperDefinition(const HirExprView &candidate);
  const StdlibSurfaceMetadata * tailDispatchKeyValueHelperMetadata();
  std::optional<primec::StdlibSurfaceId> tailDispatchKeyValueHelperSurfaceId();
  bool isTailDispatchKeyValueHelperSurface(std::optional<primec::StdlibSurfaceId> surfaceId);
  bool isTailDispatchKeyValueImportAliasHelperPath(std::string_view path, std::string_view helperName);
  bool hasPublishedSemanticKeyValueSurface(const HirExprView &callExpr);
  bool resolvePublishedTailDispatchKeyValueHelperName(const HirExprView &callExpr,
                                                      std::string &helperNameOut);
  bool resolveBuiltinKeyValueHelperName(const HirExprView &callExpr,
                                        bool allowMethodCall,
                                        std::string &helperNameOut);
  bool inferCallKeyValueTargetInfo(const HirExprView &targetExpr,
                                   ir_lowerer::CollectionPairTypeInfo &out,
                                   const LocalMap &localsIn);
  bool rewriteBuiltinKeyValueInsertBuiltinExpr(const HirExprView &callExpr,
                                               HirBuiltExpr &rewrittenExpr,
                                               const LocalMap &localsIn);
  bool rewriteCanonicalKeyValueHelperForExperimentalReceiverExpr(const HirExprView &callExpr,
                                                                 HirBuiltExpr &rewrittenExpr,
                                                                 const LocalMap &localsIn);
  bool isVectorStructPath(const std::string &structPath);
  bool publishedKeyValueAccessHelperReturnsString(std::string_view helperName);
  bool hasExplicitStdKeyValueHelperSpelling(const HirExprView &callExpr);
  bool rewriteExplicitKeyValueHelperBuiltinExpr(const HirExprView &callExpr,
                                                HirBuiltExpr &rewrittenExpr,
                                                const LocalMap &localsIn);
  std::string resolveSemanticReceiverTypeText(const std::string &typeText, SymbolId typeTextId);
  bool rewriteSameFamilyKeyValueCountExpr(const HirExprView &callExpr,
                                          HirBuiltExpr &rewrittenExpr,
                                          const LocalMap &localsIn);
  bool rewriteCanonicalKeyValueHelperDefinitionExpr(const HirExprView &callExpr,
                                                    HirBuiltExpr &rewrittenExpr,
                                                    const LocalMap &localsIn);
  bool rewriteImplicitBorrowedKeyValueReceiverExpr(const HirExprView &callExpr,
                                                   HirBuiltExpr &rewrittenExpr,
                                                   const LocalMap &localsIn);
  bool resolveCanonicalMathBuiltinName(const HirExprView &callExpr, std::string &mathBuiltinName);
  std::string resolveSemanticQueryFactTypeText(const SemanticProgramQueryFact &queryFact);
  std::string normalizeInternalSoaMetadataType(std::string typeText);
  std::string internalSoaMetadataCallLeaf(const HirExprView &callExpr);
  bool isInternalSoaMetadataReceiver(const HirExprView &receiverExpr,
                                     const HirExprView &callExpr,
                                     const LocalMap &localsIn);

private:

  [[maybe_unused]] LowerSetupStageState &setupStage;
  [[maybe_unused]] LowerReturnEmitStageState &stateOut;
  [[maybe_unused]] std::string &error;
  std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  const ExprStringFn &resolveExprPath;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const GetSetupMathBuiltinNameFn &getMathBuiltinName;
  const ResolveMethodCallDefinitionFn &resolveMethodCallDefinition;
};

} // namespace primec::ir_lowerer
