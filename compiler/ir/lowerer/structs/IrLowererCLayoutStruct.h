#pragma once

#include <optional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// `--c-layout-structs`: while one is alive, a flat `layout(c)` struct local (scalar fields only) is built in C layout
// (its fields at their C offsets and widths, reached by LoadWidth and StoreWidth through the machine address of its
// bytes) instead of one 16-byte slot per field. It is for the C++ emitters, which run those opcodes; the VM, native
// and Wasm keep slots, so one module is never lowered both ways.
class CLayoutStructsScope {
public:
  explicit CLayoutStructsScope(bool enabled);
  ~CLayoutStructsScope();
  CLayoutStructsScope(const CLayoutStructsScope &) = delete;
  CLayoutStructsScope &operator=(const CLayoutStructsScope &) = delete;

private:
  bool saved_ = false;
};

bool cLayoutStructsEnabled();

// The slot kind a scalar field of the type `envelope` is read and written at, or nothing for a type that is not a
// scalar (a nested struct, a collection, a string).
std::optional<IrForeignValueKind> cLayoutScalarKind(const std::string &envelope);

// The C layout of the struct `structPath` when it is a `layout(c)` struct whose fields are all scalars, and the
// option is on; null otherwise (the struct keeps its slots).
std::shared_ptr<const CLayoutStructInfo> flatCLayoutStruct(const LowerSetupStageState &setupStage,
                                                           const std::string &structPath);

// The field `name` of a struct local kept in C layout, or null.
const CLayoutField *findCLayoutField(const CLayoutStructInfo &layout, const std::string &name);

// The local of the name `expr` when it is a struct local in C layout, else null.
const LocalInfo *cLayoutLocalOf(const Expr &expr, const LocalMap &locals);

// Pushes the machine address of `field` of the struct local `local`.
void emitCLayoutFieldAddress(std::vector<IrInstruction> &instructions,
                             const LocalInfo &local,
                             const CLayoutField &field);

// The binding of a flat `layout(c)` struct local in C layout: its bytes are locals of the frame, zeroed, and
// `Type{...}` stores each field at its offset and width. Nothing when the option is off or the struct is not flat
// `layout(c)`; an initializer other than a brace constructor of the struct is an error until the copy forms follow.
std::optional<bool> tryLowerCLayoutStructBinding(const StatementServices &s,
                                                 const Expr &stmt,
                                                 const Expr &init,
                                                 LocalInfo &info,
                                                 LocalMap &localsIn);

} // namespace primec::ir_lowerer
