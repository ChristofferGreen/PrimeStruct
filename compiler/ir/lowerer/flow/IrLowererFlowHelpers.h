#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <string_view>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {


struct OnErrorHandler {
  std::string errorType;
  std::string handlerPath;
  std::vector<HirBuiltExpr> boundArgs = {};
};

struct ResultReturnInfo {
  bool isResult = false;
  bool hasValue = false;
};

class OnErrorScope {
 public:
  OnErrorScope(std::optional<OnErrorHandler> &targetIn, std::optional<OnErrorHandler> next);
  ~OnErrorScope();

 private:
  std::optional<OnErrorHandler> &target;
  std::optional<OnErrorHandler> previous;
};

class ResultReturnScope {
 public:
  ResultReturnScope(std::optional<ResultReturnInfo> &targetIn, std::optional<ResultReturnInfo> next);
  ~ResultReturnScope();

 private:
  std::optional<ResultReturnInfo> &target;
  std::optional<ResultReturnInfo> previous;
};

void emitFileCloseIfValid(std::vector<IrInstruction> &instructions, int32_t localIndex);
// Stores an i32 constant into a local (for example a drop flag).
void emitSetI32Local(std::vector<IrInstruction> &instructions, int32_t localIndex, int32_t value);
// Allocates a file handle local that starts at -1, so the scope cleanup of an early exit closes nothing for it.
int32_t emitClosedFileHandleLocal(std::vector<IrInstruction> &instructions, int32_t &nextLocal);
void emitFileScopeCleanup(std::vector<IrInstruction> &instructions, const std::vector<int32_t> &scope);
void emitAllFileScopeCleanup(std::vector<IrInstruction> &instructions,
                             const std::vector<std::vector<int32_t>> &fileScopeStack);
bool emitDestroyHelperFromPtr(
    int32_t valuePtrLocal,
    const std::string &structPath,
    HirDefinitionPtr destroyHelper,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error);
bool emitMoveHelperFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &structPath,
    HirDefinitionPtr moveHelper,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error);
struct StructSlotLayoutInfo;
struct StructSlotFieldInfo;

// Optional hook active while lowering a module with address-ABI real calls: redirects compound
// struct destroy and copy expansions to synthesized per-struct IrFunctions instead of inlining
// the full recursive field/vector/sum tree at every drop or copy site.
struct OutlinedLifecycleOutliner {
  std::function<bool(int32_t valuePtrLocal,
                     const std::string &structPath,
                     std::vector<IrInstruction> &instructions)>
      tryEmitDestroyCall;
  std::function<bool(int32_t destPtrLocal,
                     int32_t srcPtrLocal,
                     const std::string &structPath,
                     std::vector<IrInstruction> &instructions)>
      tryEmitCopyCall;
};

class OutlinedLifecycleScope {
public:
  explicit OutlinedLifecycleScope(OutlinedLifecycleOutliner *outliner);
  ~OutlinedLifecycleScope();
  OutlinedLifecycleScope(const OutlinedLifecycleScope &) = delete;
  OutlinedLifecycleScope &operator=(const OutlinedLifecycleScope &) = delete;

private:
  OutlinedLifecycleOutliner *previous_ = nullptr;
};
// The helper that destroys a `structPath` value on the stack (`DestroyStack`, else `Destroy`), or
// null when there is none or its body is empty (nothing to run).
HirDefinitionPtr
findStackDestroyHelper(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                       const std::string &structPath);
// Whether a parameter declaration carries the transform `name` (for example `copy` or `move`).
bool parameterHasTransform(const HirExprView &param, std::string_view name);
// Clears the drop flag of local `name` when it has one: the value now belongs elsewhere (moved,
// returned), so the local's scope must not destroy it.
void emitReleaseDropFlag(const LocalMap &locals,
                         const std::string &name,
                         const std::function<void(IrOpcode, uint64_t)> &emitInstruction);
// Whether destroying a `structPath` value runs any code: the type has a destroy helper, or one
// of its fields (recursively) does or is a builtin `vector<T>` with a known element type.
bool structNeedsDestroyHelpers(
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDestroyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)>
        &resolveStructSlotLayout);
// Destroys the struct value at `valuePtrLocal`: runs its destroy helper when it has one, then
// destroys its fields that need it, last field first. A builtin `vector<T>` field that owns its
// buffer destroys its elements and frees the buffer.
bool emitStructDestroyHelpersFromPtr(
    int32_t valuePtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDestroyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error);
// Finishes copying a struct value whose slots were already copied from `srcPtrLocal` to
// `destPtrLocal`: runs the type's `Copy` helper when it has one, otherwise the copies of its
// fields that need one (docs/spec/value-lifecycle.md, Copies). A builtin `vector<T>` field with a
// known element type gets a buffer of its own. Sets `ranHelper` when a `Copy` helper ran.
bool emitStructCopyHelpersFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error);
// The same for one struct field whose slots were copied: a builtin `vector<T>` field gets a buffer
// of its own, any other field runs `emitStructCopyHelpersFromPtrs` for its struct type.
bool emitStructFieldCopyHelpersFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const StructSlotFieldInfo &field,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error);
// Gives the builtin vector record at `destPtrLocal`, a slot copy of the one at `srcPtrLocal`, a
// buffer of its own holding a copy of each element (`elementStructPath` is empty for scalars).
// `packedBytes` is true for `vector<u8>`, whose buffer is a byte region accessed with LoadU8/StoreU8.
bool emitBuiltinVectorCopyFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &elementStructPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error,
    bool packedBytes = false);
// Whether copying a `structPath` value runs any code beyond the slot copy: a copy helper, or a
// field (recursively) with one or a builtin `vector<T>` field.
bool structNeedsCopyHelpersOrVectorCopies(
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)>
        &resolveStructSlotLayout);
// A struct of at least StructCopyLoopMinSlots slots is copied by a loop over StructCopyLoopUnrollSlots slots at a
// time (the remainder unrolled) when `allocTempLocal` is given, which takes three temporary locals; a smaller
// struct, or no `allocTempLocal`, is copied slot by slot.
inline constexpr int32_t StructCopyLoopMinSlots = 16;
inline constexpr int32_t StructCopyLoopUnrollSlots = 8;
bool emitStructCopyFromPtrs(std::vector<IrInstruction> &instructions,
                            int32_t destPtrLocal,
                            int32_t srcPtrLocal,
                            int32_t slotCount,
                            const Int32ProviderFn &allocTempLocal = nullptr);
bool emitStructCopySlots(std::vector<IrInstruction> &instructions,
                         int32_t destBaseLocal,
                         int32_t srcPtrLocal,
                         int32_t slotCount,
                         const Int32ProviderFn &allocTempLocal);
bool emitVectorDestroySlot(
    std::vector<IrInstruction> &instructions,
    int32_t dataPtrLocal,
    int32_t indexLocal,
    LocalInfo::ValueKind indexKind,
    const std::string &structPath,
    HirDefinitionPtr destroyHelper,
    const LocalMap &localsIn,
    const Int32ProviderFn &allocTempLocal,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error);
bool emitVectorMoveSlot(std::vector<IrInstruction> &instructions,
                        int32_t dataPtrLocal,
                        int32_t destIndexLocal,
                        int32_t srcIndexLocal,
                        LocalInfo::ValueKind indexKind,
                        const std::string &structPath,
                        HirDefinitionPtr moveHelper,
                        const LocalMap &localsIn,
                        const Int32ProviderFn &allocTempLocal,
                        const std::function<bool(
                            const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
                            &emitInlineDefinitionCall,
                        std::string &error);
// Clears the ownership flags of a collection value whose slots were copied elsewhere; returns
// false (emitting nothing) for types without known ownership flags.
bool emitDisarmTemporaryStructAfterCopy(const EmitInstructionFn &emitInstruction,
                                        int32_t srcPtrLocal,
                                        const std::string &structPath);
// True for a call whose struct value is a temporary the copy takes over (and disarms); false for
// a place: a name, field, `dereference`/`location`, or an element access.
bool shouldDisarmStructCopySourceExpr(const HirExprView &expr);
// shouldDisarmStructCopySourceExpr, except that an expression `isElementPlace` accepts is a place: an element of a
// builtin vector read through the stdlib `at` helper, which a program that imports only the vector module of the
// collections library gets as a call to the helper specialized for the element type. Which receivers are builtin
// vectors is known to the lowerer's locals, not to the expression.
bool shouldDisarmStructCopySourceExpr(
    const HirExprView &expr, const std::function<bool(const HirExprView &)> &isElementPlace);
// An element access with a receiver and an index (`at(v, i)`, `v.at(i)`, `at_unsafe(v, i)`).
bool isElementAccessCopySourceExpr(const HirExprView &expr);
// shouldDisarmStructCopySourceExpr, except that a call shaped like an element access is a
// temporary when it resolves to a definition (a user `at`): only the builtin access is a place.
bool isTemporaryStructCopySourceExpr(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveCallee);
// `resolveDefinitionCall` resolves a method call too (see makeCallOrMethodResolver): a method returning a value by
// value gives a temporary, as a function does; a call shaped like an element access is one only when it resolves.
bool isOwnedTemporaryArgumentExpr(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &)> &isElementPlace = {});
// An argument written `block() { ... }` that yields a place its outer scope keeps owning (`block() { seed }`, the
// shape `Type{seed}` parses to): not a temporary and not a local the block declared. A `move` parameter given such an
// argument gets a copy of the place, so the callee's scope and the owner each destroy a value of their own
// (docs/spec/value-lifecycle.md, Block expressions).
bool isBlockPlaceArgumentExpr(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &)> &isElementPlace = {});
// True when a user definition (not the stdlib's) resolves for a call spelled like a builtin
// collection constructor (`vector`, `map`, `array`): the user's function wins, so it is an ordinary call.
bool isUserShadowedCollectionCall(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveCallee);
// `rows[i]` of a `Reference<vector<T>>` is the stdlib's borrowed helper `vectorAtRef<T>` (or
// `vectorAtUnsafeRef<T>`, with a generated `__t` suffix). When `path` is one of them, sets `accessName` to
// `at` / `at_unsafe` and returns true: the lowerer reads that element in place like a builtin vector's.
bool borrowedVectorElementAccessName(const std::string &path, std::string &accessName);

// Whether `path` is the stdlib vector `at` or `at_unsafe` that returns a copy of the element, with or without
// the generated specialization suffix.
// The stdlib readers of a vector record (`at`, `at_unsafe` with two arguments; `count`, `capacity` with one).
bool isStdlibVectorValueReaderPath(const std::string &path, size_t argCount);
// Whether `expr` makes a fresh builtin `vector<T>` nobody else owns: the vector constructor or a
// user definition or method returning a vector, never a name, field, element or stdlib accessor
// result. `resolveCallee` resolves a method call too (see makeCallOrMethodResolver). A definition that leaves its
// result type out returns a fresh vector when `inferredVectorResults` names it.
bool isFreshBuiltinVectorExpr(
    const HirExprView &expr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveCallee,
    const InferredVectorResults *inferredVectorResults = nullptr);
// Whether `expr` makes a fresh `soa<T>` nobody else owns: the soa constructor, `take` of a slot or a definition
// returning a soa, declared or inferred (`inferredSoaResults` names those that leave the result type out).
bool isFreshSoaVectorExpr(const HirExprView &expr,
                          const std::function<HirDefinitionPtr(const HirExprView &)> &resolveCallee,
                          const std::unordered_set<std::string> *inferredSoaResults = nullptr);
// A callee resolver for calls and method calls: a method call resolves through the type of its
// receiver in `locals`, any other call by name. The arguments must outlive the returned function.
std::function<HirDefinitionPtr(const HirExprView &)> makeCallOrMethodResolver(
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const LocalMap &locals);
bool emitCompareToZero(std::vector<IrInstruction> &instructions,
                       LocalInfo::ValueKind kind,
                       bool equals,
                       std::string &error);
bool emitFloatLiteral(std::vector<IrInstruction> &instructions,
                      const HirExprView &expr,
                      std::string &error);
bool emitReturnForDefinition(std::vector<IrInstruction> &instructions,
                             const std::string &defPath,
                             const ReturnInfo &returnInfo,
                             std::string &error);
const char *resolveGpuBuiltinLocalName(const std::string &gpuBuiltin);
bool emitGpuBuiltinLoad(
    const std::string &gpuBuiltin,
    const std::function<std::optional<int32_t>(const char *)> &resolveLocalIndex,
    const EmitInstructionFn &emitInstruction,
    std::string &error);
enum class UnaryPassthroughCallResult {
  NotMatched,
  Emitted,
  Error,
};
enum class BufferBuiltinCallEmitResult {
  NotMatched,
  Emitted,
  Error,
};
struct CountedLoopControl {
  int32_t counterLocal = -1;
  LocalInfo::ValueKind countKind = LocalInfo::ValueKind::Unknown;
  size_t checkIndex = 0;
  size_t jumpEndIndex = 0;
};
UnaryPassthroughCallResult tryEmitUnaryPassthroughCall(const HirExprView &expr,
                                                       const char *callName,
                                                       const ExprPredicateFn &emitExpr,
                                                       std::string &error);
bool resolveCountedLoopKind(LocalInfo::ValueKind inferredKind,
                            bool allowBool,
                            const char *errorMessage,
                            LocalInfo::ValueKind &countKindOut,
                            std::string &error);
bool emitCountedLoopPrologue(
    LocalInfo::ValueKind countKind,
    const Int32ProviderFn &allocTempLocal,
    const SizeProviderFn &instructionCount,
    const EmitInstructionFn &emitInstruction,
    const std::function<void(size_t, int32_t)> &patchInstructionImm,
    const ActionFn &emitLoopCountNegative,
    CountedLoopControl &out,
    std::string &error);
void emitCountedLoopIterationStep(
    const CountedLoopControl &control,
    const EmitInstructionFn &emitInstruction);
void patchCountedLoopEnd(
    const CountedLoopControl &control,
    const SizeProviderFn &instructionCount,
    const std::function<void(size_t, int32_t)> &patchInstructionImm);
bool emitBodyStatements(const HirExprViewRange &bodyStatements,
                        const LocalMap &localsIn,
                        const std::function<bool(const HirExprView &, LocalMap &)> &emitStatement);
bool emitBodyStatementsWithFileScope(
    const HirExprViewRange &bodyStatements,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, LocalMap &)> &emitStatement,
    const std::function<bool()> &emitAfterBody,
    const ActionFn &pushFileScope,
    const ActionFn &emitCurrentFileScopeCleanup,
    const ActionFn &popFileScope);
bool declareForConditionBinding(
    const HirExprView &binding,
    LocalMap &locals,
    int32_t &nextLocal,
    const ExprPredicateFn &isBindingMutable,
    const std::function<LocalInfo::Kind(const HirExprView &)> &bindingKind,
    const std::function<LocalInfo::ValueKind(const HirExprView &, LocalInfo::Kind)>
        &bindingValueKind,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    const ExprLocalInfoVisitorFn &applyStructArrayInfo,
    const ExprLocalInfoVisitorFn &applyStructValueInfo,
    std::string &error);
bool emitForConditionBindingInit(const HirExprView &binding,
                                 const LocalMap &localsIn,
                                 const ExprLocalsPredicateFn &emitExpr,
                                 const EmitInstructionFn &emitInstruction,
                                 std::string &error);
struct BufferInitInfo {
  int32_t count = 0;
  LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
  IrOpcode zeroOpcode = IrOpcode::PushI32;
};
bool resolveBufferInitInfo(
    const HirExprView &expr,
    const std::function<LocalInfo::ValueKind(const std::string &)> &resolveValueKind,
    BufferInitInfo &out,
    std::string &error);
struct BufferLoadInfo {
  LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
  LocalInfo::ValueKind indexKind = LocalInfo::ValueKind::Unknown;
};
bool resolveBufferLoadInfo(
    const HirExprView &expr,
    const std::function<std::optional<LocalInfo::ValueKind>(const HirExprView &)>
        &resolveBufferElemKind,
    const std::function<LocalInfo::ValueKind(const std::string &)> &resolveValueKind,
    const std::function<LocalInfo::ValueKind(const HirExprView &)> &inferExprKind,
    BufferLoadInfo &out,
    std::string &error);
bool emitBufferLoadCall(const HirExprView &expr,
                        LocalInfo::ValueKind indexKind,
                        const ExprPredicateFn &emitExpr,
                        const Int32ProviderFn &allocTempLocal,
                        const EmitInstructionFn &emitInstruction);
BufferBuiltinCallEmitResult tryEmitBufferBuiltinCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const std::string &)> &resolveValueKind,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<int32_t(int32_t)> &allocLocalRange,
    const Int32ProviderFn &allocTempLocal,
    const ExprLocalsPredicateFn &emitExpr,
    const EmitInstructionFn &emitInstruction,
    std::string &error);

} // namespace primec::ir_lowerer
