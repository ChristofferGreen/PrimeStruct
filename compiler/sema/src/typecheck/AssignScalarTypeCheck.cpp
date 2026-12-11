#include "typecheck/AssignScalarTypeCheck.h"

namespace primec::semantics {

const char *assignKindDisplayName(ReturnKind kind) {
  switch (kind) {
  case ReturnKind::Int:
    return "i32";
  case ReturnKind::Int64:
    return "i64";
  case ReturnKind::UInt64:
    return "u64";
  case ReturnKind::UInt8:
    return "u8";
  case ReturnKind::Float32:
    return "f32";
  case ReturnKind::Float64:
    return "f64";
  case ReturnKind::Bool:
    return "bool";
  case ReturnKind::String:
    return "string";
  case ReturnKind::Integer:
    return "integer";
  case ReturnKind::Decimal:
    return "decimal";
  case ReturnKind::Complex:
    return "complex";
  case ReturnKind::Void:
    return "void";
  case ReturnKind::Array:
    return "non-scalar";
  default:
    return nullptr;
  }
}

bool isSoftwareNumericAssignCompatible(ReturnKind expected, ReturnKind actual) {
  switch (expected) {
  case ReturnKind::Integer:
    return actual == ReturnKind::Int || actual == ReturnKind::Int64 ||
           actual == ReturnKind::UInt64 || actual == ReturnKind::UInt8 ||
           actual == ReturnKind::Bool || actual == ReturnKind::Integer;
  case ReturnKind::Decimal:
    return actual == ReturnKind::Int || actual == ReturnKind::Int64 ||
           actual == ReturnKind::UInt64 || actual == ReturnKind::UInt8 ||
           actual == ReturnKind::Bool || actual == ReturnKind::Float32 ||
           actual == ReturnKind::Float64 || actual == ReturnKind::Integer ||
           actual == ReturnKind::Decimal;
  case ReturnKind::Complex:
    return actual == ReturnKind::Int || actual == ReturnKind::Int64 ||
           actual == ReturnKind::UInt64 || actual == ReturnKind::UInt8 ||
           actual == ReturnKind::Bool || actual == ReturnKind::Float32 ||
           actual == ReturnKind::Float64 || actual == ReturnKind::Integer ||
           actual == ReturnKind::Decimal || actual == ReturnKind::Complex;
  default:
    return false;
  }
}

std::optional<std::string> assignScalarTypeMismatchMessage(ReturnKind targetKind,
                                                          ReturnKind referenceFieldKind,
                                                          ReturnKind actual) {
  const ReturnKind expected = targetKind != ReturnKind::Unknown ? targetKind : referenceFieldKind;
  if (expected == ReturnKind::Unknown || actual == ReturnKind::Unknown) {
    return std::nullopt;
  }
  if (expected == ReturnKind::Array && actual == ReturnKind::Array) {
    return std::nullopt;
  }
  if (expected == actual || isSoftwareNumericAssignCompatible(expected, actual)) {
    return std::nullopt;
  }
  const char *expectedName = assignKindDisplayName(expected);
  const char *actualName = assignKindDisplayName(actual);
  if (expectedName == nullptr || actualName == nullptr) {
    return std::nullopt;
  }
  return std::string("assign value type mismatch: expected ") + expectedName + ", got " + actualName;
}

} // namespace primec::semantics
