#pragma once

#include "primec/frontend/SemanticProduct.h"
#include "core/IrLowererHirExprView.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererHirFacts.h"

namespace primec::ir_lowerer {

bool usesInlineBufferResultErrorDiscriminator(const ResultExprInfo &resultInfo);

// The query fact's result error type as text, preferring the semantic product's interned
// string when one is available.
std::string resolveSemanticQueryResultErrorTypeText(const SemanticProgramQueryFact &queryFact);
// Whether two result error type texts name the same type, ignoring a leading slash.
bool resultErrorTypesMatch(std::string left, std::string right);

bool populateMetadataBindingInfo(const HirExprView &bindingExpr,
                                 LocalMap &localsIn,
                                 const ResolveMethodCallWithLocalsFn &resolveMethodCall,
                                 const ResolveCallDefinitionFn &resolveDefinitionCall,
                                 const LookupReturnInfoFn &lookupReturnInfo,
                                 const ExprLocalsValueKindFn &inferExprKind,
                                 std::string *errorOut = nullptr);
bool isInlineBodyBlockEnvelope(const HirExprView &candidate,
                               const ResolveCallDefinitionFn &resolveDefinitionCall);
bool isInlineBodyValueEnvelope(const HirExprView &candidate,
                               const ResolveCallDefinitionFn &resolveDefinitionCall);
bool mergeControlFlowResultInfos(const ResultExprInfo &first,
                                 const ResultExprInfo &second,
                                 ResultExprInfo &out);
bool inferDirectResultValueStructType(const HirExprView &expr,
                                      const LocalMap &localsIn,
                                      const ResolveCallDefinitionFn &resolveDefinitionCall,
                                      std::string &structTypeOut,
                                      bool suppressCallDefinitionFallback = false);
bool inferDirectResultValueCollectionInfo(const HirExprView &expr,
                                          const LocalMap &localsIn,
                                          const ResolveCallDefinitionFn &resolveDefinitionCall,
                                          LocalInfo::Kind &collectionKindOut,
                                          LocalInfo::ValueKind &valueKindOut,
                                          LocalInfo::ValueKind &keyValueKeyKindOut,
                                          bool suppressCallDefinitionFallback = false);
void applyResultValueInfoToLocal(const ResultExprInfo &resultInfo, LocalInfo &paramInfo);
void applyDirectResultValueMetadata(const HirExprView &valueExpr,
                                    const LocalMap &localsIn,
                                    const ResolveCallDefinitionFn &resolveDefinitionCall,
                                    const ExprLocalsValueKindFn &inferExprKind,
                                    ResultExprInfo &out);
bool resolveBodyResultExprInfo(const HirExprViewRange &bodyExprs,
                               const LocalMap &localsIn,
                               const ResolveMethodCallWithLocalsFn &resolveMethodCall,
                               const ResolveCallDefinitionFn &resolveDefinitionCall,
                               const LookupReturnInfoFn &lookupReturnInfo,
                               const ExprLocalsValueKindFn &inferExprKind,
                               ResultExprInfo &out,
                               std::string *errorOut = nullptr);
bool resolveResultLambdaValueExprForMetadata(const HirExprView &lambdaExpr,
                                             LocalMap &lambdaLocals,
                                             const ResolveMethodCallWithLocalsFn &resolveMethodCall,
                                             const ResolveCallDefinitionFn &resolveDefinitionCall,
                                             const LookupReturnInfoFn &lookupReturnInfo,
                                             const ExprLocalsValueKindFn &inferExprKind,
                                             const Expr *&valueExprOut,
                                             std::string *errorOut = nullptr);

} // namespace primec::ir_lowerer
