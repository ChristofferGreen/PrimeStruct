#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>

#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the classification of the payload of a packed `Result` needs: the call and type queries and the semantic
// product. Built once per lowering.
struct PackedResultPayloadServices {
  const std::string &functionName;
  std::string &error;
  ExprStringFn resolveExprPath;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  ExprLocalsValueKindFn inferExprKind;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  std::function<LocalInfo::ValueKind(const std::string &)> valueKindFromTypeName;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveStructTypeName;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
};

// Whether `valueExpr` names a local that holds a file handle.
bool isFileHandleExpr(const HirExprView &valueExpr, const LocalMap &valueLocals);

// Classifies the value `valueExpr` carried by a packed `Result`: `packedKindOut` is the scalar kind it packs as
// (Unknown for a struct that does not pack into one slot) and `structTypeOut` the struct path of a struct payload
// (empty otherwise). The semantic product's recorded type wins; without one the expression is inspected: a
// collection, a call returning a collection, an inferred scalar, a file handle or a struct. Returns false when the
// value cannot be packed (with the error set when the semantic product's type is stale).
bool resolvePackedResultPayloadInfo(const PackedResultPayloadServices &services,
                                    const HirExprView &valueExpr,
                                    const LocalMap &valueLocals,
                                    LocalInfo::ValueKind &packedKindOut,
                                    std::string &structTypeOut);

} // namespace primec::ir_lowerer
