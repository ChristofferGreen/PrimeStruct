#include "IrToOptCppShaderMslDirect.h"

#include "IrToOptCppShaderMslDirectAnalysis.h"
#include "primec/ir/IrOpcodeTable.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::optcpp {
namespace {

using namespace primec::optcpp::msldirect;

std::string formatFloatLiteral(float v) {
  if (v != v) {
    return "NAN";
  }
  if (v == std::numeric_limits<float>::infinity()) {
    return "INFINITY";
  }
  if (v == -std::numeric_limits<float>::infinity()) {
    return "-INFINITY";
  }
  std::ostringstream ss;
  ss << std::setprecision(9) << v;
  std::string s = ss.str();
  if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
      s.find('E') == std::string::npos) {
    s += ".0";
  }
  s += 'f';
  return s;
}

std::string mslFnName(size_t index) {
  return "ps_msl_fn_" + std::to_string(index);
}

std::string mslValName(SsaValueId id) {
  return "v" + std::to_string(id);
}

std::string mslLocalName(uint64_t index) {
  return "l" + std::to_string(index);
}

std::string mslLocalByteRegName(uint64_t slot, uint32_t wordIdx) {
  return "lb_" + std::to_string(slot) + "_" + std::to_string(wordIdx);
}

std::string xyzw(uint32_t idx) {
  switch (idx) {
  case 0:
    return "x";
  case 1:
    return "y";
  case 2:
    return "z";
  default:
    return "w";
  }
}


std::string castExpr(const std::string &expr, MslRegType from, MslRegType to) {
  if (from == to || to == MslRegType::Void) {
    return expr;
  }
  if (to == MslRegType::Bool) {
    return "(" + expr + " != " + mslZeroLiteral(from) + ")";
  }
  if (from == MslRegType::Float) {
    switch (to) {
    case MslRegType::Int:
      return "as_type<int>(" + expr + ")";
    case MslRegType::Uint:
      return "as_type<uint>(" + expr + ")";
    case MslRegType::Long:
      return "long(as_type<uint>(" + expr + "))";
    case MslRegType::Ulong:
      return "ulong(as_type<uint>(" + expr + "))";
    default:
      return expr;
    }
  }
  if (to == MslRegType::Float) {
    if (from == MslRegType::Uint) {
      return "as_type<float>(" + expr + ")";
    }
    return "as_type<float>(uint(" + expr + "))";
  }
  return std::string(mslTypeName(to)) + "(" + expr + ")";
}

std::string toUintBitsExpr(const std::string &expr, MslRegType from) {
  if (from == MslRegType::Uint) {
    return expr;
  }
  if (from == MslRegType::Float) {
    return "as_type<uint>(" + expr + ")";
  }
  return "uint(" + expr + ")";
}

std::string fromUintBitsExpr(const std::string &expr, MslRegType to) {
  if (to == MslRegType::Uint) {
    return expr;
  }
  if (to == MslRegType::Float) {
    return "as_type<float>(" + expr + ")";
  }
  return std::string(mslTypeName(to)) + "(" + expr + ")";
}


std::string readPtrExpr(const IrShaderInfo &info,
                        const PtrOrigin &origin,
                        uint32_t wordDelta,
                        IrForeignValueKind kind,
                        const EntryAnalysis &analysis) {
  const uint32_t wordIdx = static_cast<uint32_t>(origin.byteOffset / 4) + wordDelta;
  const MslRegType dstType = regTypeOfWordKind(kind);
  switch (origin.kind) {
  case PtrBaseKind::VertexInput: {
    const std::string raw = "rawVertices[baseVert + " + std::to_string(wordIdx) + "u]";
    return fromUintBitsExpr(raw, dstType);
  }
  case PtrBaseKind::UniformInput: {
    const std::string raw = "rawUniforms[" + std::to_string(wordIdx) + "u]";
    return fromUintBitsExpr(raw, dstType);
  }
  case PtrBaseKind::VaryingInput: {
    const std::string fld =
        wordIdx < 4 ? ("in.ps_position." + xyzw(wordIdx)) : ("in.v" + std::to_string(wordIdx));
    return dstType == MslRegType::Float ? fld : castExpr(fld, MslRegType::Float, dstType);
  }
  case PtrBaseKind::ReturnOutput: {
    const std::string fld =
        info.stage == IrShaderStage::Vertex
            ? (wordIdx < 4 ? ("o.ps_position." + xyzw(wordIdx)) : ("o.v" + std::to_string(wordIdx)))
            : ("outColor." + xyzw(wordIdx));
    return dstType == MslRegType::Float ? fld : castExpr(fld, MslRegType::Float, dstType);
  }
  case PtrBaseKind::LocalBytes: {
    const PromotedByteKey key{origin.localSlot, wordIdx};
    const auto it = analysis.promotedRegs.find(key);
    const MslRegType regType = it != analysis.promotedRegs.end() ? it->second : MslRegType::Float;
    const std::string reg = mslLocalByteRegName(origin.localSlot, wordIdx);
    if (regType == dstType) {
      return reg;
    }
    return fromUintBitsExpr(toUintBitsExpr(reg, regType), dstType);
  }
  default:
    return "0.0f";
  }
}

void emitStorePtr(std::ostringstream &out,
                  const std::string &indent,
                  const IrShaderInfo &info,
                  const PtrOrigin &origin,
                  uint32_t wordDelta,
                  const std::string &valExpr,
                  MslRegType valType,
                  const EntryAnalysis &analysis) {
  const uint32_t wordIdx = static_cast<uint32_t>(origin.byteOffset / 4) + wordDelta;
  if (origin.kind == PtrBaseKind::ReturnOutput) {
    const std::string fld =
        info.stage == IrShaderStage::Vertex
            ? (wordIdx < 4 ? ("o.ps_position." + xyzw(wordIdx)) : ("o.v" + std::to_string(wordIdx)))
            : ("outColor." + xyzw(wordIdx));
    out << indent << fld << " = "
        << (valType == MslRegType::Float ? valExpr : castExpr(valExpr, valType, MslRegType::Float))
        << ";\n";
    return;
  }
  if (origin.kind == PtrBaseKind::LocalBytes) {
    const PromotedByteKey key{origin.localSlot, wordIdx};
    const auto it = analysis.promotedRegs.find(key);
    const MslRegType regType = it != analysis.promotedRegs.end() ? it->second : MslRegType::Float;
    const std::string reg = mslLocalByteRegName(origin.localSlot, wordIdx);
    const std::string rhs =
        regType == valType ? valExpr : fromUintBitsExpr(toUintBitsExpr(valExpr, valType), regType);
    out << indent << reg << " = " << rhs << ";\n";
  }
}

void emitScalarInst(std::ostringstream &out,
                    const std::string &indent,
                    const SsaModule &module,
                    const SsaFunction &fn,
                    const SsaInstruction &inst,
                    bool isEntry,
                    const EntryAnalysis *entryAnalysis) {
  auto vtype = [&](SsaValueId id) -> MslRegType {
    return id < fn.values.size() ? toMslRegType(fn.values[id].type) : MslRegType::Void;
  };
  auto arg = [&](size_t k) -> std::string {
    return k < inst.operands.size() ? mslValName(inst.operands[k]) : "0";
  };
  auto argType = [&](size_t k) -> MslRegType {
    return k < inst.operands.size() ? vtype(inst.operands[k]) : MslRegType::Int;
  };
  const SsaValueId dstId = inst.result;
  const MslRegType dstType = dstId != SsaNoValue ? vtype(dstId) : MslRegType::Void;
  const std::string dst = dstId != SsaNoValue ? mslValName(dstId) : std::string{};
  auto emitAssign = [&](const std::string &expr, MslRegType exprType) {
    if (!dst.empty() && dstType != MslRegType::Void) {
      out << indent << dst << " = " << castExpr(expr, exprType, dstType) << ";\n";
    } else {
      out << indent << "(void)(" << expr << ");\n";
    }
  };
  auto asType = [&](size_t k, MslRegType t) -> std::string {
    return castExpr(arg(k), argType(k), t);
  };

  if (inst.kind == SsaInstructionKind::Cast) {
    emitAssign(arg(0), argType(0));
    return;
  }
  if (inst.kind != SsaInstructionKind::Op) {
    return;
  }

  switch (inst.op) {
  case IrOpcode::PushI32:
    emitAssign(std::to_string(static_cast<int32_t>(inst.imm)), MslRegType::Int);
    return;
  case IrOpcode::PushI64:
    emitAssign(std::to_string(static_cast<int64_t>(inst.imm)) + "l", MslRegType::Long);
    return;
  case IrOpcode::PushF32:
    emitAssign(formatFloatLiteral(std::bit_cast<float>(static_cast<uint32_t>(inst.imm))),
               MslRegType::Float);
    return;
  case IrOpcode::PushF64:
    emitAssign(formatFloatLiteral(static_cast<float>(std::bit_cast<double>(inst.imm))),
               MslRegType::Float);
    return;
  case IrOpcode::LoadLocal: {
    MslRegType ltype = dstType;
    if (isEntry && entryAnalysis) {
      auto it = entryAnalysis->scalarLocalTypes.find(inst.imm);
      if (it != entryAnalysis->scalarLocalTypes.end()) {
        ltype = it->second;
      }
    }
    emitAssign(mslLocalName(inst.imm), ltype);
    return;
  }
  case IrOpcode::StoreLocal: {
    MslRegType ltype = argType(0);
    if (isEntry && entryAnalysis) {
      auto it = entryAnalysis->scalarLocalTypes.find(inst.imm);
      if (it != entryAnalysis->scalarLocalTypes.end()) {
        ltype = it->second;
      }
    }
    out << indent << mslLocalName(inst.imm) << " = " << castExpr(arg(0), argType(0), ltype)
        << ";\n";
    return;
  }
  case IrOpcode::AddI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " + " + asType(1, MslRegType::Int) + ")",
               MslRegType::Int);
    return;
  case IrOpcode::SubI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " - " + asType(1, MslRegType::Int) + ")",
               MslRegType::Int);
    return;
  case IrOpcode::MulI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " * " + asType(1, MslRegType::Int) + ")",
               MslRegType::Int);
    return;
  case IrOpcode::DivI32:
    emitAssign("ps_div_i32(" + asType(0, MslRegType::Int) + ", " + asType(1, MslRegType::Int) +
                   ")",
               MslRegType::Int);
    return;
  case IrOpcode::NegI32:
    emitAssign("(-" + asType(0, MslRegType::Int) + ")", MslRegType::Int);
    return;
  case IrOpcode::AndI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " & " + asType(1, MslRegType::Int) + ")",
               MslRegType::Int);
    return;
  case IrOpcode::OrI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " | " + asType(1, MslRegType::Int) + ")",
               MslRegType::Int);
    return;
  case IrOpcode::XorI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " ^ " + asType(1, MslRegType::Int) + ")",
               MslRegType::Int);
    return;
  case IrOpcode::ShlI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " << (uint(" + asType(1, MslRegType::Int) +
                   ") & 31u))",
               MslRegType::Int);
    return;
  case IrOpcode::ShrI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " >> (uint(" + asType(1, MslRegType::Int) +
                   ") & 31u))",
               MslRegType::Int);
    return;
  case IrOpcode::AddI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " + " + asType(1, MslRegType::Long) + ")",
               MslRegType::Long);
    return;
  case IrOpcode::SubI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " - " + asType(1, MslRegType::Long) + ")",
               MslRegType::Long);
    return;
  case IrOpcode::MulI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " * " + asType(1, MslRegType::Long) + ")",
               MslRegType::Long);
    return;
  case IrOpcode::DivI64:
    emitAssign("ps_div_i64(" + asType(0, MslRegType::Long) + ", " + asType(1, MslRegType::Long) +
                   ")",
               MslRegType::Long);
    return;
  case IrOpcode::DivU64:
    emitAssign("ps_div_u64(" + asType(0, MslRegType::Ulong) + ", " +
                   asType(1, MslRegType::Ulong) + ")",
               MslRegType::Ulong);
    return;
  case IrOpcode::NegI64:
    emitAssign("(-" + asType(0, MslRegType::Long) + ")", MslRegType::Long);
    return;
  case IrOpcode::SextI32:
    emitAssign("long(" + asType(0, MslRegType::Int) + ")", MslRegType::Long);
    return;
  case IrOpcode::ZextU8:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " & 0xFFul)", MslRegType::Ulong);
    return;
  case IrOpcode::AndI64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " & " + asType(1, MslRegType::Ulong) + ")",
               MslRegType::Ulong);
    return;
  case IrOpcode::OrI64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " | " + asType(1, MslRegType::Ulong) + ")",
               MslRegType::Ulong);
    return;
  case IrOpcode::XorI64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " ^ " + asType(1, MslRegType::Ulong) + ")",
               MslRegType::Ulong);
    return;
  case IrOpcode::ShlI64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " << (" + asType(1, MslRegType::Ulong) +
                   " & 63ul))",
               MslRegType::Ulong);
    return;
  case IrOpcode::ShrI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " >> (" + asType(1, MslRegType::Ulong) +
                   " & 63ul))",
               MslRegType::Long);
    return;
  case IrOpcode::ShrU64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " >> (" + asType(1, MslRegType::Ulong) +
                   " & 63ul))",
               MslRegType::Ulong);
    return;
  case IrOpcode::AddF32:
  case IrOpcode::AddF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " + " + asType(1, MslRegType::Float) + ")",
               MslRegType::Float);
    return;
  case IrOpcode::SubF32:
  case IrOpcode::SubF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " - " + asType(1, MslRegType::Float) + ")",
               MslRegType::Float);
    return;
  case IrOpcode::MulF32:
  case IrOpcode::MulF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " * " + asType(1, MslRegType::Float) + ")",
               MslRegType::Float);
    return;
  case IrOpcode::DivF32:
  case IrOpcode::DivF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " / " + asType(1, MslRegType::Float) + ")",
               MslRegType::Float);
    return;
  case IrOpcode::NegF32:
  case IrOpcode::NegF64:
    emitAssign("(-" + asType(0, MslRegType::Float) + ")", MslRegType::Float);
    return;
  case IrOpcode::FmaF32:
  case IrOpcode::FmaF64:
    emitAssign("fma(" + asType(0, MslRegType::Float) + ", " + asType(1, MslRegType::Float) + ", " +
                   asType(2, MslRegType::Float) + ")",
               MslRegType::Float);
    return;
  case IrOpcode::CmpEqI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " == " + asType(1, MslRegType::Int) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpNeI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " != " + asType(1, MslRegType::Int) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLtI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " < " + asType(1, MslRegType::Int) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLeI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " <= " + asType(1, MslRegType::Int) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGtI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " > " + asType(1, MslRegType::Int) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGeI32:
    emitAssign("(" + asType(0, MslRegType::Int) + " >= " + asType(1, MslRegType::Int) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpEqI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " == " + asType(1, MslRegType::Long) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpNeI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " != " + asType(1, MslRegType::Long) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLtI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " < " + asType(1, MslRegType::Long) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLeI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " <= " + asType(1, MslRegType::Long) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGtI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " > " + asType(1, MslRegType::Long) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGeI64:
    emitAssign("(" + asType(0, MslRegType::Long) + " >= " + asType(1, MslRegType::Long) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLtU64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " < " + asType(1, MslRegType::Ulong) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLeU64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " <= " + asType(1, MslRegType::Ulong) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGtU64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " > " + asType(1, MslRegType::Ulong) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGeU64:
    emitAssign("(" + asType(0, MslRegType::Ulong) + " >= " + asType(1, MslRegType::Ulong) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpEqF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " == " + asType(1, MslRegType::Float) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpNeF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " != " + asType(1, MslRegType::Float) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLtF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " < " + asType(1, MslRegType::Float) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpLeF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " <= " + asType(1, MslRegType::Float) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGtF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " > " + asType(1, MslRegType::Float) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpGeF64:
    emitAssign("(" + asType(0, MslRegType::Float) + " >= " + asType(1, MslRegType::Float) + ")",
               MslRegType::Bool);
    return;
  case IrOpcode::ConvertI32ToF32:
  case IrOpcode::ConvertI32ToF64:
    emitAssign("float(" + asType(0, MslRegType::Int) + ")", MslRegType::Float);
    return;
  case IrOpcode::ConvertI64ToF32:
  case IrOpcode::ConvertI64ToF64:
    emitAssign("float(" + asType(0, MslRegType::Long) + ")", MslRegType::Float);
    return;
  case IrOpcode::ConvertU64ToF32:
  case IrOpcode::ConvertU64ToF64:
    emitAssign("float(" + asType(0, MslRegType::Ulong) + ")", MslRegType::Float);
    return;
  case IrOpcode::ConvertF32ToI32:
  case IrOpcode::ConvertF64ToI32:
    emitAssign("ps_f32_to_i32(" + asType(0, MslRegType::Float) + ")", MslRegType::Int);
    return;
  case IrOpcode::ConvertF32ToI64:
  case IrOpcode::ConvertF64ToI64:
    emitAssign("long(ps_f32_to_i32(" + asType(0, MslRegType::Float) + "))", MslRegType::Long);
    return;
  case IrOpcode::ConvertF32ToU64:
  case IrOpcode::ConvertF64ToU64:
    emitAssign("ps_f32_to_u64(" + asType(0, MslRegType::Float) + ")", MslRegType::Ulong);
    return;
  case IrOpcode::ConvertF32ToF64:
  case IrOpcode::ConvertF64ToF32:
    emitAssign(asType(0, MslRegType::Float), MslRegType::Float);
    return;
  case IrOpcode::Call:
  case IrOpcode::CallVoid: {
    const size_t calleeIdx = static_cast<size_t>(inst.imm);
    const SsaFunction &callee = module.functions[calleeIdx];
    std::ostringstream call;
    call << mslFnName(calleeIdx) << "(";
    for (size_t k = 0; k < inst.operands.size(); ++k) {
      if (k > 0) {
        call << ", ";
      }
      const MslRegType ptype =
          k < callee.parameterTypes.size() ? toMslRegType(callee.parameterTypes[k]) : argType(k);
      call << asType(k, ptype);
    }
    call << ")";
    if (inst.op == IrOpcode::Call && !dst.empty() && dstType != MslRegType::Void &&
        callee.returnType != SsaType::Void) {
      emitAssign(call.str(), toMslRegType(callee.returnType));
    } else {
      out << indent << call.str() << ";\n";
    }
    return;
  }
  case IrOpcode::Dup:
  case IrOpcode::Pop:
    if (!dst.empty() && !inst.operands.empty()) {
      emitAssign(arg(0), argType(0));
    }
    return;
  case IrOpcode::ReturnVoid:
    out << indent << "return;\n";
    return;
  case IrOpcode::ReturnI32:
  case IrOpcode::ReturnI64:
  case IrOpcode::ReturnF32:
  case IrOpcode::ReturnF64: {
    const MslRegType rtype = toMslRegType(fn.returnType);
    out << indent << "return " << castExpr(arg(0), argType(0), rtype) << ";\n";
    return;
  }
  default:
    return;
  }
}

void emitPhiAssignmentsDirect(std::ostringstream &out,
                              const std::string &indent,
                              const SsaFunction &fn,
                              const SsaBranchTarget &targetBranch,
                              const EntryAnalysis *entryAnalysis) {
  if (targetBranch.block >= fn.blocks.size() || targetBranch.args.empty()) {
    return;
  }
  const SsaBlock &target = fn.blocks[targetBranch.block];
  const size_t n = std::min(targetBranch.args.size(), target.params.size());
  for (size_t i = 0; i < n; ++i) {
    const SsaValueId param = target.params[i];
    if (entryAnalysis && entryAnalysis->ptrs[param].kind != PtrBaseKind::Unknown) {
      continue;
    }
    if (toMslRegType(fn.values[param].type) == MslRegType::Void) {
      continue;
    }
    out << indent << mslValName(param) << "_tmp = "
        << castExpr(mslValName(targetBranch.args[i]), toMslRegType(fn.values[targetBranch.args[i]].type),
                    toMslRegType(fn.values[param].type))
        << ";\n";
  }
  for (size_t i = 0; i < n; ++i) {
    const SsaValueId param = target.params[i];
    if (entryAnalysis && entryAnalysis->ptrs[param].kind != PtrBaseKind::Unknown) {
      continue;
    }
    if (toMslRegType(fn.values[param].type) == MslRegType::Void) {
      continue;
    }
    out << indent << mslValName(param) << " = " << mslValName(param) << "_tmp;\n";
  }
}

void emitDirectHelperSignature(std::ostringstream &out, const SsaFunction &fn, size_t idx) {
  out << "static " << mslTypeName(toMslRegType(fn.returnType)) << " " << mslFnName(idx) << "(";
  for (size_t p = 0; p < fn.parameterTypes.size(); ++p) {
    if (p > 0) {
      out << ", ";
    }
    out << mslTypeName(toMslRegType(fn.parameterTypes[p])) << " a" << p;
  }
  out << ")";
}

void emitDirectHelperBody(std::ostringstream &out,
                          const SsaModule &module,
                          size_t idx) {
  const SsaFunction &fn = module.functions[idx];
  emitDirectHelperSignature(out, fn, idx);
  out << " {\n";

  std::unordered_map<uint64_t, MslRegType> localTypes;
  for (const SsaBlock &block : fn.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (inst.op == IrOpcode::StoreLocal && !inst.operands.empty()) {
        localTypes[inst.imm] = toMslRegType(fn.values[inst.operands[0]].type);
      } else if (inst.op == IrOpcode::LoadLocal && inst.result != SsaNoValue &&
                 !localTypes.count(inst.imm)) {
        localTypes[inst.imm] = toMslRegType(fn.values[inst.result].type);
      }
    }
  }
  for (const auto &[slot, t] : localTypes) {
    out << "  " << mslTypeName(t) << " " << mslLocalName(slot) << " = " << mslZeroLiteral(t)
        << ";\n";
  }
  for (SsaValueId v = 0; v < static_cast<SsaValueId>(fn.values.size()); ++v) {
    const MslRegType t = toMslRegType(fn.values[v].type);
    if (t == MslRegType::Void) {
      continue;
    }
    out << "  " << mslTypeName(t) << " " << mslValName(v) << " = " << mslZeroLiteral(t) << ";\n";
  }
  if (!fn.blocks.empty()) {
    const SsaBlock &entry = fn.blocks[0];
    const size_t n = std::min(entry.params.size(), fn.parameterTypes.size());
    for (size_t p = 0; p < n; ++p) {
      out << "  " << mslValName(entry.params[p]) << " = a" << p << ";\n";
    }
  }

  const bool multiBlock = fn.blocks.size() > 1;
  if (multiBlock) {
    for (const SsaBlock &block : fn.blocks) {
      for (const SsaValueId param : block.params) {
        const MslRegType t = toMslRegType(fn.values[param].type);
        if (t != MslRegType::Void) {
          out << "  " << mslTypeName(t) << " " << mslValName(param) << "_tmp = "
              << mslZeroLiteral(t) << ";\n";
        }
      }
    }
    out << "  uint __bb = 0u;\n  while (true) {\n    switch (__bb) {\n";
  }

  const std::string indent = multiBlock ? "      " : "  ";
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    if (multiBlock) {
      out << "    case " << b << "u: {\n";
    }
    for (const SsaInstruction &inst : block.instructions) {
      emitScalarInst(out, indent, module, fn, inst, false, nullptr);
    }
    const SsaTerminator &term = block.terminator;
    switch (term.kind) {
    case SsaTerminatorKind::Br:
      emitPhiAssignmentsDirect(out, indent, fn, term.onTrue, nullptr);
      out << indent << "__bb = " << term.onTrue.block << "u;\n" << indent << "break;\n";
      break;
    case SsaTerminatorKind::CondBr: {
      const MslRegType condType = toMslRegType(fn.values[term.value].type);
      out << indent << "if (" << castExpr(mslValName(term.value), condType, MslRegType::Bool)
          << ") {\n";
      emitPhiAssignmentsDirect(out, indent + "  ", fn, term.onTrue, nullptr);
      out << indent << "  __bb = " << term.onTrue.block << "u;\n"
          << indent << "} else {\n";
      emitPhiAssignmentsDirect(out, indent + "  ", fn, term.onFalse, nullptr);
      out << indent << "  __bb = " << term.onFalse.block << "u;\n"
          << indent << "}\n"
          << indent << "break;\n";
      break;
    }
    case SsaTerminatorKind::Ret:
      if (fn.returnType != SsaType::Void && term.value != SsaNoValue) {
        out << indent << "return "
            << castExpr(mslValName(term.value), toMslRegType(fn.values[term.value].type),
                        toMslRegType(fn.returnType))
            << ";\n";
      } else {
        out << indent << "return;\n";
      }
      break;
    default:
      if (fn.returnType != SsaType::Void) {
        out << indent << "return " << mslZeroLiteral(toMslRegType(fn.returnType)) << ";\n";
      } else {
        out << indent << "return;\n";
      }
      break;
    }
    if (multiBlock) {
      out << "    }\n";
    }
  }
  if (multiBlock) {
    out << "    default:\n      return "
        << (fn.returnType != SsaType::Void ? mslZeroLiteral(toMslRegType(fn.returnType)) : "")
        << ";\n    }\n  }\n";
  }
  out << "}\n\n";
}

void emitDirectEntryBody(std::ostringstream &out,
                         const SsaModule &module,
                         size_t fnIndex,
                         EntryAnalysis &analysis) {
  const SsaFunction &fn = module.functions[fnIndex];
  const IrShaderInfo &info = fn.shaderInfo;

  // Declare promoted local byte fields as plain Metal scalar registers.
  for (const PromotedByteKey &key : analysis.promotedOrder) {
    const MslRegType t = analysis.promotedRegs.at(key);
    out << "  " << mslTypeName(t) << " " << mslLocalByteRegName(key.slot, key.wordIdx) << " = "
        << mslZeroLiteral(t) << ";\n";
  }
  // Declare non-pointer scalar locals.
  for (const uint64_t slot : analysis.scalarLocals) {
    const auto it = analysis.scalarLocalTypes.find(slot);
    const MslRegType t = it != analysis.scalarLocalTypes.end() ? it->second : MslRegType::Float;
    out << "  " << mslTypeName(t) << " " << mslLocalName(slot) << " = " << mslZeroLiteral(t)
        << ";\n";
  }
  // Declare non-pointer SSA registers.
  for (SsaValueId v = 0; v < static_cast<SsaValueId>(fn.values.size()); ++v) {
    if (analysis.ptrs[v].kind != PtrBaseKind::Unknown) {
      continue;
    }
    const MslRegType t = toMslRegType(fn.values[v].type);
    if (t == MslRegType::Void) {
      continue;
    }
    out << "  " << mslTypeName(t) << " " << mslValName(v) << " = " << mslZeroLiteral(t) << ";\n";
  }

  const bool multiBlock = fn.blocks.size() > 1;
  if (multiBlock) {
    for (const SsaBlock &block : fn.blocks) {
      for (const SsaValueId param : block.params) {
        if (analysis.ptrs[param].kind != PtrBaseKind::Unknown) {
          continue;
        }
        const MslRegType t = toMslRegType(fn.values[param].type);
        if (t != MslRegType::Void) {
          out << "  " << mslTypeName(t) << " " << mslValName(param) << "_tmp = "
              << mslZeroLiteral(t) << ";\n";
        }
      }
    }
    out << "  uint __bb = 0u;\n  while (true) {\n    switch (__bb) {\n";
  }

  const std::string indent = multiBlock ? "      " : "  ";
  const std::string retStmt = info.stage == IrShaderStage::Vertex ? "return o;" : "return outColor;";
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    if (multiBlock) {
      out << "    case " << b << "u: {\n";
    }
    for (const SsaInstruction &inst : block.instructions) {
      const SsaValueId dst = inst.result;
      if (inst.kind == SsaInstructionKind::Op &&
          (inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
          module.functions[static_cast<size_t>(inst.imm)].name == kTextureSamplePath) {
        const PtrOrigin &uv = analysis.ptrs[inst.operands[1]];
        const PtrOrigin &outP = analysis.ptrs[inst.operands[2]];
        const std::string uExpr = readPtrExpr(info, uv, 0, IrForeignValueKind::F32, analysis);
        const std::string vExpr = readPtrExpr(info, uv, 1, IrForeignValueKind::F32, analysis);
        const std::string cVar = "__tex_c" + std::to_string(analysis.texSampleCounter++);
        out << indent << "float4 " << cVar << " = ps_tex0.sample(ps_samp0, float2(" << uExpr << ", "
            << vExpr << "));\n";
        emitStorePtr(out, indent, info, outP, 0, cVar + ".x", MslRegType::Float, analysis);
        emitStorePtr(out, indent, info, outP, 1, cVar + ".y", MslRegType::Float, analysis);
        emitStorePtr(out, indent, info, outP, 2, cVar + ".z", MslRegType::Float, analysis);
        emitStorePtr(out, indent, info, outP, 3, cVar + ".w", MslRegType::Float, analysis);
        continue;
      }
      if (dst != SsaNoValue && analysis.ptrs[dst].kind != PtrBaseKind::Unknown) {
        // Pointer arithmetic / origin definition is resolved statically.
        continue;
      }
      if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreLocal &&
          analysis.localPtrs.count(inst.imm)) {
        continue;
      }
      if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::LoadWidth) {
        const auto kind = static_cast<IrForeignValueKind>(inst.imm);
        const PtrOrigin &p = analysis.ptrs[inst.operands[0]];
        const MslRegType dstType = toMslRegType(fn.values[dst].type);
        if (kind == IrForeignValueKind::U64 || kind == IrForeignValueKind::I64) {
          const std::string lo = readPtrExpr(info, p, 0, IrForeignValueKind::U32, analysis);
          const std::string hi = readPtrExpr(info, p, 1, IrForeignValueKind::U32, analysis);
          const std::string packed = "(ulong(" + lo + ") | (ulong(" + hi + ") << 32ul))";
          out << indent << mslValName(dst) << " = "
              << castExpr(packed, MslRegType::Ulong, dstType) << ";\n";
        } else {
          const std::string expr = readPtrExpr(info, p, 0, kind, analysis);
          out << indent << mslValName(dst) << " = "
              << castExpr(expr, regTypeOfWordKind(kind), dstType) << ";\n";
        }
        continue;
      }
      if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreWidth) {
        const auto kind = static_cast<IrForeignValueKind>(inst.imm);
        const PtrOrigin &p = analysis.ptrs[inst.operands[0]];
        const SsaValueId valId = inst.operands[1];
        const MslRegType valType = toMslRegType(fn.values[valId].type);
        if (kind == IrForeignValueKind::U64 || kind == IrForeignValueKind::I64) {
          const std::string asU64 = castExpr(mslValName(valId), valType, MslRegType::Ulong);
          emitStorePtr(out, indent, info, p, 0, "uint(" + asU64 + " & 0xFFFFFFFFul)",
                       MslRegType::Uint, analysis);
          emitStorePtr(out, indent, info, p, 1, "uint(" + asU64 + " >> 32ul)",
                       MslRegType::Uint, analysis);
        } else {
          emitStorePtr(out, indent, info, p, 0, mslValName(valId), valType, analysis);
        }
        if (dst != SsaNoValue) {
          out << indent << mslValName(dst) << " = "
              << castExpr(mslValName(valId), valType, toMslRegType(fn.values[dst].type)) << ";\n";
        }
        continue;
      }
      if (inst.kind == SsaInstructionKind::Op &&
          (inst.op == IrOpcode::ReturnVoid || inst.op == IrOpcode::ReturnI32 ||
           inst.op == IrOpcode::ReturnI64 || inst.op == IrOpcode::ReturnF32 ||
           inst.op == IrOpcode::ReturnF64)) {
        out << indent << retStmt << "\n";
        continue;
      }
      emitScalarInst(out, indent, module, fn, inst, true, &analysis);
    }
    const SsaTerminator &term = block.terminator;
    switch (term.kind) {
    case SsaTerminatorKind::Br:
      emitPhiAssignmentsDirect(out, indent, fn, term.onTrue, &analysis);
      out << indent << "__bb = " << term.onTrue.block << "u;\n" << indent << "break;\n";
      break;
    case SsaTerminatorKind::CondBr: {
      const MslRegType condType = toMslRegType(fn.values[term.value].type);
      out << indent << "if (" << castExpr(mslValName(term.value), condType, MslRegType::Bool)
          << ") {\n";
      emitPhiAssignmentsDirect(out, indent + "  ", fn, term.onTrue, &analysis);
      out << indent << "  __bb = " << term.onTrue.block << "u;\n"
          << indent << "} else {\n";
      emitPhiAssignmentsDirect(out, indent + "  ", fn, term.onFalse, &analysis);
      out << indent << "  __bb = " << term.onFalse.block << "u;\n"
          << indent << "}\n"
          << indent << "break;\n";
      break;
    }
    default:
      out << indent << retStmt << "\n";
      break;
    }
    if (multiBlock) {
      out << "    }\n";
    }
  }
  if (multiBlock) {
    out << "    default:\n      " << retStmt << "\n    }\n  }\n";
  }
}

} // namespace

bool tryEmitDirectShaderMslSource(const SsaModule &module,
                                  size_t fnIndex,
                                  std::string &mslOut) {
  if (fnIndex >= module.functions.size()) {
    return false;
  }
  const SsaFunction &shaderFn = module.functions[fnIndex];
  const IrShaderInfo &info = shaderFn.shaderInfo;
  if (info.stage == IrShaderStage::None) {
    return false;
  }

  std::vector<size_t> order;
  collectReachableFunctions(module, fnIndex, order);
  std::unordered_set<size_t> eligibleHelpers;
  std::unordered_set<size_t> ineligibleHelpers;
  for (const size_t idx : order) {
    if (idx == fnIndex || module.functions[idx].name == kTextureSamplePath) {
      continue;
    }
    std::unordered_set<size_t> visiting;
    if (!isScalarHelperEligible(module, idx, visiting, eligibleHelpers, ineligibleHelpers)) {
      return false;
    }
  }

  EntryAnalysis analysis;
  if (!analyzeEntryFunction(module, fnIndex, eligibleHelpers, analysis)) {
    return false;
  }

  std::ostringstream out;
  out << "#include <metal_stdlib>\n"
      << "using namespace metal;\n\n";

  // Emit only minimal scalar math safety helpers.
  bool needsDivI32 = false;
  bool needsDivI64 = false;
  bool needsDivU64 = false;
  bool needsF32ToI32 = false;
  bool needsF32ToU64 = false;
  for (const size_t idx : order) {
    if (module.functions[idx].name == kTextureSamplePath) {
      continue;
    }
    for (const SsaBlock &b : module.functions[idx].blocks) {
      for (const SsaInstruction &inst : b.instructions) {
        if (inst.kind != SsaInstructionKind::Op) {
          continue;
        }
        switch (inst.op) {
        case IrOpcode::DivI32:
          needsDivI32 = true;
          break;
        case IrOpcode::DivI64:
          needsDivI64 = true;
          break;
        case IrOpcode::DivU64:
          needsDivU64 = true;
          break;
        case IrOpcode::ConvertF32ToI32:
        case IrOpcode::ConvertF64ToI32:
        case IrOpcode::ConvertF32ToI64:
        case IrOpcode::ConvertF64ToI64:
          needsF32ToI32 = true;
          break;
        case IrOpcode::ConvertF32ToU64:
        case IrOpcode::ConvertF64ToU64:
          needsF32ToU64 = true;
          break;
        default:
          break;
        }
      }
    }
  }
  if (needsDivI32) {
    out << "static inline int ps_div_i32(int a, int b) { return b == 0 ? 0 : (a / b); }\n";
  }
  if (needsDivI64) {
    out << "static inline long ps_div_i64(long a, long b) { return b == 0 ? 0l : (a / b); }\n";
  }
  if (needsDivU64) {
    out << "static inline ulong ps_div_u64(ulong a, ulong b) { return b == 0ul ? 0ul : (a / b); }\n";
  }
  if (needsF32ToI32) {
    out << "static inline int ps_f32_to_i32(float v) { return (v != v) ? 0 : int(clamp(v, "
           "-2147483648.0f, 2147483520.0f)); }\n";
  }
  if (needsF32ToU64) {
    out << "static inline ulong ps_f32_to_u64(float v) { return (v != v || v <= 0.0f) ? 0ul : "
           "ulong(v); }\n";
  }
  if (needsDivI32 || needsDivI64 || needsDivU64 || needsF32ToI32 || needsF32ToU64) {
    out << "\n";
  }

  // Forward declarations & definitions of scalar helper functions.
  for (const size_t idx : order) {
    if (idx == fnIndex || module.functions[idx].name == kTextureSamplePath) {
      continue;
    }
    emitDirectHelperSignature(out, module.functions[idx], idx);
    out << ";\n";
  }
  if (order.size() > 1) {
    out << "\n";
  }
  for (const size_t idx : order) {
    if (idx == fnIndex || module.functions[idx].name == kTextureSamplePath) {
      continue;
    }
    emitDirectHelperBody(out, module, idx);
  }

  // Varying struct for Metal stage IO.
  out << "struct VaryingMsl {\n"
      << "  float4 ps_position [[position]];\n";
  for (uint32_t k = 4; k < info.varyingFloats; ++k) {
    out << "  float v" << k << ";\n";
  }
  out << "};\n\n";

  if (info.stage == IrShaderStage::Vertex) {
    const uint32_t vertexWords = info.vertexBytes / 4u;
    out << "vertex VaryingMsl ps_vertex_main(\n"
        << "    uint vid [[vertex_id]],\n"
        << "    device const uint *rawVertices [[buffer(0)]],\n"
        << "    constant uint *rawUniforms [[buffer(1)]]) {\n"
        << "  uint baseVert = vid * " << vertexWords << "u;\n"
        << "  VaryingMsl o = {};\n";
    emitDirectEntryBody(out, module, fnIndex, analysis);
    out << "}\n";
  } else {
    out << "fragment float4 ps_fragment_main(\n"
        << "    VaryingMsl in [[stage_in]],\n"
        << "    constant uint *rawUniforms [[buffer(1)]],\n"
        << "    texture2d<float> ps_tex0 [[texture(0)]],\n"
        << "    sampler ps_samp0 [[sampler(0)]]) {\n"
        << "  float4 outColor = float4(0.0f);\n";
    emitDirectEntryBody(out, module, fnIndex, analysis);
    out << "}\n";
  }

  mslOut = out.str();
  return true;
}

} // namespace primec::optcpp
