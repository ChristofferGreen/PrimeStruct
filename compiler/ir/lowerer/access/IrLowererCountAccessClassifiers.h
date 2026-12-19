#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"
#include <string>
#include <string_view>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer::count_access_detail {

bool isExplicitArrayCountName(const HirExprView &expr);
bool isVectorCountTarget(const HirExprView &target, const LocalMap &localsIn);
bool isDereferencedCollectionCountTarget(const HirExprView &countExpr,
                                         const HirExprView &target,
                                         const LocalMap &localsIn);
bool resolveVectorHelperAliasName(const HirExprView &expr, std::string &helperNameOut);
bool resolveKeyValueHelperAliasName(const HirExprView &expr, std::string &helperNameOut);
bool isUnqualifiedCollectionBuiltinName(const HirExprView &expr, const char *name);
bool isInternalSoaMetadataInlineHelper(std::string_view path, std::string_view fieldName);
bool isInternalSoaMetadataOwner(std::string_view path);
bool isCollectionVectorConstructor(std::string_view path);

} // namespace primec::ir_lowerer::count_access_detail
