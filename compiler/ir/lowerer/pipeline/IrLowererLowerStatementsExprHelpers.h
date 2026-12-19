#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "calls/IrLowererCallHelpers.h"
#include "calls/IrLowererCallHelperTypes.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

class StatementsExprContext {
public:
  StatementsExprContext(LowerSetupStageState &setupStage,
                        LowerReturnEmitStageState &stateOut,
                        const CallResolutionAdapters &callResolutionAdapters,
                        std::string &error);

  std::string resolveDirectHelperPath(const HirExprView &callExpr);
  bool matchesGeneratedSpecializedType(std::string_view path, std::string_view collectionName, std::string_view typeName);
  bool isCollectionVectorRecordTypePath(std::string_view path);
  bool matchesDirectHelperDefinitionFamilyPath(const std::string &candidatePath,
                                               const HirDefinitionView &callee);
  bool isDirectHelperDefinitionFamily(const HirExprView &callExpr, const HirDefinitionView &callee);
  HirDefinitionPtr findDirectHelperDefinition(const std::string &rawPath);
  bool isExplicitExperimentalVectorConstructorHelper(const std::string &path);
  HirDefinitionPtr resolveDirectHelperDefinition(const HirExprView &targetExpr);
  std::string extractHelperTail(std::string helperPath);
  const StdlibSurfaceMetadata * keyValueHelperMetadata();
  const StdlibSurfaceMetadata * keyValueConstructorMetadata();
  bool resolveKeyValueHelperMemberName(std::string path, std::string &helperNameOut);
  std::string keyValueHelperMethodSpelling(std::string_view memberName);
  std::string pascalCaseHelperMember(std::string_view memberName);
  std::string keyValueImplementationMethodSpelling(const std::string &receiverStructPath, std::string_view memberName);
  bool isCanonicalKeyValueHelperFamilyPath(const std::string &path);
  bool isKeyValueHelperMemberPath(const std::string &path, std::string_view expectedName);
  bool importPathCoversPublishedTarget(const std::string &importPath, const std::string &targetPath);
  bool hasSemanticKeyValueHelperDefinition(std::string_view helperName);
  std::string semanticCollectionFamilyForExpr(const HirExprView &receiverExpr,
                                              const LocalMap &localsIn);
  bool populateKeyValueInfoFromCollectionFact(const SemanticProgramCollectionSpecialization &collectionFact, CollectionPairTypeInfo &targetInfoOut);
  bool resolveLocalNameKeyValueInfo(const HirExprView &receiverExpr,
                                    CollectionPairTypeInfo &targetInfoOut);
  bool resolveKeyValueInfoFromCallReceiverQuery(const HirExprView &callExpr,
                                                const HirExprView &receiverExpr,
                                                CollectionPairTypeInfo &targetInfoOut);
  ir_lowerer::CollectionPairTypeInfo resolveKeyValueAccessReceiverInfo(
      const HirExprView &callExpr, const HirExprView &receiverExpr, const LocalMap &localsIn);
  bool resolveSameFamilyKeyValueHelperMemberName(const HirExprView &callExpr,
                                                 const HirExprView &receiverExpr,
                                                 std::string &helperNameOut,
                                                 const LocalMap &localsIn);
  bool isCanonicalKeyValueConstructorPath(const std::string &path);
  bool isDirectCollectionHelperPath(const std::string &path);
  bool hasKeyValueEntryCtorArgs(const HirExprView &callExpr);
  bool isInternalSoaHelperFamilyName(const std::string &helperName);
  bool isInternalSoaHelperFamilyPath(const std::string &path);
  bool isSamePathSoaHelperPath(const std::string &path);
  bool isSoaWrapperHelperFamilyPath(const std::string &path);
  HirDefinitionPtr findDirectInternalSoaDefinition(const std::string &rawPath);
  HirDefinitionPtr findDirectSoaWrapperDefinition(const HirExprView &callExpr,
                                                  const std::string &rawPath,
                                                  const LocalMap &localsIn);
  std::string resolveSemanticCallTargetPath(const HirExprView &callExpr);
  HirDefinitionPtr findDirectEntryKeyValueConstructorDefinition(const HirExprView &callExpr);
  HirDefinitionPtr findDirectStructDefinition(const HirExprView &callExpr);
  bool resolveBuiltinAccessName(const HirExprView &callExpr, std::string &accessNameOut);
  bool resolveHelperReturnedArrayVectorAccessTargetInfo(
      const HirExprView &targetCallExpr,
      ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut,
      const LocalMap &localsIn);
  // The key-value `count(receiver)` fast path of an expression statement: when `expr` counts a receiver of the same
  // key-value family and the stdlib surface publishes a canonical `count` helper, `countAccessExpr` (a copy of `expr`
  // the caller reads afterwards) is renamed to that helper and, for a receiver that is not itself a call, the helper is
  // inlined through `emitInline`. `handledOut` is set when the call was emitted; false is returned when emitting failed.
  bool tryEmitKeyValueCountFastPath(
      const HirExprView &expr,
      Expr &countAccessExpr,
      const LocalMap &localsIn,
      const std::function<
          bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)> &emitInline,
      bool &handledOut);
  bool tryEmitBuiltinKeyValueConstructor(const HirExprView &callExpr,
                                         const std::string &resolvedCallPath,
                                         bool &handledOut,
                                         const LocalMap &localsIn);
  std::string experimentalCollectionMemberPath(std::string_view collectionName, std::string_view memberName);

private:
  std::string &error;
  IrFunction &function;
  std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr;
  const std::function<int32_t()> &allocTempLocal;
  const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath;
  const ExprStringFn &resolveExprPath;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const ResolveStructTypeNameFn &resolveStructTypeName;
  const ResolveStructSlotLayoutFn &resolveStructSlotLayout;
};

} // namespace primec::ir_lowerer
