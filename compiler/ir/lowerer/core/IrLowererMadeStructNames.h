#pragma once

#include <string>
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// A name expression the lowerer makes for a local it holds a struct in (the receiver of a `Destroy` or `Move` helper
// call, a hidden temporary) has no node in the typed HIR. The lowerer types it where it makes it: `markLowererMadeStructName`
// gives the name an id of the reserved range in `rewrittenFromNodeId` (never in `semanticNodeId`, which names the
// semantic facts of the node), and the struct-path read finds the path of that id the way it finds the path of an HIR
// node. One id stands for one struct path.
void markLowererMadeStructName(Expr &name, const std::string &structPath);

// `markLowererMadeStructName` with the struct path the lowerer holds `name`'s local in `locals` under (empty for a local
// that is no struct); call it once the local is in `locals`.
void markLowererMadeLocalName(Expr &name, const LocalMap &locals);

// The struct path `expr` was marked with, or null when `expr` is no marked name.
const std::string *lowererMadeStructPath(const HirExprView &expr);

} // namespace primec::ir_lowerer
