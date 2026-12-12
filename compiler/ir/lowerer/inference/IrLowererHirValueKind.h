#pragma once

#include <optional>
#include <string_view>

#include "primec/hir/HirIndex.h"

#include "core/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// The stage rule of the lowerer's value-kind policy that answered. The lowerer does not give an expression the kind
// of its type text: a pointer, a reference, a struct and a `String` are one 64-bit slot (Int64) where a call returns
// or builds them, but their kind is not known (Unknown) where a field read, a builtin or a collection call yields
// them, and the construction of a plain-data struct is a slot group with no single kind (Unknown). Each rule below is
// one of those stages, applied to the `HirExpr` of a call-shaped expression.
enum class HirValueKindRule {
  // The builtin `why` of a `FileError`, written as a call and not as a method: Unknown, though its type is a string.
  FileErrorWhy,
  // The type is a scalar, a `String` literal type, an error code or a file/buffer handle: the kind of the type name.
  ScalarType,
  // `Result<Error>`: a status code, Int32.
  ResultStatus,
  // `Result<Value, Error>` returned by a definition: one slot, Int64; built by a builtin: Unknown.
  ResultValue,
  // `at`/`at_unsafe` of a pointer or a reference: the HIR type is the element location `Pointer<T>` or
  // `Reference<T>`, the kind is the scalar `T` and Unknown for any other element.
  ElementAccess,
  // `at`/`at_unsafe` whose element is a struct: Int64 for a struct that owns a handle, Unknown for plain data.
  StructElement,
  // A builtin that yields a pointer, a struct or a collection (`alloc`, `reinterpret`, `location`, `borrow`): Unknown.
  BuiltinAggregate,
  // A field of pointer or reference type: Int64.
  HandleField,
  // A field of struct or collection type: Unknown.
  AggregateField,
  // A call of a definition that returns a collection, or a reference to one: Unknown.
  CollectionReturn,
  // The construction of a struct of plain data (scalar fields, no `Create`/`Destroy`/`Copy`/`Move`): a slot group,
  // Unknown. A call that returns such a struct is one slot, Int64.
  PlainStructValue,
  // A call, construction, block or `if` of pointer, reference or struct type: Int64.
  HandleValue,
};

struct HirValueKindAnswer {
  LocalInfo::ValueKind kind = LocalInfo::ValueKind::Unknown;
  HirValueKindRule rule = HirValueKindRule::ScalarType;
};

std::string_view hirValueKindRuleName(HirValueKindRule rule);

// The value kind the lowerer's inference gives the call-shaped expression `expr` (a call, builtin call, field
// access, construction, block or `if`), read from its HIR type and payload. nullopt when no rule applies.
std::optional<HirValueKindAnswer> valueKindOfHirExpr(const HirIndex &index, const HirExpr &expr);

// The same for the HIR node of the AST node with this semantic node id; nullopt when the node has no HIR expression.
std::optional<HirValueKindAnswer> valueKindOfHirExpr(const HirIndex &index, uint64_t semanticNodeId);

// The same, only for a call-shaped expression whose type is a struct: nullopt for any other type. A struct value is one
// handle slot or a slot group whichever expression built it, so the lowerer asks the HIR for it instead of answering by the
// syntax of the expression.
std::optional<HirValueKindAnswer> structValueKindOfHirExpr(const HirIndex &index,
                                                           uint64_t semanticNodeId);

// The same, only for a block or `if` expression of pointer or reference type: a pointer is one 64-bit slot (Int64) whether a
// call, a block or an `if` yields it. nullopt for any other expression.
std::optional<HirValueKindAnswer> pointerBlockKindOfHirExpr(const HirIndex &index,
                                                            uint64_t semanticNodeId);

} // namespace primec::ir_lowerer
