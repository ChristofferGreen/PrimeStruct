#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <unordered_map>

#include "primec/hir/HirIndex.h"

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What a call of a function yields to the lowerer's value-kind inference, read from the function's HIR return type:
// whether it returns nothing, whether it returns an array-like aggregate (an `array`, `vector`, `map` or `soa`, a
// reference or pointer to one, or a struct of fields of one scalar kind, which the lowerer lays out as an array), and
// the scalar kind of the value (the element kind for an aggregate).
struct HirReturnFacts {
  bool returnsVoid = false;
  bool returnsArray = false;
  LocalInfo::ValueKind kind = LocalInfo::ValueKind::Unknown;
};

// The return facts of `function`; nullopt when its HIR carries no return type.
std::optional<HirReturnFacts> returnFactsOfHirFunction(const HirModule &module,
                                                       const HirFunction &function);

// The same for a value of the HIR type `returnTypeId` (a function's return type, or the type of a struct construction).
std::optional<HirReturnFacts> returnFactsOfHirType(const HirModule &module, TypeId returnTypeId);
std::optional<HirReturnFacts> returnFactsOfHirTypeText(const HirModule &module,
                                                       const std::string &typeText);

// The function the non-method call with this semantic node id calls (`HirCallExpr::calleeDefId`); nullptr when the node
// has no HIR expression, is not a call of a function, or is a method call.
const HirFunction *calleeOfHirCall(const HirIndex &index, uint64_t semanticNodeId);

// The result of reading the return kind of a call from HIR, in the three outcomes of a call-return-kind stage.
enum class HirCallReturnKindOutcome {
  // No HIR function answers for the call: the stage does not apply.
  NotResolved,
  // The call is of a function but its return does not give a scalar kind of the requested shape (void, or an array when
  // a scalar was asked for and the other way round).
  MatchedButUnsupported,
  // The call returns the scalar kind in `kind` (the element kind when an array was asked for).
  Resolved,
};

struct HirCallReturnKind {
  HirCallReturnKindOutcome outcome = HirCallReturnKindOutcome::NotResolved;
  LocalInfo::ValueKind kind = LocalInfo::ValueKind::Unknown;
};

// The return kind of the non-method call with this semantic node id: the scalar kind when `requireArrayReturn` is false and
// the function does not return an array, the element kind when it is true and the function does.
HirCallReturnKind
returnKindOfHirCall(const HirIndex &index, uint64_t semanticNodeId, bool requireArrayReturn);

// The return kind of the function or struct at `path`, or of the generated instance `path__...` of a template, in module
// order: for a call the HIR has no expression for (a call a lowering rewrote or generated). NotResolved when no definition has
// the path.
HirCallReturnKind
returnKindOfHirPath(const HirIndex &index, const std::string &path, bool requireArrayReturn);

// The return kind of the non-method call `callExpr` of the program being lowered, read from the HIR in scope: its own HIR
// expression when it has one, else the definition at `resolvedPath`. Returns true with `kindOut` when the call yields a
// scalar (an element kind when `requireArrayReturn`); `definitionMatchedOut`, when given, says whether a definition was
// found at all. Both are false when no HIR is in scope.
bool resolveDefinitionCallReturnKindFromHir(const HirExprView &callExpr,
                                            const std::string &resolvedPath,
                                            bool requireArrayReturn,
                                            LocalInfo::ValueKind &kindOut,
                                            bool *definitionMatchedOut = nullptr);

// The return kind of a method call (`methodCall`), or of a non-method call of a collection builtin, with this semantic node
// id: the facts of the callee of a method call, else the HIR type of the call when it is a collection builtin (looking
// through one reference or pointer); a builtin is never an array. A non-method call of a definition is not answered here.
HirCallReturnKind returnKindOfHirCallExpr(const HirIndex &index,
                                          uint64_t semanticNodeId,
                                          bool requireArrayReturn,
                                          bool methodCall);

// The return kind of the call `callExpr` of the program being lowered, read from the HIR in scope. Returns true with
// `kindOut` when it yields a scalar (an element kind when `requireArrayReturn`); `matchedOut`, when given, says whether the
// HIR has the call and a type for it. Both are false when no HIR is in scope or it has no expression for the call.
bool resolveCallReturnKindFromHir(const HirExprView &callExpr,
                                  bool requireArrayReturn,
                                  LocalInfo::ValueKind &kindOut,
                                  bool *matchedOut = nullptr);

// The scalar kind of the value a `Result` call yields (`tryAt` of a map), read from the HIR type of the call `callExpr` in
// scope: `Result<V, E>` gives the kind of `V`. Returns false when no HIR is in scope, it has no expression for the call, or
// the value is not a scalar.
bool resolveResultValueKindFromHir(const HirExprView &callExpr, LocalInfo::ValueKind &kindOut);

// The definition a call of the program being lowered calls: a non-method call is the definition at its resolved path; a
// method call is the function its HIR expression calls (`HirCallExpr::calleeDefId`). nullptr for a method call the HIR has
// no expression for, one it lowered to a builtin (`HirBuiltinCallExpr`, which has no definition), or a callee outside
// `defMap`; nullptr too when no HIR is in scope.
HirDefinitionPtr
resolveCallDefinitionFromHir(const HirExprView &callExpr,
                             const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                             const ExprStringFn &resolveExprPath);

// Whether the HIR says `callExpr` calls a function of the program as a free call: its HIR expression is a call that is not
// a method call, and the callee is not in the standard-library namespace. The lowerer builds a method form from a free call
// named like a collection builtin (`at`, `count`, `push`, ...) to find the standard-library helper it forwards to; such a
// call of a function of the program is the function called as it is, so its callers skip the method form.
bool callsProgramFunctionInHir(const HirExprView &callExpr);

} // namespace primec::ir_lowerer
