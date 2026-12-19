#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "collections/IrLowererKeyValueDirectHelper.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

// The queries and emitters the lowering of a call to a directly resolved definition needs, so it does not capture
// the expression lowerer.
struct DirectDefinitionCallServices {
  const KeyValueCallServices &keyValue;
  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  std::vector<IrInstruction> &instructions;
  std::string &error;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveStructTypeName;
};

// Whether the first parameter of `callee` is a plain (not templated) struct type.
bool definitionFirstParameterIsStruct(
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const HirDefinitionView &callee);

// Lowers a call that is not a method call when it resolves to a definition the helper families know: the
// experimental vector constructor spellings, the vector metadata setters, the internal soa field count and capacity
// reads, struct constructors, and the soa, array, vector and key-value helpers, each inlined. Returns the result of
// the rule that handled `expr` (false with `services.error` set on failure), or nothing when no rule applies and
// lowering goes on.
std::optional<bool> tryLowerDirectDefinitionCall(const DirectDefinitionCallServices &services,
                                                 const HirExprView &expr,
                                                 const LocalMap &localsIn);

} // namespace primec::ir_lowerer
