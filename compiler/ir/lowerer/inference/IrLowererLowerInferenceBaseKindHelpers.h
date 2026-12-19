#pragma once

#include "inference/IrLowererLowerInferenceSetup.h"
#include "core/IrLowererHirExprView.h"
#include "results/IrLowererResultHelpers.h"
#include "bindings/IrLowererStorageResolution.h"

namespace primec::ir_lowerer {

bool isIndexedArgsPackFileHandleReceiver(const HirExprView &receiverExpr, const LocalMap &localsIn);
bool isIndexedBorrowedArgsPackFileHandleReceiver(const HirExprView &receiverExpr,
                                                 const LocalMap &localsIn);
bool isIndexedPointerArgsPackFileHandleReceiver(const HirExprView &receiverExpr,
                                                const LocalMap &localsIn);

bool isMapTryAtCallName(const HirExprView &expr);
bool isMapContainsCallName(const HirExprView &expr);
bool inferMapTryAtResultValueKind(const HirExprView &expr,
                                  const LocalMap &localsIn,
                                  LocalInfo::ValueKind &kindOut);
bool inferMapContainsResultKind(const HirExprView &expr,
                                const LocalMap &localsIn,
                                LocalInfo::ValueKind &kindOut);

bool inferLiteralOrNameExprKindImpl(const HirExprView &expr,
                                    const LocalMap &localsIn,
                                    const GetSetupMathConstantNameFn &getMathConstantName,
                                    LocalInfo::ValueKind &kindOut);
bool inferCallExprBaseKindImpl(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const InferStructExprWithLocalsFn &inferStructExprPath,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    const std::function<
        bool(const HirExprView &, const LocalMap &, UninitializedStorageAccessInfo &, bool &)>
        &resolveUninitializedStorage,
    const ResolveMethodCallWithLocalsFn *resolveMethodCall,
    const ResolveCallDefinitionFn *resolveDefinitionCall,
    const LookupReturnInfoFn *lookupReturnInfo,
    const ExprLocalsValueKindFn *fallbackInferExprKind,
    LocalInfo::ValueKind &kindOut);

} // namespace primec::ir_lowerer
