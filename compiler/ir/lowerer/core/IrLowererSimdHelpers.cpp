#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererSimdHelpers.h"

#include "primec/ir/IrSimd.h"
#include "strings/IrLowererStringLiteralHelpers.h"

#include <string_view>

namespace primec::ir_lowerer {
namespace {

constexpr std::string_view SimdNamespacePrefix = "std/intrinsics/simd/";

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

bool isVoidSimdIntrinsicName(std::string_view name) {
  return name == "simd_buf_splat_store" || name == "simd_buf_replace_lane" ||
         name == "simd_buf_unary" || name == "simd_buf_binary" || name == "simd_buf_ternary" ||
         name == "simd_buf_cmp" || name == "simd_buf_select" || name == "simd_buf_shuffle";
}

bool parseLaneType(std::string_view text, SimdLaneType &out) {
  if (text == "f32x4") {
    out = SimdLaneType::F32x4;
    return true;
  }
  if (text == "i32x4") {
    out = SimdLaneType::I32x4;
    return true;
  }
  if (text == "i16x8") {
    out = SimdLaneType::I16x8;
    return true;
  }
  if (text == "u8x16") {
    out = SimdLaneType::U8x16;
    return true;
  }
  return false;
}

bool parseUnaryOp(std::string_view text, SimdUnaryOp &out) {
  if (text == "neg") {
    out = SimdUnaryOp::Neg;
  } else if (text == "abs") {
    out = SimdUnaryOp::Abs;
  } else if (text == "sqrt") {
    out = SimdUnaryOp::Sqrt;
  } else if (text == "floor") {
    out = SimdUnaryOp::Floor;
  } else if (text == "ceil") {
    out = SimdUnaryOp::Ceil;
  } else if (text == "trunc") {
    out = SimdUnaryOp::Trunc;
  } else if (text == "nearest") {
    out = SimdUnaryOp::Nearest;
  } else if (text == "not") {
    out = SimdUnaryOp::Not;
  } else if (text == "sat_neg") {
    out = SimdUnaryOp::SatNeg;
  } else if (text == "sat_abs") {
    out = SimdUnaryOp::SatAbs;
  } else {
    return false;
  }
  return true;
}

bool parseBinaryOp(std::string_view text, SimdBinaryOp &out) {
  if (text == "add") {
    out = SimdBinaryOp::Add;
  } else if (text == "sub") {
    out = SimdBinaryOp::Sub;
  } else if (text == "mul") {
    out = SimdBinaryOp::Mul;
  } else if (text == "div") {
    out = SimdBinaryOp::Div;
  } else if (text == "min") {
    out = SimdBinaryOp::Min;
  } else if (text == "max") {
    out = SimdBinaryOp::Max;
  } else if (text == "sat_add") {
    out = SimdBinaryOp::SatAdd;
  } else if (text == "sat_sub") {
    out = SimdBinaryOp::SatSub;
  } else if (text == "and") {
    out = SimdBinaryOp::And;
  } else if (text == "or") {
    out = SimdBinaryOp::Or;
  } else if (text == "xor") {
    out = SimdBinaryOp::Xor;
  } else if (text == "andnot") {
    out = SimdBinaryOp::AndNot;
  } else if (text == "shl") {
    out = SimdBinaryOp::Shl;
  } else if (text == "shr_s") {
    out = SimdBinaryOp::ShrS;
  } else if (text == "shr_u") {
    out = SimdBinaryOp::ShrU;
  } else {
    return false;
  }
  return true;
}

bool parseTernaryOp(std::string_view text, SimdTernaryOp &out) {
  if (text == "fma") {
    out = SimdTernaryOp::Fma;
    return true;
  }
  if (text == "fnma") {
    out = SimdTernaryOp::Fnma;
    return true;
  }
  return false;
}

bool parseCmpOp(std::string_view text, SimdCmpOp &out) {
  if (text == "eq") {
    out = SimdCmpOp::Eq;
  } else if (text == "ne") {
    out = SimdCmpOp::Ne;
  } else if (text == "lt") {
    out = SimdCmpOp::Lt;
  } else if (text == "le") {
    out = SimdCmpOp::Le;
  } else if (text == "gt") {
    out = SimdCmpOp::Gt;
  } else if (text == "ge") {
    out = SimdCmpOp::Ge;
  } else {
    return false;
  }
  return true;
}

bool decodeStringArg(const HirExprView &arg, std::string &decoded, std::string &error) {
  if (arg.kind() != HirExprKind::StringLiteral) {
    error = "SIMD intrinsic requires a constant string literal argument";
    return false;
  }
  return parseLowererStringLiteral(arg.stringValue(), decoded, error);
}

bool decodeNonNegativeConst(const HirExprView &arg,
                            uint64_t maxVal,
                            const char *label,
                            uint8_t &out,
                            std::string &error) {
  if (arg.kind() != HirExprKind::Literal) {
    error = std::string("SIMD intrinsic requires a constant integer ") + label;
    return false;
  }
  if (!arg.isUnsigned && static_cast<int64_t>(arg.literalValue()) < 0) {
    error = std::string("SIMD intrinsic ") + label + " out of range";
    return false;
  }
  if (arg.literalValue() > maxVal) {
    error = std::string("SIMD intrinsic ") + label + " out of range";
    return false;
  }
  out = static_cast<uint8_t>(arg.literalValue());
  return true;
}

bool emitPack4(const OperatorExprServices &s,
               const HirExprView &expr,
               const LocalMap &localsIn,
               size_t firstArg,
               SimdLaneType laneType) {
  auto &instructions = s.setupStage.function.instructions;
  if (!s.emitExpr(expr.args()[firstArg], localsIn)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdSplat, packSimdLaneTypeImm(laneType));
  for (uint8_t lane = 1; lane < 4; ++lane) {
    if (!s.emitExpr(expr.args()[firstArg + lane], localsIn)) {
      return false;
    }
    uint64_t laneImm = 0;
    if (!packSimdLaneImm(laneType, lane, laneImm)) {
      s.error = "invalid SIMD lane index";
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdReplaceLane, laneImm);
  }
  return true;
}

bool emitLoadVec(const OperatorExprServices &s,
                 const HirExprView &ptrExpr,
                 const LocalMap &localsIn,
                 uint64_t memImm) {
  if (!s.emitExpr(ptrExpr, localsIn)) {
    return false;
  }
  IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(IrOpcode::SimdLoad, memImm);
  return true;
}

} // namespace

bool getBuiltinSimdName(const HirExprView &expr, std::string &out) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || expr.name().empty()) {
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

bool isVoidSimdBuiltinCall(const HirExprView &expr) {
  std::string name;
  return getBuiltinSimdName(expr, name) && isVoidSimdIntrinsicName(name);
}

LocalInfo::ValueKind simdBuiltinValueKind(const std::string &name) {
  if (name == "simd_f32x4_dot" || name == "simd_f32x4_unary_lane" ||
      name == "simd_f32x4_binary_lane" || name == "simd_f32x4_ternary_lane" ||
      name == "simd_buf_extract_f32x4") {
    return LocalInfo::ValueKind::Float32;
  }
  if (name == "simd_i32x4_unary_lane" || name == "simd_i32x4_binary_lane" ||
      name == "simd_buf_extract_i32x4" || name == "simd_buf_extract_i16x8") {
    return LocalInfo::ValueKind::Int32;
  }
  if (name == "simd_buf_extract_u8x16") {
    return LocalInfo::ValueKind::UInt8;
  }
  return LocalInfo::ValueKind::Unknown;
}

std::optional<bool> tryEmitSimdBuiltinExpr(const OperatorExprServices &s,
                                           const HirExprView &expr,
                                           const LocalMap &localsIn) {
  std::string name;
  if (!getBuiltinSimdName(expr, name)) {
    return std::nullopt;
  }
  auto &instructions = s.setupStage.function.instructions;
  auto &error = s.error;

  auto decodeLaneTypeAndMemImm = [&](size_t laneArgIndex,
                                     size_t alignArgIndex,
                                     SimdLaneType &laneType,
                                     uint64_t &memImm) -> bool {
    std::string laneText;
    if (!decodeStringArg(expr.args()[laneArgIndex], laneText, error) ||
        !parseLaneType(laneText, laneType)) {
      if (error.empty()) {
        error = "unknown SIMD lane type: " + laneText;
      }
      return false;
    }
    uint8_t alignExp = 0;
    if (!decodeNonNegativeConst(
            expr.args()[alignArgIndex], SimdMaxAlignExp, "alignment exponent", alignExp, error)) {
      return false;
    }
    if (!packSimdMemoryImm(laneType, alignExp, memImm)) {
      error = "invalid SIMD memory immediate";
      return false;
    }
    return true;
  };

  if (name == "simd_f32x4_dot") {
    if (expr.args().size() != 8) {
      error = "simd_f32x4_dot requires 8 arguments";
      return false;
    }
    if (!emitPack4(s, expr, localsIn, 0, SimdLaneType::F32x4) ||
        !emitPack4(s, expr, localsIn, 4, SimdLaneType::F32x4)) {
      return false;
    }
    uint64_t mulImm = 0;
    packSimdOpImm(SimdLaneType::F32x4, SimdBinaryOp::Mul, mulImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdBinary, mulImm);

    // Extract lanes via Dup (keeps the Simd128 strictly on the SSA stack, never in a 64-bit
    // local slot) and sum left-to-right ((p0 + p1) + p2) + p3 to match scalar dot order.
    int32_t laneLocals[4] = {};
    for (uint8_t lane = 0; lane < 4; ++lane) {
      if (lane < 3) {
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::Dup, 0);
      }
      uint64_t extractImm = 0;
      packSimdLaneImm(SimdLaneType::F32x4, lane, extractImm);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdExtractLane, extractImm);
      laneLocals[lane] = s.allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(laneLocals[lane]));
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(laneLocals[0]));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(laneLocals[1]));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddF32, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(laneLocals[2]));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddF32, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(laneLocals[3]));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddF32, 0);
    return true;
  }

  auto emitRegUnary = [&](SimdLaneType laneType) -> bool {
    std::string opText;
    SimdUnaryOp op{};
    uint8_t lane = 0;
    if (expr.args().size() != 6 || !decodeStringArg(expr.args()[0], opText, error) ||
        !parseUnaryOp(opText, op) || !isValidSimdUnaryOp(laneType, op) ||
        !decodeNonNegativeConst(expr.args()[5], 3, "lane index", lane, error)) {
      if (error.empty()) {
        error = "invalid SIMD unary lane intrinsic arguments";
      }
      return false;
    }
    if (!emitPack4(s, expr, localsIn, 1, laneType)) {
      return false;
    }
    uint64_t opImm = 0;
    uint64_t laneImm = 0;
    packSimdOpImm(laneType, op, opImm);
    packSimdLaneImm(laneType, lane, laneImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdUnary, opImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdExtractLane, laneImm);
    return true;
  };

  auto emitRegBinary = [&](SimdLaneType laneType) -> bool {
    std::string opText;
    SimdBinaryOp op{};
    uint8_t lane = 0;
    if (expr.args().size() != 10 || !decodeStringArg(expr.args()[0], opText, error) ||
        !parseBinaryOp(opText, op) || !isValidSimdBinaryOp(laneType, op) ||
        !decodeNonNegativeConst(expr.args()[9], 3, "lane index", lane, error)) {
      if (error.empty()) {
        error = "invalid SIMD binary lane intrinsic arguments";
      }
      return false;
    }
    if (!emitPack4(s, expr, localsIn, 1, laneType) || !emitPack4(s, expr, localsIn, 5, laneType)) {
      return false;
    }
    uint64_t opImm = 0;
    uint64_t laneImm = 0;
    packSimdOpImm(laneType, op, opImm);
    packSimdLaneImm(laneType, lane, laneImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdBinary, opImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdExtractLane, laneImm);
    return true;
  };

  if (name == "simd_f32x4_unary_lane") {
    return emitRegUnary(SimdLaneType::F32x4);
  }
  if (name == "simd_i32x4_unary_lane") {
    return emitRegUnary(SimdLaneType::I32x4);
  }
  if (name == "simd_f32x4_binary_lane") {
    return emitRegBinary(SimdLaneType::F32x4);
  }
  if (name == "simd_i32x4_binary_lane") {
    return emitRegBinary(SimdLaneType::I32x4);
  }
  if (name == "simd_f32x4_ternary_lane") {
    std::string opText;
    SimdTernaryOp op{};
    uint8_t lane = 0;
    if (expr.args().size() != 14 || !decodeStringArg(expr.args()[0], opText, error) ||
        !parseTernaryOp(opText, op) || !isValidSimdTernaryOp(SimdLaneType::F32x4, op) ||
        !decodeNonNegativeConst(expr.args()[13], 3, "lane index", lane, error)) {
      if (error.empty()) {
        error = "invalid simd_f32x4_ternary_lane arguments";
      }
      return false;
    }
    if (!emitPack4(s, expr, localsIn, 1, SimdLaneType::F32x4) ||
        !emitPack4(s, expr, localsIn, 5, SimdLaneType::F32x4) ||
        !emitPack4(s, expr, localsIn, 9, SimdLaneType::F32x4)) {
      return false;
    }
    uint64_t opImm = 0;
    uint64_t laneImm = 0;
    packSimdOpImm(SimdLaneType::F32x4, op, opImm);
    packSimdLaneImm(SimdLaneType::F32x4, lane, laneImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdTernary, opImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdExtractLane, laneImm);
    return true;
  }

  auto emitBufExtract = [&](SimdLaneType laneType) -> bool {
    uint8_t lane = 0;
    uint8_t alignExp = 0;
    uint64_t memImm = 0;
    uint64_t laneImm = 0;
    if (expr.args().size() != 3 ||
        !decodeNonNegativeConst(
            expr.args()[1], simdLaneCount(laneType) - 1, "lane index", lane, error) ||
        !decodeNonNegativeConst(expr.args()[2], SimdMaxAlignExp, "alignment exponent", alignExp,
                                error) ||
        !packSimdMemoryImm(laneType, alignExp, memImm) || !packSimdLaneImm(laneType, lane, laneImm)) {
      if (error.empty()) {
        error = "invalid SIMD buffer extract arguments";
      }
      return false;
    }
    if (!emitLoadVec(s, expr.args()[0], localsIn, memImm)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdExtractLane, laneImm);
    return true;
  };

  if (name == "simd_buf_extract_f32x4") {
    return emitBufExtract(SimdLaneType::F32x4);
  }
  if (name == "simd_buf_extract_i32x4") {
    return emitBufExtract(SimdLaneType::I32x4);
  }
  if (name == "simd_buf_extract_i16x8") {
    return emitBufExtract(SimdLaneType::I16x8);
  }
  if (name == "simd_buf_extract_u8x16") {
    return emitBufExtract(SimdLaneType::U8x16);
  }

  if (name == "simd_buf_splat_store") {
    SimdLaneType laneType = SimdLaneType::F32x4;
    uint64_t memImm = 0;
    if (expr.args().size() != 4 || !decodeLaneTypeAndMemImm(0, 3, laneType, memImm)) {
      return false;
    }
    if (!s.emitExpr(expr.args()[1], localsIn) || !s.emitExpr(expr.args()[2], localsIn)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdSplat, packSimdLaneTypeImm(laneType));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  if (name == "simd_buf_replace_lane") {
    SimdLaneType laneType = SimdLaneType::F32x4;
    uint64_t memImm = 0;
    uint8_t lane = 0;
    uint64_t laneImm = 0;
    if (expr.args().size() != 6 || !decodeLaneTypeAndMemImm(0, 5, laneType, memImm) ||
        !decodeNonNegativeConst(
            expr.args()[3], simdLaneCount(laneType) - 1, "lane index", lane, error) ||
        !packSimdLaneImm(laneType, lane, laneImm)) {
      return false;
    }
    if (!s.emitExpr(expr.args()[1], localsIn) || !emitLoadVec(s, expr.args()[2], localsIn, memImm) ||
        !s.emitExpr(expr.args()[4], localsIn)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdReplaceLane, laneImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  if (name == "simd_buf_unary") {
    SimdLaneType laneType = SimdLaneType::F32x4;
    uint64_t memImm = 0;
    std::string opText;
    SimdUnaryOp op{};
    if (expr.args().size() != 5 || !decodeLaneTypeAndMemImm(0, 4, laneType, memImm) ||
        !decodeStringArg(expr.args()[1], opText, error) || !parseUnaryOp(opText, op) ||
        !isValidSimdUnaryOp(laneType, op)) {
      if (error.empty()) {
        error = "invalid SIMD unary op: " + opText;
      }
      return false;
    }
    uint64_t opImm = 0;
    packSimdOpImm(laneType, op, opImm);
    if (!s.emitExpr(expr.args()[2], localsIn) || !emitLoadVec(s, expr.args()[3], localsIn, memImm)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdUnary, opImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  if (name == "simd_buf_binary") {
    SimdLaneType laneType = SimdLaneType::F32x4;
    uint64_t memImm = 0;
    std::string opText;
    SimdBinaryOp op{};
    if (expr.args().size() != 6 || !decodeLaneTypeAndMemImm(0, 5, laneType, memImm) ||
        !decodeStringArg(expr.args()[1], opText, error) || !parseBinaryOp(opText, op) ||
        !isValidSimdBinaryOp(laneType, op)) {
      if (error.empty()) {
        error = "invalid SIMD binary op: " + opText;
      }
      return false;
    }
    uint64_t opImm = 0;
    packSimdOpImm(laneType, op, opImm);
    if (!s.emitExpr(expr.args()[2], localsIn) || !emitLoadVec(s, expr.args()[3], localsIn, memImm) ||
        !emitLoadVec(s, expr.args()[4], localsIn, memImm)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdBinary, opImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  if (name == "simd_buf_ternary") {
    SimdLaneType laneType = SimdLaneType::F32x4;
    uint64_t memImm = 0;
    std::string opText;
    SimdTernaryOp op{};
    if (expr.args().size() != 7 || !decodeLaneTypeAndMemImm(0, 6, laneType, memImm) ||
        !decodeStringArg(expr.args()[1], opText, error) || !parseTernaryOp(opText, op) ||
        !isValidSimdTernaryOp(laneType, op)) {
      if (error.empty()) {
        error = "invalid SIMD ternary op: " + opText;
      }
      return false;
    }
    uint64_t opImm = 0;
    packSimdOpImm(laneType, op, opImm);
    if (!s.emitExpr(expr.args()[2], localsIn) || !emitLoadVec(s, expr.args()[3], localsIn, memImm) ||
        !emitLoadVec(s, expr.args()[4], localsIn, memImm) ||
        !emitLoadVec(s, expr.args()[5], localsIn, memImm)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdTernary, opImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  if (name == "simd_buf_cmp") {
    SimdLaneType laneType = SimdLaneType::F32x4;
    uint64_t memImm = 0;
    std::string opText;
    SimdCmpOp op{};
    if (expr.args().size() != 6 || !decodeLaneTypeAndMemImm(0, 5, laneType, memImm) ||
        !decodeStringArg(expr.args()[1], opText, error) || !parseCmpOp(opText, op) ||
        !isValidSimdCmpOp(laneType, op)) {
      if (error.empty()) {
        error = "invalid SIMD cmp op: " + opText;
      }
      return false;
    }
    uint64_t opImm = 0;
    packSimdOpImm(laneType, op, opImm);
    if (!s.emitExpr(expr.args()[2], localsIn) || !emitLoadVec(s, expr.args()[3], localsIn, memImm) ||
        !emitLoadVec(s, expr.args()[4], localsIn, memImm)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdCmp, opImm);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  if (name == "simd_buf_select") {
    SimdLaneType laneType = SimdLaneType::F32x4;
    uint64_t memImm = 0;
    if (expr.args().size() != 6 || !decodeLaneTypeAndMemImm(0, 5, laneType, memImm)) {
      return false;
    }
    if (!s.emitExpr(expr.args()[1], localsIn) || !emitLoadVec(s, expr.args()[2], localsIn, memImm) ||
        !emitLoadVec(s, expr.args()[3], localsIn, memImm) ||
        !emitLoadVec(s, expr.args()[4], localsIn, memImm)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::SimdSelect, packSimdLaneTypeImm(laneType));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  if (name == "simd_buf_shuffle") {
    uint8_t alignExp = 0;
    uint64_t memImm = 0;
    if (expr.args().size() != 4 || expr.args()[2].kind() != HirExprKind::Literal ||
        !decodeNonNegativeConst(expr.args()[3], SimdMaxAlignExp, "alignment exponent", alignExp,
                                error) ||
        !packSimdMemoryImm(SimdLaneType::U8x16, alignExp, memImm)) {
      if (error.empty()) {
        error = "invalid simd_buf_shuffle arguments";
      }
      return false;
    }
    const uint64_t shuffleMask = expr.args()[2].literalValue();
    if (!s.emitExpr(expr.args()[0], localsIn) || !emitLoadVec(s, expr.args()[1], localsIn, memImm)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdShuffle, shuffleMask);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::SimdStore, memImm);
    return true;
  }

  error = "unknown SIMD intrinsic: " + name;
  return false;
}

} // namespace primec::ir_lowerer
