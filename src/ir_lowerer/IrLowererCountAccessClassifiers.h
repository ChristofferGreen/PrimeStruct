#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "primec/ir_lowerer/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer::count_access_detail {

bool isExplicitArrayCountName(const Expr &expr);
bool isVectorCountTarget(const Expr &target, const LocalMap &localsIn);
bool isDereferencedCollectionCountTarget(const Expr &countExpr,
                                         const Expr &target,
                                         const LocalMap &localsIn);
bool resolveVectorHelperAliasName(const Expr &expr, std::string &helperNameOut);
bool resolveKeyValueHelperAliasName(const Expr &expr, std::string &helperNameOut);
bool isUnqualifiedCollectionBuiltinName(const Expr &expr, const char *name);
bool isInternalSoaMetadataInlineHelper(std::string_view path, std::string_view fieldName);
bool isInternalSoaMetadataOwner(std::string_view path);
bool isCollectionVectorConstructor(std::string_view path);

} // namespace primec::ir_lowerer::count_access_detail
