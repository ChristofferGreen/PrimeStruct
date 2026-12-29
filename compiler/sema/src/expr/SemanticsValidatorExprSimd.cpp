#include "expr/SemanticsValidatorExprSimd.h"

#include "primec/frontend/StringLiteral.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/TypeCheckerInference.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace primec::semantics {
namespace {

constexpr std::string_view SimdNamespacePrefix = "std/intrinsics/simd/";

enum class SimdLaneKind : uint8_t {
  F32x4,
  I32x4,
  I16x8,
  U8x16,
};

bool parseSimdLaneKind(std::string_view text, SimdLaneKind &out) {
  if (text == "f32x4") {
    out = SimdLaneKind::F32x4;
    return true;
  }
  if (text == "i32x4") {
    out = SimdLaneKind::I32x4;
    return true;
  }
  if (text == "i16x8") {
    out = SimdLaneKind::I16x8;
    return true;
  }
  if (text == "u8x16") {
    out = SimdLaneKind::U8x16;
    return true;
  }
  return false;
}

uint32_t simdLaneKindCount(SimdLaneKind kind) {
  switch (kind) {
  case SimdLaneKind::F32x4:
  case SimdLaneKind::I32x4:
    return 4;
  case SimdLaneKind::I16x8:
    return 8;
  case SimdLaneKind::U8x16:
    return 16;
  }
  return 0;
}

bool simdLaneKindIsFloat(SimdLaneKind kind) {
  return kind == SimdLaneKind::F32x4;
}

bool simdLaneKindIsSignedInt(SimdLaneKind kind) {
  return kind == SimdLaneKind::I32x4 || kind == SimdLaneKind::I16x8;
}

bool simdLaneKindIsInt(SimdLaneKind kind) {
  return kind != SimdLaneKind::F32x4;
}

bool isValidUnaryOpName(SimdLaneKind kind, std::string_view op) {
  if (op == "neg" || op == "abs" || op == "not") {
    return true;
  }
  if (op == "sqrt" || op == "floor" || op == "ceil" || op == "trunc" || op == "nearest") {
    return simdLaneKindIsFloat(kind);
  }
  if (op == "sat_neg" || op == "sat_abs") {
    return simdLaneKindIsSignedInt(kind);
  }
  return false;
}

bool isValidBinaryOpName(SimdLaneKind kind, std::string_view op) {
  if (op == "add" || op == "sub" || op == "mul" || op == "min" || op == "max" || op == "and" ||
      op == "or" || op == "xor" || op == "andnot") {
    return true;
  }
  if (op == "div") {
    return simdLaneKindIsFloat(kind);
  }
  if (op == "sat_add" || op == "sat_sub" || op == "shl" || op == "shr_u") {
    return simdLaneKindIsInt(kind);
  }
  if (op == "shr_s") {
    return simdLaneKindIsSignedInt(kind);
  }
  return false;
}

bool isValidTernaryOpName(SimdLaneKind kind, std::string_view op) {
  return simdLaneKindIsFloat(kind) && (op == "fma" || op == "fnma");
}

bool isValidCmpOpName(std::string_view op) {
  return op == "eq" || op == "ne" || op == "lt" || op == "le" || op == "gt" || op == "ge";
}

bool isKnownSimdIntrinsicName(std::string_view name) {
  return name == "simd_f32x4_dot" || name == "simd_f32x4_unary_lane" ||
         name == "simd_f32x4_binary_lane" || name == "simd_f32x4_ternary_lane" ||
         name == "simd_i32x4_unary_lane" || name == "simd_i32x4_binary_lane" ||
         name == "simd_buf_splat_store" || name == "simd_buf_extract_f32x4" ||
         name == "simd_buf_extract_i32x4" || name == "simd_buf_extract_i16x8" ||
         name == "simd_buf_extract_u8x16" || name == "simd_buf_replace_lane" ||
         name == "simd_buf_unary" || name == "simd_buf_binary" || name == "simd_buf_ternary" ||
         name == "simd_buf_cmp" || name == "simd_buf_select" || name == "simd_buf_shuffle";
}

bool extractConstStringLiteral(const Expr &arg, std::string &decoded, std::string &errorOut) {
  if (arg.kind() != Expr::Kind::StringLiteral) {
    return false;
  }
  ParsedStringLiteral parsed;
  if (!parseStringLiteralToken(arg.stringValue(), parsed, errorOut)) {
    return false;
  }
  decoded = std::move(parsed.decoded);
  return true;
}

bool extractConstNonNegativeInt(const Expr &arg, uint64_t &valueOut) {
  if (arg.kind() != Expr::Kind::Literal || arg.wideLiteral != Expr::WideLiteral::None) {
    return false;
  }
  if (!arg.isUnsigned && static_cast<int64_t>(arg.literalValue()) < 0) {
    return false;
  }
  valueOut = arg.literalValue();
  return true;
}

bool isF32ReturnKind(ReturnKind kind) {
  return kind == ReturnKind::Float32;
}

bool isI32ReturnKind(ReturnKind kind) {
  return kind == ReturnKind::Int;
}

bool isU8ReturnKind(ReturnKind kind) {
  return kind == ReturnKind::UInt8;
}

bool isValidScalarForLaneKind(SimdLaneKind laneKind, ReturnKind valueKind) {
  switch (laneKind) {
  case SimdLaneKind::F32x4:
    return isF32ReturnKind(valueKind);
  case SimdLaneKind::I32x4:
  case SimdLaneKind::I16x8:
    return isI32ReturnKind(valueKind);
  case SimdLaneKind::U8x16:
    return isU8ReturnKind(valueKind);
  }
  return false;
}

const char *expectedScalarTypeName(SimdLaneKind laneKind) {
  switch (laneKind) {
  case SimdLaneKind::F32x4:
    return "f32";
  case SimdLaneKind::I32x4:
  case SimdLaneKind::I16x8:
    return "i32";
  case SimdLaneKind::U8x16:
    return "u8";
  }
  return "scalar";
}

bool isPointerU8TypeText(const std::string &typeText) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
    return false;
  }
  base = normalizeBindingTypeName(base);
  if (base != "Pointer") {
    return false;
  }
  std::vector<std::string> args;
  if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
    return false;
  }
  const std::string target = normalizeBindingTypeName(trimTemplateTypeText(args.front()));
  return target == "u8" || target == "uninitialized<u8>";
}

} // namespace

bool getBuiltinSimdName(const Expr &expr, std::string &out) {
  if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || expr.name().empty()) {
    return false;
  }
  std::string normalized = expr.name();
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(0, 1);
  } else if (!expr.namespacePrefix().empty()) {
    std::string prefix = expr.namespacePrefix();
    if (!prefix.empty() && prefix.front() == '/') {
      prefix.erase(0, 1);
    }
    if (!prefix.empty() && normalized.find('/') == std::string::npos) {
      normalized = prefix + "/" + normalized;
    }
  }
  if (normalized.rfind(SimdNamespacePrefix, 0) == 0) {
    normalized.erase(0, SimdNamespacePrefix.size());
  }
  if (normalized.find('/') != std::string::npos || !isKnownSimdIntrinsicName(normalized)) {
    return false;
  }
  out = std::move(normalized);
  return true;
}

ReturnKind simdBuiltinReturnKind(const std::string &name) {
  if (name == "simd_f32x4_dot" || name == "simd_f32x4_unary_lane" ||
      name == "simd_f32x4_binary_lane" || name == "simd_f32x4_ternary_lane" ||
      name == "simd_buf_extract_f32x4") {
    return ReturnKind::Float32;
  }
  if (name == "simd_i32x4_unary_lane" || name == "simd_i32x4_binary_lane" ||
      name == "simd_buf_extract_i32x4" || name == "simd_buf_extract_i16x8") {
    return ReturnKind::Int;
  }
  if (name == "simd_buf_extract_u8x16") {
    return ReturnKind::UInt8;
  }
  if (isVoidSimdBuiltinName(name)) {
    return ReturnKind::Void;
  }
  return ReturnKind::Unknown;
}

bool isVoidSimdBuiltinName(const std::string &name) {
  return name == "simd_buf_splat_store" || name == "simd_buf_replace_lane" ||
         name == "simd_buf_unary" || name == "simd_buf_binary" || name == "simd_buf_ternary" ||
         name == "simd_buf_cmp" || name == "simd_buf_select" || name == "simd_buf_shuffle";
}

bool TypeCheckerExprs::validateExprSimdBuiltins(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    bool &handledOut) {
  handledOut = false;
  std::string name;
  if (!getBuiltinSimdName(expr, name)) {
    return true;
  }
  handledOut = true;

  auto fail = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  if (hasNamedArguments(expr.argNames())) {
    return fail(name + " does not accept named arguments");
  }
  if (!expr.templateArgs().empty()) {
    return fail(name + " does not accept template arguments");
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return fail(name + " does not accept block arguments");
  }

  auto requireArgCount = [&](size_t expected) -> bool {
    if (expr.args().size() != expected) {
      return fail("argument count mismatch for builtin " + name);
    }
    return true;
  };
  auto requireConstLaneType = [&](size_t index, SimdLaneKind &out) -> bool {
    std::string decoded;
    std::string parseError;
    if (!extractConstStringLiteral(expr.args()[index], decoded, parseError)) {
      return fail(name + " requires a constant string lane type");
    }
    if (!parseSimdLaneKind(decoded, out)) {
      return fail(name + " unknown SIMD lane type: " + decoded);
    }
    return true;
  };
  auto requireConstLaneIndex = [&](size_t index, SimdLaneKind laneKind) -> bool {
    uint64_t lane = 0;
    if (!extractConstNonNegativeInt(expr.args()[index], lane)) {
      return fail(name + " requires a constant integer lane index");
    }
    if (lane >= simdLaneKindCount(laneKind)) {
      return fail(name + " lane index out of range");
    }
    return true;
  };
  auto requireConstAlignExp = [&](size_t index) -> bool {
    uint64_t alignExp = 0;
    if (!extractConstNonNegativeInt(expr.args()[index], alignExp)) {
      return fail(name + " requires a constant integer alignment exponent");
    }
    if (alignExp > 4) {
      return fail(name + " alignment exponent must be in 0..4");
    }
    return true;
  };
  auto requireConstOp = [&](size_t index, auto validator, const char *opKind) -> bool {
    std::string decoded;
    std::string parseError;
    if (!extractConstStringLiteral(expr.args()[index], decoded, parseError)) {
      return fail(name + " requires a constant string " + opKind + " op");
    }
    if (!validator(decoded)) {
      return fail(name + " invalid SIMD " + opKind + " op: " + decoded);
    }
    return true;
  };
  auto validateScalarArg = [&](size_t index, ReturnKind expected, const char *typeName) -> bool {
    if (!validateExpr(params, locals, expr.args()[index])) {
      return false;
    }
    const ReturnKind actual = inference_.inferExprReturnKind(expr.args()[index], params, locals);
    if (actual != expected) {
      return fail(name + " requires " + typeName + " argument");
    }
    return true;
  };
  auto validateScalarRange = [&](size_t start, size_t count, ReturnKind expected,
                                 const char *typeName) -> bool {
    for (size_t i = 0; i < count; ++i) {
      if (!validateScalarArg(start + i, expected, typeName)) {
        return false;
      }
    }
    return true;
  };
  auto validateBufferArg = [&](size_t index) -> bool {
    if (!validateExpr(params, locals, expr.args()[index])) {
      return false;
    }
    const Expr &arg = expr.args()[index];
    std::string typeText;
    if (arg.kind() == Expr::Kind::Name) {
      if (const BindingInfo *param = findParamBinding(params, arg.name())) {
        typeText = param->typeName;
        if (!param->typeTemplateArg.empty()) {
          typeText += "<" + param->typeTemplateArg + ">";
        }
      } else if (auto it = locals.find(arg.name()); it != locals.end()) {
        typeText = it->second.typeName;
        if (!it->second.typeTemplateArg.empty()) {
          typeText += "<" + it->second.typeTemplateArg + ">";
        }
      }
    }
    if (typeText.empty()) {
      inference_.inferQueryExprTypeText(arg, params, locals, typeText);
    }
    if (typeText.empty() && arg.kind() == Expr::Kind::Call) {
      std::string memBuiltin;
      if (getBuiltinMemoryName(arg, memBuiltin) &&
          (memBuiltin == "alloc" || memBuiltin == "reinterpret") &&
          arg.templateArgs().size() == 1 && arg.args().size() == 1) {
        typeText = "Pointer<" + arg.templateArgs().front() + ">";
      }
    }
    if (!isPointerU8TypeText(typeText)) {
      return fail(name + " requires Pointer<u8> contiguous byte buffer");
    }
    return true;
  };

  // Pure register-level f32x4 / i32x4 intrinsics (safe, effects(none) compatible).
  if (name == "simd_f32x4_dot") {
    return requireArgCount(8) && validateScalarRange(0, 8, ReturnKind::Float32, "f32");
  }
  if (name == "simd_f32x4_unary_lane") {
    return requireArgCount(6) &&
           requireConstOp(
               0, [](std::string_view op) { return isValidUnaryOpName(SimdLaneKind::F32x4, op); },
               "unary") &&
           validateScalarRange(1, 4, ReturnKind::Float32, "f32") &&
           requireConstLaneIndex(5, SimdLaneKind::F32x4);
  }
  if (name == "simd_f32x4_binary_lane") {
    return requireArgCount(10) &&
           requireConstOp(
               0, [](std::string_view op) { return isValidBinaryOpName(SimdLaneKind::F32x4, op); },
               "binary") &&
           validateScalarRange(1, 8, ReturnKind::Float32, "f32") &&
           requireConstLaneIndex(9, SimdLaneKind::F32x4);
  }
  if (name == "simd_f32x4_ternary_lane") {
    return requireArgCount(14) &&
           requireConstOp(
               0,
               [](std::string_view op) { return isValidTernaryOpName(SimdLaneKind::F32x4, op); },
               "ternary") &&
           validateScalarRange(1, 12, ReturnKind::Float32, "f32") &&
           requireConstLaneIndex(13, SimdLaneKind::F32x4);
  }
  if (name == "simd_i32x4_unary_lane") {
    return requireArgCount(6) &&
           requireConstOp(
               0, [](std::string_view op) { return isValidUnaryOpName(SimdLaneKind::I32x4, op); },
               "unary") &&
           validateScalarRange(1, 4, ReturnKind::Int, "i32") &&
           requireConstLaneIndex(5, SimdLaneKind::I32x4);
  }
  if (name == "simd_i32x4_binary_lane") {
    return requireArgCount(10) &&
           requireConstOp(
               0, [](std::string_view op) { return isValidBinaryOpName(SimdLaneKind::I32x4, op); },
               "binary") &&
           validateScalarRange(1, 8, ReturnKind::Int, "i32") &&
           requireConstLaneIndex(9, SimdLaneKind::I32x4);
  }

  // Contiguous 16-byte buffer intrinsics require an unsafe definition (matches
  // at_unsafe / reinterpret in SemanticsValidatorExprScalarPointerMemory.cpp).
  if (!state_.currentValidationState.context.definitionIsUnsafe) {
    return fail(name + " requires an unsafe definition");
  }

  if (name == "simd_buf_extract_f32x4") {
    return requireArgCount(3) && validateBufferArg(0) &&
           requireConstLaneIndex(1, SimdLaneKind::F32x4) && requireConstAlignExp(2);
  }
  if (name == "simd_buf_extract_i32x4") {
    return requireArgCount(3) && validateBufferArg(0) &&
           requireConstLaneIndex(1, SimdLaneKind::I32x4) && requireConstAlignExp(2);
  }
  if (name == "simd_buf_extract_i16x8") {
    return requireArgCount(3) && validateBufferArg(0) &&
           requireConstLaneIndex(1, SimdLaneKind::I16x8) && requireConstAlignExp(2);
  }
  if (name == "simd_buf_extract_u8x16") {
    return requireArgCount(3) && validateBufferArg(0) &&
           requireConstLaneIndex(1, SimdLaneKind::U8x16) && requireConstAlignExp(2);
  }
  if (name == "simd_buf_splat_store") {
    SimdLaneKind laneKind = SimdLaneKind::F32x4;
    if (!requireArgCount(4) || !requireConstLaneType(0, laneKind) || !validateBufferArg(1) ||
        !validateExpr(params, locals, expr.args()[2])) {
      return false;
    }
    const ReturnKind valueKind = inference_.inferExprReturnKind(expr.args()[2], params, locals);
    if (!isValidScalarForLaneKind(laneKind, valueKind)) {
      return fail(name + " requires " + expectedScalarTypeName(laneKind) + " scalar value");
    }
    return requireConstAlignExp(3);
  }
  if (name == "simd_buf_replace_lane") {
    SimdLaneKind laneKind = SimdLaneKind::F32x4;
    if (!requireArgCount(6) || !requireConstLaneType(0, laneKind) || !validateBufferArg(1) ||
        !validateBufferArg(2) || !requireConstLaneIndex(3, laneKind) ||
        !validateExpr(params, locals, expr.args()[4])) {
      return false;
    }
    const ReturnKind valueKind = inference_.inferExprReturnKind(expr.args()[4], params, locals);
    if (!isValidScalarForLaneKind(laneKind, valueKind)) {
      return fail(name + " requires " + expectedScalarTypeName(laneKind) + " scalar value");
    }
    return requireConstAlignExp(5);
  }
  if (name == "simd_buf_unary") {
    SimdLaneKind laneKind = SimdLaneKind::F32x4;
    return requireArgCount(5) && requireConstLaneType(0, laneKind) &&
           requireConstOp(
               1, [&](std::string_view op) { return isValidUnaryOpName(laneKind, op); }, "unary") &&
           validateBufferArg(2) && validateBufferArg(3) && requireConstAlignExp(4);
  }
  if (name == "simd_buf_binary") {
    SimdLaneKind laneKind = SimdLaneKind::F32x4;
    return requireArgCount(6) && requireConstLaneType(0, laneKind) &&
           requireConstOp(
               1, [&](std::string_view op) { return isValidBinaryOpName(laneKind, op); },
               "binary") &&
           validateBufferArg(2) && validateBufferArg(3) && validateBufferArg(4) &&
           requireConstAlignExp(5);
  }
  if (name == "simd_buf_ternary") {
    SimdLaneKind laneKind = SimdLaneKind::F32x4;
    return requireArgCount(7) && requireConstLaneType(0, laneKind) &&
           requireConstOp(
               1, [&](std::string_view op) { return isValidTernaryOpName(laneKind, op); },
               "ternary") &&
           validateBufferArg(2) && validateBufferArg(3) && validateBufferArg(4) &&
           validateBufferArg(5) && requireConstAlignExp(6);
  }
  if (name == "simd_buf_cmp") {
    SimdLaneKind laneKind = SimdLaneKind::F32x4;
    return requireArgCount(6) && requireConstLaneType(0, laneKind) &&
           requireConstOp(
               1, [](std::string_view op) { return isValidCmpOpName(op); }, "cmp") &&
           validateBufferArg(2) && validateBufferArg(3) && validateBufferArg(4) &&
           requireConstAlignExp(5);
  }
  if (name == "simd_buf_select") {
    SimdLaneKind laneKind = SimdLaneKind::F32x4;
    return requireArgCount(6) && requireConstLaneType(0, laneKind) && validateBufferArg(1) &&
           validateBufferArg(2) && validateBufferArg(3) && validateBufferArg(4) &&
           requireConstAlignExp(5);
  }
  if (name == "simd_buf_shuffle") {
    if (!requireArgCount(4) || !validateBufferArg(0) || !validateBufferArg(1)) {
      return false;
    }
    const Expr &maskExpr = expr.args()[2];
    if (maskExpr.kind() != Expr::Kind::Literal || maskExpr.wideLiteral != Expr::WideLiteral::None) {
      return fail(name + " requires a constant integer shuffle mask");
    }
    return requireConstAlignExp(3);
  }

  return fail("unknown SIMD intrinsic: " + name);
}

} // namespace primec::semantics
