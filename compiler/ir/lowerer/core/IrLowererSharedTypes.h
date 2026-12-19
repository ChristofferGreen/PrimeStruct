#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// One field of a `layout(c)` struct kept in C layout: its offset in bytes from the start of the outermost struct and the
// width it is read and written at. A field of a nested `layout(c)` struct has a dotted name (`inner.x`) and the nested
// struct itself is a field with `isStruct` set (a block of bytes, not a value of one width).
struct CLayoutField {
  std::string name;
  IrForeignValueKind kind = IrForeignValueKind::I32;
  uint32_t offsetBytes = 0;
  bool isStruct = false;
  // The size in bytes of a nested struct field (`isStruct`); zero for a scalar.
  uint32_t sizeBytes = 0;
  // The struct type path of a nested struct field.
  std::string structPath;
};

// A flat `layout(c)` struct local kept in C layout (--c-layout-structs): its fields in declaration order.
struct CLayoutStructInfo {
  uint32_t sizeBytes = 0;
  std::vector<CLayoutField> fields;
};

struct LocalInfo {
  int32_t index = 0;
  bool isMutable = false;
  enum class Kind { Value, Pointer, Reference, Array, Vector, Buffer } kind = Kind::Value;
  enum class ValueKind { Unknown, Int32, Int64, UInt64, UInt8, Float32, Float64, Bool, String } valueKind = ValueKind::Unknown;
  std::string structTypeName;
  // Set for a struct local whose bytes are in C layout: `index` then holds the machine address of the bytes (not a
  // virtual slot address), and only a field read or write, `location` and `Type{...}` know how to use it.
  std::shared_ptr<const CLayoutStructInfo> cLayout;
  int32_t structFieldCount = 0;
  ValueKind keyValueKeyKind = ValueKind::Unknown;
  ValueKind keyValueValueKind = ValueKind::Unknown;
  Kind argsPackElementKind = Kind::Value;
  int32_t structSlotCount = 0;
  // A vector of structs: slots per inline element (0 for scalar elements).
  int32_t vectorStructElementSlotCount = 0;
  // An `array<T>` of structs whose elements copy and destroy as plain slots, so a copy of the array copies slots.
  bool arrayStructElementsArePlain = false;
  // An `array<T>` of structs whose copy or destroy runs code (a `String` field, a vector, a helper): the element
  // struct's path, so the local's copies and destroys run that code for each element.
  std::string arrayElementLifecyclePath;
  // A builtin vector the lowerer can assign to: the struct path its elements are copied and destroyed through
  // (empty for scalars). Unset when the element type is not known or the binding is not an assignable owner or
  // mutable borrow.
  std::optional<std::string> vectorElementLifecyclePath;
  bool isFileHandle = false;
  // Set while this owning struct local still owns its value; its scope's cleanup destroys it
  // only then (moves and returns clear it). -1 when the local needs no destroy.
  int32_t dropFlagLocal = -1;
  bool isFileError = false;
  std::string errorTypeName;
  std::string errorHelperNamespacePath;
  bool isResult = false;
  bool resultHasValue = false;
  ValueKind resultValueKind = ValueKind::Unknown;
  Kind resultValueCollectionKind = Kind::Value;
  ValueKind resultValueMapKeyKind = ValueKind::Unknown;
  bool resultValueIsFileHandle = false;
  std::string resultValueStructType;
  std::string resultErrorType;
  enum class StringSource { None, TableIndex, ArgvIndex, RuntimeIndex } stringSource = StringSource::None;
  int32_t stringIndex = -1;
  bool argvChecked = true;
  bool isArgsPack = false;
  int32_t argsPackElementCount = -1;
  bool referenceToArray = false;
  bool pointerToArray = false;
  bool referenceToVector = false;
  bool pointerToVector = false;
  bool referenceToBuffer = false;
  bool pointerToBuffer = false;
  bool isUninitializedStorage = false;
  bool targetsUninitializedStorage = false;
  bool isSoaVector = false;
  bool usesBuiltinCollectionLayout = false;
  // A `Task<T>` binding the VM's scheduler runs (docs/spec/vm-design.md, Tasks): the local holds the handle TaskSpawn
  // pushed, and reading it is waiting the task (TaskWait), whose result has `valueKind` (Unknown for `Task<void>`).
  bool isTaskHandle = false;
  // A `Task<T>` binding whose spawn passed structs through a heap block: its entry in
  // LowerSetupStageState::taskSpawnSites, or -1. With a struct result the binding is an owning struct local (not a
  // task handle) that the wait fills.
  int32_t taskSpawnSite = -1;
  // A task handle whose result is a builtin vector: the element type text of that vector, so a read of `wait(t)` as
  // a temporary knows the type of the vector it owns.
  std::string taskResultVectorElementText;
};

// The slot kind of an integer literal: `i8`, `i16` and `u16` literals live in an `i32` slot and `u32` in an `i64` slot,
// the same slots their bindings use.
inline LocalInfo::ValueKind integerLiteralValueKind(const HirExprView &expr) {
  if (expr.isUnsigned) {
    if (expr.intWidth == 8) {
      return LocalInfo::ValueKind::UInt8;
    }
    if (expr.intWidth == 16) {
      return LocalInfo::ValueKind::Int32;
    }
    return expr.intWidth == 32 ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::UInt64;
  }
  return expr.intWidth == 64 ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
}

inline bool hasKeyValueKinds(const LocalInfo &info) {
  return info.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         info.keyValueValueKind != LocalInfo::ValueKind::Unknown;
}

inline bool hasWrappedKeyValueKinds(const LocalInfo &info, LocalInfo::Kind kind) {
  return (kind == LocalInfo::Kind::Reference || kind == LocalInfo::Kind::Pointer) &&
         hasKeyValueKinds(info);
}

// A `LocalInfo` for a bare `args<map<K, V>>` pack element (a user-level
// variadic parameter whose elements are key-value pairs) has key/value kinds
// set (per `hasKeyValueKinds`) but an EMPTY `structTypeName` - it never gets
// a backing struct path resolved for it. Contrast this with a `LocalInfo`
// for `args<Entry<K, V>>` (the stdlib map constructor's own internal args
// pack, used to build the map's storage) - it is *also* key-value-shaped per
// `hasKeyValueKinds`, but its `structTypeName` is always populated with a
// concrete monomorphized entry-struct-rooted path. `hasKeyValueKinds` alone cannot tell
// these two args-pack-element shapes apart; this predicate names the
// distinguishing signal (empty vs. populated `structTypeName`) so call sites
// that need to single out the bare `args<map<K,V>>` case don't have to
// re-derive it ad hoc. See docs/ReceiverTargetResolutionConsolidation.md and
// docs/roadmap/todo_finished.md (TODO-4760(a)) for how this was discovered.
inline bool isMapArgsPackElement(const LocalInfo &info) {
  return hasKeyValueKinds(info) && info.structTypeName.empty();
}

// A key-value args-pack element with exactly one storage slot is
// materialized as a single heap pointer - the same "builtin key/value map
// materialized as a heap pointer" convention `tryEmitBuiltinKeyValueConstructor`
// uses for bare `map<K, V>(...)` bindings elsewhere (see
// `IrLowererBindingStatement.cpp`'s `hasKeyValueKinds` branch, which
// stores that single pointer directly instead of struct-copying a backing
// layout). A key-value args-pack element with MORE than one slot is instead
// an inline multi-slot struct that needs an address-only copy, not a pointer
// load. This predicate takes the raw slot count (rather than a `LocalInfo`)
// because the slot count for an args-pack element is a target-resolution
// fact computed onto `ArrayVectorAccessTargetInfo`/similar helper structs
// (see `IrLowererCallHelperTypes.h`), not a field stored on `LocalInfo`
// itself.
inline bool isSingleSlotPointerStyleKeyValueStorage(int32_t elemSlotCount) {
  return elemSlotCount == 1;
}

using LocalMap = std::unordered_map<std::string, LocalInfo>;

// The definitions that leave their result type out and return a builtin vector, by path, with the element type text
// `T` of the `vector<T>` they return (from the semantic product's return facts): such a definition hands over a vector
// of its own as one that declares `vector<T>` does.
using InferredVectorResults = std::unordered_map<std::string, std::string>;

// Canonical lowerer callback aliases for signatures that mention LocalMap or
// LocalInfo; the Expr-only ones live in primec/support/CallbackTypes.h.
using ExprLocalsPredicateFn = std::function<bool(const HirExprView &, const LocalMap &)>;
using ExprLocalInfoVisitorFn = std::function<void(const HirExprView &, LocalInfo &)>;
using ExprLocalsValueKindFn =
    std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)>;
using EmitInstructionFn = std::function<void(IrOpcode, uint64_t)>;
using PatchInstructionImmFn = std::function<void(size_t, uint64_t)>;

struct ReturnInfo {
  bool returnsVoid = false;
  bool returnsArray = false;
  LocalInfo::ValueKind kind = LocalInfo::ValueKind::Unknown;
  bool isResult = false;
  bool resultHasValue = false;
  LocalInfo::ValueKind resultValueKind = LocalInfo::ValueKind::Unknown;
  LocalInfo::Kind resultValueCollectionKind = LocalInfo::Kind::Value;
  LocalInfo::ValueKind resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
  bool resultValueIsFileHandle = false;
  std::string resultValueStructType;
  std::string resultErrorType;
};

} // namespace primec::ir_lowerer
