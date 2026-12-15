#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "primec/ast/Ast.h"

namespace primec {

// A host definition declares a function the embedding application provides:
//   [host return<int>] host_add([i32] a, [i32] b) {}
// It has an empty body and primitive signature, and lowers to IrOpcode::CallHost
// (VM target only). See docs/PrimeStruct.md and docs/guides/Embedding.md.
inline bool isHostDefinition(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "host") {
      return true;
    }
  }
  return false;
}

// Reserved names of the host functions the embedding engine generates for
// exported-function wrappers (see docs/guides/Embedding.md). `__psarg_*` functions fetch
// call arguments and are the only host functions allowed to return `string`: the
// result is the index of a string the engine appended to the module's string
// table for that call.
inline bool isEngineArgumentHostName(std::string_view name) {
  return name.rfind("__psarg_", 0) == 0;
}

// The atomic operations of `/std/sync` (docs/spec/vm-design.md, Atomics) are declared like host functions, but each
// lowers to one Atomic* IR opcode instead of a CallHost. Their first parameter is the cell, a `Pointer<i64>`.
inline bool isAtomicIntrinsicHostPath(std::string_view fullPath) {
  return fullPath.rfind("/std/sync/__psatomic_", 0) == 0;
}

// The lock operations of a `/std/sync` Mutex (docs/spec/vm-design.md, Mutexes) are declared the same way: each lowers
// to MutexLock or MutexUnlock on the lock slot, a `Pointer<i64>`.
inline bool isMutexIntrinsicHostPath(std::string_view fullPath) {
  return fullPath.rfind("/std/sync/__psmutex_", 0) == 0;
}

// The condition operations and the closed-send fault of a `/std/sync` Channel (docs/spec/vm-design.md, Conditions):
// `__pscondition_wait` and `__pscondition_notify` lower to ConditionWait and ConditionNotify on `Pointer<i64>` slots,
// `__pschannel_send_closed` to the runtime error `send on a closed channel`.
inline bool isChannelIntrinsicHostPath(std::string_view fullPath) {
  return fullPath.rfind("/std/sync/__pscondition_", 0) == 0 ||
         fullPath.rfind("/std/sync/__pschannel_", 0) == 0;
}

// The stdlib `String` crosses the boundary as owned text (IrHostValueKind::Text).
inline bool isHostStringTypeText(std::string_view typeText) {
  return typeText == "String" || typeText == "std/text/String" || typeText == "/std/text/String";
}

// `Pointer<u8>` crosses the boundary as the u64 byte address (the string heap hands out text blocks).
inline bool isHostBytePointerTypeText(std::string_view typeText) {
  std::string compact;
  for (const char c : typeText) {
    if (c != ' ') {
      compact.push_back(c);
    }
  }
  return compact == "Pointer<u8>";
}

// Canonical host-boundary spelling ("i32", "i64", "u64", "u8", "f32", "f64", "bool", "string", "text")
// for a primitive type name, or nullopt when the type cannot cross the boundary.
inline std::optional<std::string_view> canonicalHostTypeName(std::string_view typeName) {
  if (isHostStringTypeText(typeName)) {
    return "text";
  }
  if (isHostBytePointerTypeText(typeName)) {
    return "u64";
  }
  if (typeName == "i32" || typeName == "int") {
    return "i32";
  }
  if (typeName == "i64") {
    return "i64";
  }
  if (typeName == "u64") {
    return "u64";
  }
  if (typeName == "u8") {
    return "u8";
  }
  // `i8`, `i16` and `u16` cross as an `i32` and `u32` as an `i64`: the slot kind they live in. The lowering cuts a
  // returned value back to the width.
  if (typeName == "i8" || typeName == "i16" || typeName == "u16") {
    return "i32";
  }
  if (typeName == "u32") {
    return "i64";
  }
  if (typeName == "f32" || typeName == "float") {
    return "f32";
  }
  if (typeName == "f64") {
    return "f64";
  }
  if (typeName == "bool") {
    return "bool";
  }
  if (typeName == "string") {
    return "string";  // parameters only; see isHostReturnTypeName
  }
  return std::nullopt;
}

} // namespace primec
