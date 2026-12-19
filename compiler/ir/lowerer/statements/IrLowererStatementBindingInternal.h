#pragma once

#include "statements/IrLowererStatementBindingHelpers.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "primec/frontend/TypeTable.h"

namespace primec {
}

namespace primec::ir_lowerer {


bool applyErrorTypeMetadata(const std::string &typeText, LocalInfo &infoOut);
bool isFileHandleTypeText(const std::string &typeText);
bool extractResultValueTypeText(const std::string &typeText, std::string &valueTypeOut);
bool hasSoaVectorTypeTransform(const HirExprView &expr);
bool extractArgsPackElementTypeText(const HirExprView &expr, std::string &typeTextOut);
// With the published type of `typeText` (`semanticProgram` and `typeId`) the split comes from the parsed reference.
bool extractArgsPackElementTypeTextFromTypeText(const std::string &typeText,
                                                std::string &typeTextOut,
                                                TypeId typeId = InvalidTypeId);
bool isExplicitPackedResultReturnExpr(const HirExprView &expr);
bool inferCallParameterDefaultResultInfo(
    const HirExprView &expr,
    const LocalMap &localsForKindInference,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    ResultExprInfo &infoOut);
void applyArgsPackElementMetadata(const std::string &typeText,
                                  LocalInfo &infoOut,
                                  TypeId typeId = InvalidTypeId);
void applyArgsPackElementStructMetadata(const HirExprView &param,
                                        const std::string &elementTypeText,
                                        const ExprLocalInfoVisitorFn &applyStructArrayInfo,
                                        const ExprLocalInfoVisitorFn &applyStructValueInfo,
                                        LocalInfo &infoOut,
                                        TypeId elementTypeId = InvalidTypeId);
LocalInfo::ValueKind inferPointerMemoryIntrinsicValueKind(
    const HirExprView &expr, const LocalMap &localsIn, const ExprLocalsValueKindFn &inferExprKind);
std::string inferPointerMemoryIntrinsicStructType(const HirExprView &expr,
                                                  const LocalMap &localsIn);
LocalInfo::ValueKind inferSpecialCallValueKind(const HirExprView &expr);

} // namespace primec::ir_lowerer
