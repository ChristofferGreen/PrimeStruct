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

// The C layout of the struct `structPath` when it is a `layout(c)` struct whose fields are scalars or other such
// structs (to any depth), and the option is on; null otherwise (the struct keeps its slots).
std::shared_ptr<const CLayoutStructInfo> flatCLayoutStruct(const LowerSetupStageState &setupStage,
                                                           const std::string &structPath);

// The field `name` (dotted for a field of a nested struct) of a struct local kept in C layout, or null.
const CLayoutField *findCLayoutField(const CLayoutStructInfo &layout, const std::string &name);

// The local of the name `expr` when it is a struct local in C layout, else null.
const LocalInfo *cLayoutLocalOf(const Expr &expr, const LocalMap &locals);

// `expr` is a field path (`a.f`, `a.inner.x`) rooted in a struct local kept in C layout: the local and the field it
// names (a nested struct is a field with `isStruct`); false for any other expression.
struct CLayoutPlace {
  const LocalInfo *local = nullptr;
  const CLayoutField *field = nullptr;
};
bool resolveCLayoutPlace(const Expr &expr,
                         const LocalMap &locals,
                         CLayoutPlace &place,
                         std::string &error);

// Pushes the machine address of `field` of the struct local `local`.
void emitCLayoutFieldAddress(std::vector<IrInstruction> &instructions,
                             const LocalInfo &local,
                             const CLayoutField &field);

// A whole struct value held in C layout, as the bytes it covers: a struct local, a nested struct field of one, or
// `move(...)` of either.
struct CLayoutValue {
  const LocalInfo *local = nullptr;
  uint32_t offsetBytes = 0;
  uint32_t sizeBytes = 0;
};
bool resolveCLayoutStructValue(const Expr &expr, const LocalMap &locals, CLayoutValue &value);

// Copies the bytes of `source` to `destinationOffset` bytes into `destination` (a LoadWidth/StoreWidth pair per
// 8, 4, 2 or 1 byte chunk).
void emitCLayoutCopy(std::vector<IrInstruction> &instructions,
                     const LocalInfo &destination,
                     uint32_t destinationOffset,
                     const CLayoutValue &source);

// `assign(target, value)` where the target is a struct (or a nested struct field) of `sizeBytes` at `offsetBytes` in
// `destination`: copies the bytes of `value` and pushes the statement's placeholder result; `value` that is not another
// C-layout struct value of that size is an error naming `targetName`.
bool emitCLayoutStructAssign(const LocalInfo &destination,
                             uint32_t offsetBytes,
                             uint32_t sizeBytes,
                             const std::string &targetName,
                             const Expr &value,
                             const LocalMap &locals,
                             std::vector<IrInstruction> &instructions,
                             std::string &error);

// The parameter `paramInfo` of an inlined call, given the argument `arg`: when `arg` is a whole struct value held in
// C layout, binds the parameter as a C-layout local of its own holding a copy of the bytes (registered in
// `calleeLocals`) and sets `bound`; false with `error` when the parameter is not a struct of that type.
bool bindCLayoutInlineParameter(const Expr &param,
                                LocalInfo &paramInfo,
                                const Expr &arg,
                                const LocalMap &callerLocals,
                                int32_t &nextLocal,
                                LocalMap &calleeLocals,
                                std::vector<IrInstruction> &instructions,
                                bool &bound,
                                std::string &error);

// The binding of a flat `layout(c)` struct local in C layout: its bytes are locals of the frame, zeroed, and
// `Type{...}` stores each field at its offset and width. Nothing when the option is off or the struct is not flat
// `layout(c)`; an initializer that is neither a brace constructor of the struct nor another C-layout struct value is an
// error until calls follow.
std::optional<bool> tryLowerCLayoutStructBinding(const StatementServices &s,
                                                 const Expr &stmt,
                                                 const Expr &init,
                                                 LocalInfo &info,
                                                 LocalMap &localsIn);

} // namespace primec::ir_lowerer
