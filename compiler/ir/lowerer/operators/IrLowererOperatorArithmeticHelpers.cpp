#include "operators/IrLowererNarrowIntegerCut.h"
#include "operators/IrLowererOperatorArithmeticHelpers.h"

#include "core/IrLowererSemanticProductCoverage.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <functional>
#include <optional>
#include <vector>
#include "primec/support/BitwiseOperatorNames.h"

namespace primec::ir_lowerer {

namespace {

std::string vectorHelperBaseForPath(const std::string &typePath) {
  if (typePath == "/std/math/Vec2") {
    return "/std/math/vec2";
  }
  if (typePath == "/std/math/Vec3") {
    return "/std/math/vec3";
  }
  if (typePath == "/std/math/Vec4") {
    return "/std/math/vec4";
  }
  return "";
}

std::string matrixHelperBaseForPath(const std::string &typePath) {
  if (typePath == "/std/math/Mat2") {
    return "/std/math/mat2";
  }
  if (typePath == "/std/math/Mat3") {
    return "/std/math/mat3";
  }
  if (typePath == "/std/math/Mat4") {
    return "/std/math/mat4";
  }
  return "";
}

std::string quaternionHelperBaseForPath(const std::string &typePath) {
  if (typePath == "/std/math/Quat") {
    return "/std/math/quat";
  }
  return "";
}

bool isNumericScalarKind(LocalInfo::ValueKind kind) {
  return kind == LocalInfo::ValueKind::Int32 || kind == LocalInfo::ValueKind::Int64 ||
         (kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8) || kind == LocalInfo::ValueKind::Float32 ||
         kind == LocalInfo::ValueKind::Float64;
}

bool isSemanticPointerOperandTypeText(const std::string &typeText) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
    return false;
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  if (base != "Pointer") {
    return false;
  }
  std::vector<std::string> args;
  return splitTemplateArgs(argText, args) && args.size() == 1;
}

bool classifySemanticPointerOperand(const Expr &expr,
                                    const SemanticProductTargetAdapter *semanticProductTargets,
                                    bool &isPointerOut) {
  isPointerOut = false;
  if (expr.kind() != Expr::Kind::Name || semanticProductTargets == nullptr ||
      !semanticProductTargets->hasSemanticProduct ||
      semanticProductTargets->semanticProgram == nullptr || expr.semanticNodeId == 0) {
    return false;
  }
  const SemanticProgram *semanticProgram = semanticProductTargets->semanticProgram;
  if (const auto *bindingFact = findSemanticProductBindingFact(*semanticProductTargets, expr)) {
    isPointerOut = isSemanticPointerOperandTypeText(resolveSemanticProductTypeText(
        semanticProgram, bindingFact->bindingTypeText, bindingFact->bindingTypeTextId));
    return true;
  }
  if (const auto *localAutoFact =
          findSemanticProductLocalAutoFactBySemanticId(*semanticProductTargets, expr)) {
    isPointerOut = isSemanticPointerOperandTypeText(resolveSemanticProductTypeText(
        semanticProgram, localAutoFact->bindingTypeText, localAutoFact->bindingTypeTextId));
    return true;
  }
  if (const auto *queryFact = findSemanticProductQueryFactBySemanticId(*semanticProductTargets, expr)) {
    std::string typeText = resolveSemanticProductTypeText(
        semanticProgram, queryFact->queryTypeText, queryFact->queryTypeTextId);
    if (typeText.empty()) {
      typeText = resolveSemanticProductTypeText(
          semanticProgram, queryFact->bindingTypeText, queryFact->bindingTypeTextId);
    }
    isPointerOut = isSemanticPointerOperandTypeText(typeText);
    return true;
  }
  return false;
}

void rewriteHelperCall(const Expr &expr, const std::string &helperPath, Expr &rewrittenExpr) {
  rewrittenExpr = expr;
  rewrittenExpr.setName(helperPath);
  rewrittenExpr.mutableNamespacePrefix().clear();
  rewrittenExpr.isMethodCall = false;
  rewrittenExpr.isFieldAccess = false;
}

// The scalar helpers take an f32; any other numeric operand is converted at the call.
void rewriteScalarHelperCall(const Expr &expr,
                             const std::string &helperPath,
                             size_t scalarIndex,
                             LocalInfo::ValueKind scalarKind,
                             Expr &rewrittenExpr) {
  rewriteHelperCall(expr, helperPath, rewrittenExpr);
  if (scalarKind == LocalInfo::ValueKind::Float32) {
    return;
  }
  Expr convertExpr;
  convertExpr.setKind(Expr::Kind::Call);
  convertExpr.setName("convert");
  convertExpr.mutableTemplateArgs() = {"f32"};
  convertExpr.mutableArgs().push_back(expr.args()[scalarIndex]);
  convertExpr.mutableArgNames().push_back(std::nullopt);
  rewrittenExpr.mutableArgs()[scalarIndex] = std::move(convertExpr);
  if (rewrittenExpr.argNames().size() > scalarIndex) {
    rewrittenExpr.mutableArgNames()[scalarIndex] = std::nullopt;
  }
}

bool rewriteMathArithmeticCall(const Expr &expr,
                               const LocalMap &localsIn,
                               const ExprLocalsValueKindFn &inferExprKind,
                               const InferStructExprPathWithLocalsFn &inferStructExprPath,
                               Expr &rewrittenExpr) {
  std::string builtin;
  if (!getBuiltinOperatorName(expr, builtin) || expr.args().size() != 2) {
    return false;
  }
  const std::string leftType = inferStructExprPath(expr.args()[0], localsIn);
  const std::string rightType = inferStructExprPath(expr.args()[1], localsIn);
  const std::string resultType = inferStructExprPath(expr, localsIn);
  const std::string leftVectorBase = vectorHelperBaseForPath(leftType);
  const std::string rightVectorBase = vectorHelperBaseForPath(rightType);
  const std::string leftMatrixBase = matrixHelperBaseForPath(leftType);
  const std::string rightMatrixBase = matrixHelperBaseForPath(rightType);
  const std::string leftQuaternionBase = quaternionHelperBaseForPath(leftType);
  const std::string rightQuaternionBase = quaternionHelperBaseForPath(rightType);
  const LocalInfo::ValueKind leftKind = inferExprKind(expr.args()[0], localsIn);
  const LocalInfo::ValueKind rightKind = inferExprKind(expr.args()[1], localsIn);
  if (builtin == "plus" && !leftVectorBase.empty() && leftType == rightType) {
    rewriteHelperCall(expr, leftVectorBase + "_add_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "minus" && !leftVectorBase.empty() && leftType == rightType) {
    rewriteHelperCall(expr, leftVectorBase + "_sub_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && !leftVectorBase.empty() && isNumericScalarKind(rightKind)) {
    rewriteScalarHelperCall(expr, leftVectorBase + "_scale_internal", 1, rightKind, rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && isNumericScalarKind(leftKind) && !rightVectorBase.empty()) {
    rewriteScalarHelperCall(
        expr, rightVectorBase + "_scale_left_internal", 0, leftKind, rewrittenExpr);
    return true;
  }
  if (builtin == "divide" && !leftVectorBase.empty() && isNumericScalarKind(rightKind)) {
    rewriteScalarHelperCall(
        expr, leftVectorBase + "_div_scalar_internal", 1, rightKind, rewrittenExpr);
    return true;
  }
  if (builtin == "plus" && !leftMatrixBase.empty() && leftType == rightType) {
    rewriteHelperCall(expr, leftMatrixBase + "_add_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "plus" && !leftQuaternionBase.empty() && leftType == rightType) {
    rewriteHelperCall(expr, leftQuaternionBase + "_add_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "minus" && !leftMatrixBase.empty() && leftType == rightType) {
    rewriteHelperCall(expr, leftMatrixBase + "_sub_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "minus" && !leftQuaternionBase.empty() && leftType == rightType) {
    rewriteHelperCall(expr, leftQuaternionBase + "_sub_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && !leftMatrixBase.empty() && isNumericScalarKind(rightKind)) {
    rewriteScalarHelperCall(expr, leftMatrixBase + "_scale_internal", 1, rightKind, rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && !leftQuaternionBase.empty() && isNumericScalarKind(rightKind)) {
    rewriteScalarHelperCall(
        expr, leftQuaternionBase + "_scale_internal", 1, rightKind, rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && isNumericScalarKind(leftKind) && !rightMatrixBase.empty()) {
    rewriteScalarHelperCall(
        expr, rightMatrixBase + "_scale_left_internal", 0, leftKind, rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && isNumericScalarKind(leftKind) && !rightQuaternionBase.empty()) {
    rewriteScalarHelperCall(
        expr, rightQuaternionBase + "_scale_left_internal", 0, leftKind, rewrittenExpr);
    return true;
  }
  if (builtin == "divide" && !leftMatrixBase.empty() && isNumericScalarKind(rightKind)) {
    rewriteScalarHelperCall(
        expr, leftMatrixBase + "_div_scalar_internal", 1, rightKind, rewrittenExpr);
    return true;
  }
  if (builtin == "divide" && !leftQuaternionBase.empty() && isNumericScalarKind(rightKind)) {
    rewriteScalarHelperCall(
        expr, leftQuaternionBase + "_div_scalar_internal", 1, rightKind, rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Mat2" && rightType == "/std/math/Vec2") {
    rewriteHelperCall(expr, "/std/math/mat2_mul_vec2_internal", rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Mat3" && rightType == "/std/math/Vec3") {
    rewriteHelperCall(expr, "/std/math/mat3_mul_vec3_internal", rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Mat4" && rightType == "/std/math/Vec4") {
    rewriteHelperCall(expr, "/std/math/mat4_mul_vec4_internal", rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Mat2" && rightType == "/std/math/Mat2") {
    rewriteHelperCall(expr, "/std/math/mat2_mul_mat2_internal", rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Mat3" && rightType == "/std/math/Mat3") {
    rewriteHelperCall(expr, "/std/math/mat3_mul_mat3_internal", rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Mat4" && rightType == "/std/math/Mat4") {
    rewriteHelperCall(expr, "/std/math/mat4_mul_mat4_internal", rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Quat" && rightType == "/std/math/Quat") {
    rewriteHelperCall(expr, "/std/math/quat_multiply_internal", rewrittenExpr);
    return true;
  }
  if (leftType == "/std/math/Quat" && rightType == "/std/math/Vec3") {
    rewriteHelperCall(expr, "/std/math/quat_rotate_vec3_internal", rewrittenExpr);
    return true;
  }
  // Semantic-product call targets can preserve builtin names (for example
  // "/multiply") while still publishing a concrete struct return type. Use
  // that return type to recover struct math rewrites when operand struct
  // inference is incomplete.
  if (builtin == "multiply" && leftType == "/std/math/Mat2" && resultType == "/std/math/Vec2") {
    rewriteHelperCall(expr, "/std/math/mat2_mul_vec2_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && leftType == "/std/math/Mat3" && resultType == "/std/math/Vec3") {
    rewriteHelperCall(expr, "/std/math/mat3_mul_vec3_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && leftType == "/std/math/Mat4" && resultType == "/std/math/Vec4") {
    rewriteHelperCall(expr, "/std/math/mat4_mul_vec4_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && leftType == "/std/math/Mat2" && resultType == "/std/math/Mat2") {
    rewriteHelperCall(expr, "/std/math/mat2_mul_mat2_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && leftType == "/std/math/Mat3" && resultType == "/std/math/Mat3") {
    rewriteHelperCall(expr, "/std/math/mat3_mul_mat3_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && leftType == "/std/math/Mat4" && resultType == "/std/math/Mat4") {
    rewriteHelperCall(expr, "/std/math/mat4_mul_mat4_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && leftType == "/std/math/Quat" && resultType == "/std/math/Quat") {
    rewriteHelperCall(expr, "/std/math/quat_multiply_internal", rewrittenExpr);
    return true;
  }
  if (builtin == "multiply" && leftType == "/std/math/Quat" && resultType == "/std/math/Vec3") {
    rewriteHelperCall(expr, "/std/math/quat_rotate_vec3_internal", rewrittenExpr);
    return true;
  }
  return false;
}

// `bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl` and `shr` on integer operands of one type
// (docs/spec/host-and-core-library.md). The I32 forms keep an i32 canonical, so no SextI32 follows; a u8 shift
// takes its count modulo 8 and a left shift drops the bits above the byte.
OperatorArithmeticEmitResult emitBitwiseOperatorExpr(const std::string &builtin,
                                                     const Expr &expr,
                                                     const LocalMap &localsIn,
                                                     const ExprLocalsPredicateFn &emitExpr,
                                                     const ExprLocalsValueKindFn &inferExprKind,
                                                     const EmitInstructionFn &emitInstruction,
                                                     std::string &error) {
  const bool isNot = builtin == "bit_not";
  if (expr.args().size() != (isNot ? 1u : 2u)) {
    error =
        builtin + (isNot ? " requires exactly one argument" : " requires exactly two arguments");
    return OperatorArithmeticEmitResult::Error;
  }
  for (const Expr &arg : expr.args()) {
    if (!emitExpr(arg, localsIn)) {
      return OperatorArithmeticEmitResult::Error;
    }
  }
  using Kind = LocalInfo::ValueKind;
  const Kind kind = inferExprKind(expr.args().front(), localsIn);
  if (kind != Kind::Int32 && kind != Kind::Int64 && kind != Kind::UInt64 && kind != Kind::UInt8) {
    error = "bitwise operators require integer operands";
    return OperatorArithmeticEmitResult::Error;
  }
  const bool isI32 = kind == Kind::Int32;
  const bool isU8 = kind == Kind::UInt8;
  if (isNot) {
    const uint64_t allBits = isU8 ? 0xFFu : ~uint64_t{0};
    emitInstruction(isI32 ? IrOpcode::PushI32 : IrOpcode::PushI64, allBits);
    emitInstruction(isI32 ? IrOpcode::XorI32 : IrOpcode::XorI64, 0);
    return OperatorArithmeticEmitResult::Handled;
  }
  if (builtin == "bit_and") {
    emitInstruction(isI32 ? IrOpcode::AndI32 : IrOpcode::AndI64, 0);
  } else if (builtin == "bit_or") {
    emitInstruction(isI32 ? IrOpcode::OrI32 : IrOpcode::OrI64, 0);
  } else if (builtin == "bit_xor") {
    emitInstruction(isI32 ? IrOpcode::XorI32 : IrOpcode::XorI64, 0);
  } else {
    const bool isLeft = builtin == "shl";
    // A narrow type takes its shift count modulo its width, in the slot kind of the type.
    const int narrowBits = narrowIntegerBits(narrowIntegerOfExpr(expr));
    if (narrowBits != 0) {
      emitInstruction(isI32 ? IrOpcode::PushI32 : IrOpcode::PushI64,
                      static_cast<uint64_t>(narrowBits - 1));
      emitInstruction(isI32 ? IrOpcode::AndI32 : IrOpcode::AndI64, 0);
    }
    if (isU8) {
      emitInstruction(IrOpcode::PushI64, 7);
      emitInstruction(IrOpcode::AndI64, 0);
    }
    if (isI32) {
      emitInstruction(isLeft ? IrOpcode::ShlI32 : IrOpcode::ShrI32, 0);
    } else if (isLeft) {
      emitInstruction(IrOpcode::ShlI64, 0);
    } else {
      emitInstruction(kind == Kind::Int64 ? IrOpcode::ShrI64 : IrOpcode::ShrU64, 0);
    }
    if (isU8 && isLeft) {
      emitInstruction(IrOpcode::ZextU8, 0);
    }
  }
  return OperatorArithmeticEmitResult::Handled;
}

} // namespace

OperatorArithmeticEmitResult emitArithmeticOperatorExpr(const Expr &expr,
                                                        const LocalMap &localsIn,
                                                        const ExprLocalsPredicateFn &emitExpr,
                                                        const ExprLocalsValueKindFn &inferExprKind,
                                                        const InferStructExprPathWithLocalsFn &inferStructExprPath,
                                                        const CombineNumericKindsFn &combineNumericKinds,
                                                        const EmitInstructionFn &emitInstruction,
                                                        std::string &error,
                                                        const SemanticProductTargetAdapter *semanticProductTargets) {
  std::string builtin;
  if (!getBuiltinOperatorName(expr, builtin)) {
    return OperatorArithmeticEmitResult::NotHandled;
  }
  if (isBitwiseOperatorName(builtin)) {
    return emitBitwiseOperatorExpr(
        builtin, expr, localsIn, emitExpr, inferExprKind, emitInstruction, error);
  }

  if (builtin == "negate") {
    if (expr.args().size() != 1) {
      error = "negate requires exactly one argument";
      return OperatorArithmeticEmitResult::Error;
    }
    if (!emitExpr(expr.args().front(), localsIn)) {
      return OperatorArithmeticEmitResult::Error;
    }
    LocalInfo::ValueKind kind = inferExprKind(expr.args().front(), localsIn);
    if (kind == LocalInfo::ValueKind::Bool || kind == LocalInfo::ValueKind::Unknown) {
      error = "negate requires numeric operand";
      return OperatorArithmeticEmitResult::Error;
    }
    if ((kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8)) {
      error = "negate does not support unsigned operands";
      return OperatorArithmeticEmitResult::Error;
    }
    IrOpcode negOp = IrOpcode::NegI32;
    if (kind == LocalInfo::ValueKind::Int64) {
      negOp = IrOpcode::NegI64;
    } else if (kind == LocalInfo::ValueKind::Float64) {
      negOp = IrOpcode::NegF64;
    } else if (kind == LocalInfo::ValueKind::Float32) {
      negOp = IrOpcode::NegF32;
    }
    emitInstruction(negOp, 0);
    if (negOp == IrOpcode::NegI32) {
      // i32 wraps at 32 bits (see IrPureSemantics.h).
      emitInstruction(IrOpcode::SextI32, 0);
    }
    return OperatorArithmeticEmitResult::Handled;
  }

  if (expr.args().size() != 2) {
    error = builtin + " requires exactly two arguments";
    return OperatorArithmeticEmitResult::Error;
  }
  Expr rewrittenExpr;
  if (rewriteMathArithmeticCall(expr, localsIn, inferExprKind, inferStructExprPath, rewrittenExpr)) {
    return emitExpr(rewrittenExpr, localsIn) ? OperatorArithmeticEmitResult::Handled
                                             : OperatorArithmeticEmitResult::Error;
  }
  auto isScalarReferenceValueOperand = [&](const Expr &candidate,
                                           const LocalMap &localsRef) -> bool {
    if (candidate.kind() != Expr::Kind::Name) {
      return false;
    }
    bool semanticPointer = false;
    if (classifySemanticPointerOperand(candidate, semanticProductTargets, semanticPointer) &&
        semanticPointer) {
      return false;
    }
    auto it = localsRef.find(candidate.name());
    if (it == localsRef.end()) {
      return false;
    }
    const LocalInfo &info = it->second;
    if (info.kind != LocalInfo::Kind::Reference) {
      return false;
    }
    if (info.referenceToArray || info.referenceToVector || info.referenceToBuffer || hasKeyValueKinds(info) ||
        info.isFileHandle || info.isResult || info.isUninitializedStorage || info.targetsUninitializedStorage ||
        info.isSoaVector || !info.structTypeName.empty()) {
      return false;
    }
    LocalInfo::ValueKind offsetKind = info.valueKind;
    if (offsetKind == LocalInfo::ValueKind::Unknown) {
      offsetKind = inferExprKind(candidate, localsRef);
    }
    return offsetKind == LocalInfo::ValueKind::Int32 || offsetKind == LocalInfo::ValueKind::Int64 ||
           (offsetKind == LocalInfo::ValueKind::UInt64 || offsetKind == LocalInfo::ValueKind::UInt8);
  };
  std::function<bool(const Expr &, const LocalMap &)> isPointerOperand;
  isPointerOperand = [&](const Expr &candidate, const LocalMap &localsRef) -> bool {
    if (candidate.kind() == Expr::Kind::Name) {
      bool semanticPointer = false;
      if (classifySemanticPointerOperand(candidate, semanticProductTargets, semanticPointer)) {
        return semanticPointer;
      }
      auto it = localsRef.find(candidate.name());
      if (it == localsRef.end()) {
        return false;
      }
      if (it->second.kind == LocalInfo::Kind::Pointer) {
        return true;
      }
      if (it->second.kind == LocalInfo::Kind::Reference) {
        // Scalar references lower as handles but expression evaluation
        // implicitly loads their referenced value.
        if (isScalarReferenceValueOperand(candidate, localsRef)) {
          return false;
        }
        return true;
      }
      return false;
    }
    if (candidate.kind() == Expr::Kind::Call && isSimpleCallName(candidate, "location")) {
      return true;
    }
    if (candidate.kind() == Expr::Kind::Call) {
      std::string memoryBuiltinName;
      if (getBuiltinMemoryName(candidate, memoryBuiltinName)) {
        if (memoryBuiltinName == "alloc" && candidate.templateArgs().size() == 1) {
          return true;
        }
        if (memoryBuiltinName == "realloc" && candidate.args().size() == 2) {
          return isPointerOperand(candidate.args().front(), localsRef);
        }
        if (memoryBuiltinName == "at" && candidate.args().size() == 3) {
          return isPointerOperand(candidate.args().front(), localsRef);
        }
        if (memoryBuiltinName == "at_unsafe" && candidate.args().size() == 2) {
          return isPointerOperand(candidate.args().front(), localsRef);
        }
      }
      std::string opName;
      if (getBuiltinOperatorName(candidate, opName) && (opName == "plus" || opName == "minus") &&
          candidate.args().size() == 2) {
        return isPointerOperand(candidate.args()[0], localsRef) &&
               !isPointerOperand(candidate.args()[1], localsRef);
      }
    }
    return false;
  };
  auto emitPointerOperand = [&](const Expr &candidate, const LocalMap &localsRef) -> bool {
    if (candidate.kind() == Expr::Kind::Name) {
      auto it = localsRef.find(candidate.name());
      if (it != localsRef.end() &&
          (it->second.kind == LocalInfo::Kind::Pointer ||
           it->second.kind == LocalInfo::Kind::Reference)) {
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
        return true;
      }
    }
    return emitExpr(candidate, localsRef);
  };
  bool leftPointer = false;
  bool rightPointer = false;
  if (builtin == "plus" || builtin == "minus") {
    leftPointer = isPointerOperand(expr.args()[0], localsIn);
    rightPointer = isPointerOperand(expr.args()[1], localsIn);
    if (rightPointer && isScalarReferenceValueOperand(expr.args()[1], localsIn)) {
      rightPointer = false;
    }
    if (leftPointer && rightPointer) {
      error = "pointer arithmetic does not support pointer + pointer";
      return OperatorArithmeticEmitResult::Error;
    }
    if (rightPointer) {
      error = "pointer arithmetic requires pointer on the left";
      return OperatorArithmeticEmitResult::Error;
    }
    if (leftPointer || rightPointer) {
      const Expr &offsetExpr = leftPointer ? expr.args()[1] : expr.args()[0];
      LocalInfo::ValueKind offsetKind = inferExprKind(offsetExpr, localsIn);
      if (offsetKind != LocalInfo::ValueKind::Int32 && offsetKind != LocalInfo::ValueKind::Int64 &&
          (offsetKind != LocalInfo::ValueKind::UInt64 && offsetKind != LocalInfo::ValueKind::UInt8)) {
        error = "pointer arithmetic requires an integer offset";
        return OperatorArithmeticEmitResult::Error;
      }
    }
  }
  if ((leftPointer || rightPointer) ? !emitPointerOperand(expr.args()[0], localsIn)
                                    : !emitExpr(expr.args()[0], localsIn)) {
    if (error.empty()) {
      error = "left operand failed to lower for " + builtin + ": " + expr.args()[0].name();
    }
    return OperatorArithmeticEmitResult::Error;
  }
  if (!emitExpr(expr.args()[1], localsIn)) {
    if (error.empty()) {
      error = "right operand failed to lower for " + builtin + ": " + expr.args()[1].name();
    }
    return OperatorArithmeticEmitResult::Error;
  }
  LocalInfo::ValueKind numericKind = combineNumericKinds(inferExprKind(expr.args()[0], localsIn),
                                                         inferExprKind(expr.args()[1], localsIn));
  if (numericKind == LocalInfo::ValueKind::Unknown && !(leftPointer || rightPointer)) {
    error = "unsupported operand types for " + builtin;
    return OperatorArithmeticEmitResult::Error;
  }
  IrOpcode op = IrOpcode::AddI32;
  if (builtin == "plus") {
    if (leftPointer || rightPointer) {
      op = IrOpcode::AddI64;
    } else if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::AddF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::AddF32;
    } else if (numericKind == LocalInfo::ValueKind::Int64 || (numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8)) {
      op = IrOpcode::AddI64;
    } else {
      op = IrOpcode::AddI32;
    }
  } else if (builtin == "minus") {
    if (leftPointer || rightPointer) {
      op = IrOpcode::SubI64;
    } else if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::SubF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::SubF32;
    } else if (numericKind == LocalInfo::ValueKind::Int64 || (numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8)) {
      op = IrOpcode::SubI64;
    } else {
      op = IrOpcode::SubI32;
    }
  } else if (builtin == "multiply") {
    if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::MulF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::MulF32;
    } else {
      op = (numericKind == LocalInfo::ValueKind::Int64 || (numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8))
               ? IrOpcode::MulI64
               : IrOpcode::MulI32;
    }
  } else if (builtin == "divide") {
    if ((numericKind == LocalInfo::ValueKind::UInt64 || numericKind == LocalInfo::ValueKind::UInt8)) {
      op = IrOpcode::DivU64;
    } else if (numericKind == LocalInfo::ValueKind::Float64) {
      op = IrOpcode::DivF64;
    } else if (numericKind == LocalInfo::ValueKind::Float32) {
      op = IrOpcode::DivF32;
    } else if (numericKind == LocalInfo::ValueKind::Int64) {
      op = IrOpcode::DivI64;
    } else {
      op = IrOpcode::DivI32;
    }
  }
  emitInstruction(op, 0);
  if (op == IrOpcode::AddI32 || op == IrOpcode::SubI32 || op == IrOpcode::MulI32 ||
      op == IrOpcode::DivI32) {
    // i32 wraps at 32 bits (see IrPureSemantics.h).
    emitInstruction(IrOpcode::SextI32, 0);
  }
  if (numericKind == LocalInfo::ValueKind::UInt8 && (builtin == "plus" || builtin == "minus" || builtin == "multiply")) {
    // u8 wraps at 8 bits: the 64-bit result is truncated back into range.
    emitInstruction(IrOpcode::ZextU8, 0);
  }
  return OperatorArithmeticEmitResult::Handled;
}

} // namespace primec::ir_lowerer
