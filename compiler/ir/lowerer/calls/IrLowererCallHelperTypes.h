#pragma once

#include <cstddef>
#include "core/IrLowererHirExprView.h"
#include <cstdint>
#include <functional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

enum class CountMethodFallbackResult {
  NotHandled,
  NoCallee,
  Emitted,
  Error,
};

enum class ResolvedInlineCallResult {
  NoCallee,
  Emitted,
  Error,
};

enum class InlineCallDispatchResult {
  NotHandled,
  Emitted,
  Error,
};

enum class UnsupportedNativeCallResult {
  NotHandled,
  Error,
};

enum class NativeCallTailDispatchResult {
  NotHandled,
  Emitted,
  Error,
};

enum class BufferBuiltinDispatchResult {
  NotHandled,
  Emitted,
  Error,
};

enum class StringTableAccessEmitResult {
  NotHandled,
  Emitted,
  Error,
};

enum class NonLiteralStringAccessTargetResult {
  Continue,
  Stop,
  Error,
};

enum class SemanticStringAccessTargetKind {
  Unknown,
  String,
  NonString,
};

struct CollectionPairTypeInfo {
  bool isKeyValueTarget = false;
  LocalInfo::ValueKind keyValueKeyKind = LocalInfo::ValueKind::Unknown;
  LocalInfo::ValueKind keyValueValueKind = LocalInfo::ValueKind::Unknown;
  bool isWrappedKeyValueTarget = false;
  std::string structTypeName;
};

struct ArrayVectorAccessTargetInfo {
  bool isArrayOrVectorTarget = false;
  LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
  bool isVectorTarget = false;
  bool isSoaVector = false;
  bool isArgsPackTarget = false;
  bool isKeyValueTarget = false;
  bool isWrappedKeyValueTarget = false;
  LocalInfo::Kind argsPackElementKind = LocalInfo::Kind::Value;
  int32_t elemSlotCount = 0;
  std::string structTypeName;
  // The element type as the semantic product spells it (a vector of structs reached through a struct field).
  std::string elementTypeText;
  // Set only when the receiver local is a record-boxed struct value (a
  // `Kind::Value` local whose `structTypeName` is the canonical Vector
  // backing-record path), as opposed to a raw primitive `Kind::Vector`
  // local. A record-boxed receiver's `at`/`at_unsafe` method call must
  // never be lowered as the primitive builtin array-access pattern (that
  // pattern assumes a raw vector pointer/index local, not a struct value)
  // - see TODO-4628's resolution note on the wrong-element-value bug this
  // exact mix-up produced previously.
  bool isStructBoxedRecordTarget = false;
};

// The slots of one inline element of a vector of structs, from the element type text and the namespace of the code
// that names it (a bare `Route` inside /std/http/Router is /std/http/Route); installed for the duration of one lowering
// (lowerer-scoped, per thread) because the access-target resolver has no layout resolver of its own.
struct ScopedVectorElementSlotCount {
  explicit ScopedVectorElementSlotCount(
      std::function<int32_t(const std::string &elementTypeText, const std::string &scope)> fn);
  ~ScopedVectorElementSlotCount();
  ScopedVectorElementSlotCount(const ScopedVectorElementSlotCount &) = delete;
  ScopedVectorElementSlotCount &operator=(const ScopedVectorElementSlotCount &) = delete;

private:
  std::function<int32_t(const std::string &, const std::string &)> previous_;
};
int32_t vectorElementSlotCountFromTypeText(const std::string &elementTypeText, const std::string &scope);

// A vector<u8> keeps its elements packed, one byte each, in a byte region (not one slot per element).
inline bool isPackedByteVectorTarget(const ArrayVectorAccessTargetInfo &info) {
  return info.isVectorTarget && !info.isSoaVector && !info.isKeyValueTarget && !info.isWrappedKeyValueTarget &&
         info.elemKind == LocalInfo::ValueKind::UInt8 && info.structTypeName.empty() && info.elemSlotCount <= 1;
}

using ResolveCallCollectionPairTypeInfoFn =
    std::function<bool(const HirExprView &, CollectionPairTypeInfo &)>;
using ResolveCallArrayVectorAccessTargetInfoFn =
    std::function<bool(const HirExprView &, ArrayVectorAccessTargetInfo &)>;

struct KeyValueLookupLoopLocals {
  int32_t countLocal = -1;
  int32_t indexLocal = -1;
};

struct KeyValueLookupLoopConditionAnchors {
  size_t loopStart = 0;
  size_t jumpLoopEnd = 0;
};

struct KeyValueLookupLoopMatchAnchors {
  size_t jumpNotMatch = 0;
  size_t jumpFound = 0;
};

enum class KeyValueLookupStringKeyResult {
  NotHandled,
  Resolved,
  Error,
};

enum class KeyValueLookupKeyLocalEmitResult {
  NotHandled,
  Emitted,
  Error,
};

} // namespace primec::ir_lowerer
