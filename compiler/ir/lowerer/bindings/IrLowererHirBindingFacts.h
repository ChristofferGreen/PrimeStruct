#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>

#include "primec/hir/HirIndex.h"

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the lowerer's local-info setup needs to know about a binding, read from the HIR type of the binding's local
// (`HirLocalDecl::typeId`). The type is the one the semantic analysis settled on: a declared type, or the type of an
// `auto` binding's initializer.

// The storage kind of a binding of this type: `Reference`, `Pointer`, `array`, `vector` or `soa` (Vector) and `Buffer`
// have their own kind; every other type, a `map` included, is a Value.
LocalInfo::Kind bindingKindOfHirType(const HirModule &module, TypeId typeId);

// The scalar kind a binding of this type carries: the target of a reference or pointer, the element of a collection (the
// value of a `map`), 32 or 64 bits for a `Result`, 64 bits for a `File`, else the kind of the type name. A type with no
// kind of its own is Unknown, or Int32 for a plain value binding with no type text at all.
LocalInfo::ValueKind
bindingValueKindOfHirType(const HirModule &module, TypeId typeId, LocalInfo::Kind kind);

// Whether the type is `string`, or a reference or pointer to it.
bool isStringHirType(const HirModule &module, TypeId typeId);

// Whether the type is `FileError`, or a reference or pointer to it.
bool isFileErrorHirType(const HirModule &module, TypeId typeId);

// What a `Reference<T>` or `Pointer<T>` binding says about its target `T`: the collection, buffer or file target
// flags of `info`, the element kinds, and the struct path of a specialized collection. `info.kind` selects whether the
// type must be a reference or a pointer; a binding of any other kind is left unchanged.
void setReferenceTargetInfoOfHirType(const HirModule &module, TypeId typeId, LocalInfo &info);

// The HIR local declared by the AST binding or parameter `binding`, from the HIR in scope; nullptr when no HIR is in
// scope or it has no local for that node (a binding the lowerer built itself carries no semantic node id).
const HirLocalDecl *hirLocalOfBinding(const HirExprView &binding);

// The HIR type of `binding`: the type of its HIR local, or, for a binding the lowerer built to hold the value of an
// expression of the program (it names that expression with `rewrittenFromNodeId`, as a rewrite names the node it replaces),
// the type of that expression. Nothing when the binding has neither.
std::optional<TypeId> hirTypeIdOfBinding(const HirExprView &binding);

// The module of the HIR in scope; nullptr when none is.
const HirModule *currentHirModule();

// Whether the definition spells a builtin `map<K, V>` as its return type, from its function in the HIR in scope; false when
// no HIR is in scope or it has no function for the definition.
bool definitionReturnsBuiltinMap(const HirDefinitionView &callee);

} // namespace primec::ir_lowerer
