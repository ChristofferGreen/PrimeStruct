#pragma once

#include <functional>
#include <string>

#include "emit/IrLowererLowerEmitExprTailDispatchHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

// What the lookup of a call's array, vector or soa target needs from the lowerer: the semantic product, the struct
// queries and the definition resolver. Built once per lowering.
struct NativeTailArrayVectorServices {
  TailDispatchContext &helpers;
  const SemanticProgram *semanticProgram;
  const SemanticProductIndex *semanticIndex;
  std::function<const Definition *(const Expr &)> resolveDefinitionCall;
  ResolveStructTypeNameFn resolveStructTypeName;
  ResolveStructSlotLayoutFn resolveStructSlotLayout;
  ResolveStructFieldSlotFn resolveStructFieldSlot;
  std::function<std::string(const Expr &, const LocalMap &)> inferStructExprPath;
};

// Classifies the receiver `targetCallExpr` of a native `count`, `at` or `capacity` call as an array, vector or soa
// target (element kind, slot count, struct type), from the semantic product first and then from the call's struct
// path, field or declared return type. Returns false when the call is none of those.
bool resolveNativeTailArrayVectorTarget(const Expr &targetCallExpr,
                                        const LocalMap &localsIn,
                                        const NativeTailArrayVectorServices &services,
                                        ArrayVectorAccessTargetInfo &targetInfoOut);

} // namespace primec::ir_lowerer
