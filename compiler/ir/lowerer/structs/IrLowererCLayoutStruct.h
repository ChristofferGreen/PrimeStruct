#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <unordered_set>

#include "core/IrLowererSharedTypes.h"
#include "statements/IrLowererStatementServices.h"
#include "structs/IrLowererCLayoutSlotConvert.h"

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

// While one is alive, lowering code that has no setup stage at hand (operator emitters) asks it for the C layout of a
// struct path and for the program's struct names.
class CLayoutSetupScope {
public:
  explicit CLayoutSetupScope(const LowerSetupStageState *setupStage);
  ~CLayoutSetupScope();
  CLayoutSetupScope(const CLayoutSetupScope &) = delete;
  CLayoutSetupScope &operator=(const CLayoutSetupScope &) = delete;

private:
  const LowerSetupStageState *saved_ = nullptr;
};
std::shared_ptr<const CLayoutStructInfo> cLayoutOfPath(const std::string &structPath);
const std::unordered_set<std::string> &cLayoutStructNames();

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
const LocalInfo *cLayoutLocalOf(const HirExprView &expr, const LocalMap &locals);

// `expr` is a field path (`a.f`, `a.inner.x`) rooted in a struct local kept in C layout: the local and the field it
// names (a nested struct is a field with `isStruct`); false for any other expression.
struct CLayoutPlace {
  const LocalInfo *local = nullptr;
  const CLayoutField *field = nullptr;
};
bool resolveCLayoutPlace(const HirExprView &expr,
                         const LocalMap &locals,
                         CLayoutPlace &place,
                         std::string &error);

// Pushes the machine address of `field` of the struct local `local`.
void emitCLayoutFieldAddress(std::vector<IrInstruction> &instructions,
                             const LocalInfo &local,
                             const CLayoutField &field);

// Whether `info` is a struct held by value (a plain, referenced or uniform-field array struct local).
bool isStructValueKind(const LocalInfo &info);

// A whole struct value held in C layout, as the bytes it covers: a struct local, a nested struct field of one, or
// `move(...)` of either.
struct CLayoutValue {
  const LocalInfo *local = nullptr;
  uint32_t offsetBytes = 0;
  uint32_t sizeBytes = 0;
};
bool resolveCLayoutStructValue(const HirExprView &expr,
                               const LocalMap &locals,
                               CLayoutValue &value);

// Copies the bytes of `source` to `destinationOffset` bytes into `destination` (a LoadWidth/StoreWidth pair per
// 8, 4, 2 or 1 byte chunk).
void emitCLayoutCopy(std::vector<IrInstruction> &instructions,
                     const LocalInfo &destination,
                     uint32_t destinationOffset,
                     const CLayoutValue &source);

// Copies `sizeBytes` bytes from the machine address held in the local `sourceAddressLocal` to `destinationOffset` bytes
// into `destination`.
void emitCLayoutCopyFromAddress(std::vector<IrInstruction> &instructions,
                                const LocalInfo &destination,
                                uint32_t destinationOffset,
                                int32_t sourceAddressLocal,
                                uint32_t sizeBytes);

// `location(target)` of a flat struct that lives in slots (an array element, a field of a slot struct): the pointer would
// be read as C bytes, so it is an error (returns true with `error` set).
bool rejectSlotStructLocation(
    const HirExprView &target,
    const LocalMap &locals,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    std::string &error);

// `at(items, i)` / `at_unsafe(items, i)`: an array element keeps its slots, so the address it yields is a virtual slot
// address, not the address of C bytes. When `slotLayout` is given to `bindCLayoutInlineParameter`, `callAddressLocal`
// holds such an address and the parameter is converted from it.
bool isCLayoutSlotElementExpr(const HirExprView &expr);

// Whether `expr` is a call (not a constructor) yielding a struct of `structPath` held in C layout: its value is the
// machine address of the bytes.
bool isCLayoutCallExpr(
    const HirExprView &expr,
    const std::string &structPath,
    const LocalMap &locals,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath);

// `assign(target, value)` where the target is a struct (or a nested struct field) of `sizeBytes` at `offsetBytes` in
// `destination`: copies the bytes of `value` and pushes the statement's placeholder result; `value` that is not another
// C-layout struct value of that size is an error naming `targetName`.
struct CLayoutAssignServices {
  const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr;
  const std::function<int32_t()> &allocTempLocal;
  const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath;
  // Converts an array element (a struct kept in slots) into the destination; null when unavailable.
  const CLayoutSlotLayout *slots = nullptr;
};

// `field` is the nested struct field assigned inside `destination`, or null for the whole local.
bool emitCLayoutStructAssign(const LocalInfo &destination,
                             const CLayoutField *field,
                             const std::string &targetName,
                             const HirExprView &value,
                             const LocalMap &locals,
                             const CLayoutAssignServices &services,
                             std::vector<IrInstruction> &instructions,
                             std::string &error);

// `assign(dereference(p), value)` of a struct `value` held in C layout: the destination address is on the stack; copies the
// bytes there and leaves the destination address. Nothing when `value` is not such a struct.
std::optional<bool>
tryEmitCLayoutAssignThroughPointer(const HirExprView &value,
                                   const LocalMap &locals,
                                   const std::function<int32_t()> &allocTempLocal,
                                   std::vector<IrInstruction> &instructions);

// `call().field`, `call().inner.field`: the receiver is a call yielding a C-layout struct, so its value is the machine
// address of the bytes and the field is read at its offset. Nothing when `expr` is not such a read.
std::optional<bool> tryEmitCLayoutCallFieldRead(
    const HirExprView &expr,
    const LocalMap &locals,
    LowerSetupStageState &setupStage,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    std::string &error);

// The parameter `paramInfo` of an inlined call, given the argument `arg`: when `arg` is a whole struct value held in
// C layout, binds the parameter as a C-layout local of its own holding a copy of the bytes (registered in
// `calleeLocals`) and sets `bound`; `callAddressLocal` (when not negative) holds the address of a call result of
// `paramLayout` to copy instead; false with `error` when the parameter is not a struct of that type.
bool bindCLayoutInlineParameter(const HirExprView &param,
                                LocalInfo &paramInfo,
                                const HirExprView &arg,
                                const LocalMap &callerLocals,
                                int32_t &nextLocal,
                                LocalMap &calleeLocals,
                                std::vector<IrInstruction> &instructions,
                                int32_t callAddressLocal,
                                const std::shared_ptr<const CLayoutStructInfo> &paramLayout,
                                bool &bound,
                                std::string &error,
                                const CLayoutSlotLayout *slotLayout = nullptr);

// `return(value)` in an inlined definition returning the C-layout struct `structPath`: the call's value is the machine
// address of a byte block that outlives the callee body (a copy, a fresh struct, or a nested call's result). Nothing
// when the option is off or the definition does not return such a struct; an error outside inlined calls.
std::optional<bool> tryEmitCLayoutReturn(const StatementServices &s,
                                         const HirExprView &returnStmt,
                                         const std::string &structPath,
                                         LocalMap &locals);

// What building a C-layout struct needs from the lowering step that asks (a statement, an inlined parameter).
struct CLayoutBuildServices {
  const std::unordered_set<std::string> &structNames;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  std::function<bool(const HirExprView &, const LocalMap &)> emitExpr;
  std::function<int32_t()> allocTempLocal;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  std::vector<IrInstruction> &instructions;
  std::string &error;
};

// Pushes the machine address of a fresh zeroed block of the C-layout struct `layout` (a call result of C is stored there).
// Returns the local that holds the block's address.
int32_t emitCLayoutResultBlock(std::vector<IrInstruction> &instructions,
                               int32_t &nextLocal,
                               const std::shared_ptr<const CLayoutStructInfo> &layout);

// Pushes the machine address of the bytes of the struct value `arg` of `structPath` (a struct local or nested field, a call
// result, or a constructor built into a fresh block): the argument C receives for a struct it takes by value.
bool emitCLayoutValueAddress(const CLayoutBuildServices &s,
                             const HirExprView &arg,
                             const std::string &structPath,
                             const std::shared_ptr<const CLayoutStructInfo> &layout,
                             const LocalMap &locals,
                             int32_t &nextLocal);

// Builds the brace constructor `init` (of the struct `layout` describes) into the zeroed cells of `target`, which is
// registered in `calleeLocals` as the parameter `param` of an inlined or real call.
bool bindCLayoutParameterFromConstructor(const CLayoutBuildServices &s,
                                         const HirExprView &param,
                                         LocalInfo &paramInfo,
                                         const HirExprView &init,
                                         const LocalMap &callerLocals,
                                         int32_t &nextLocal,
                                         LocalMap &calleeLocals,
                                         const std::shared_ptr<const CLayoutStructInfo> &layout,
                                         bool &bound);

// The binding of a flat `layout(c)` struct local in C layout: its bytes are locals of the frame, zeroed, and
// `Type{...}` stores each field at its offset and width. Nothing when the option is off or the struct is not flat
// `layout(c)`; an initializer that is neither a brace constructor of the struct nor another C-layout struct value is an
// error until calls follow.
std::optional<bool> tryLowerCLayoutStructBinding(const StatementServices &s,
                                                 const HirExprView &stmt,
                                                 const HirExprView &init,
                                                 LocalInfo &info,
                                                 LocalMap &localsIn);

} // namespace primec::ir_lowerer
