#include "IrToOptCppShaderMsl.h"
#include "IrToOptCppShaderMslDirect.h"

#include "primec/ir/IrOpcodeTable.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::optcpp {
namespace {

constexpr const char *kTextureSamplePath = "/std/gfx/Texture/sample";
constexpr uint32_t kMslMemSlots = 128u;
constexpr uint32_t kMslByteArena = 2048u;

std::string mslFnName(size_t index) {
  return "ps_msl_fn_" + std::to_string(index);
}

std::string mslValName(SsaValueId id) {
  return "v" + std::to_string(id);
}

std::string mslLocalName(uint64_t index) {
  return "l" + std::to_string(index);
}

uint32_t countFunctionLocals(const SsaFunction &fn) {
  uint32_t maxLocal = 0;
  for (const SsaBlock &block : fn.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
          inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
        maxLocal = std::max<uint32_t>(maxLocal, static_cast<uint32_t>(inst.imm) + 1u);
      }
    }
  }
  return maxLocal;
}

bool usesMemArena(const SsaFunction &fn) {
  for (const SsaBlock &block : fn.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes ||
          inst.op == IrOpcode::LoadIndirect || inst.op == IrOpcode::StoreIndirect ||
          inst.op == IrOpcode::LoadWidth || inst.op == IrOpcode::StoreWidth ||
          inst.op == IrOpcode::LoadU8 || inst.op == IrOpcode::StoreU8) {
        return true;
      }
    }
  }
  return false;
}

void collectReachableFunctions(const SsaModule &module,
                               size_t entryIndex,
                               std::vector<size_t> &orderOut) {
  std::unordered_set<size_t> visited;
  std::vector<size_t> stack{entryIndex};
  while (!stack.empty()) {
    const size_t idx = stack.back();
    stack.pop_back();
    if (idx >= module.functions.size() || !visited.insert(idx).second) {
      continue;
    }
    orderOut.push_back(idx);
    const SsaFunction &fn = module.functions[idx];
    if (fn.name == kTextureSamplePath) {
      continue;
    }
    for (const SsaBlock &block : fn.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind == SsaInstructionKind::Op &&
            (inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
            inst.imm < module.functions.size()) {
          stack.push_back(static_cast<size_t>(inst.imm));
        }
      }
    }
  }
  std::reverse(orderOut.begin(), orderOut.end());
}

void emitMslPreamble(std::ostringstream &out, bool hasTexture) {
  out << "#include <metal_stdlib>\n"
      << "using namespace metal;\n\n"
      << "constant uint PsSlotBytes = 16u;\n"
      << "constant uint PsMslMemSlots = " << kMslMemSlots << "u;\n"
      << "constant uint PsMslByteArena = " << kMslByteArena << "u;\n"
      << "constant ulong PsMslByteTag = 0x10000000ul;\n\n"
      << "static inline float ps_f32(ulong raw) {\n"
      << "  return as_type<float>(uint(raw));\n"
      << "}\n"
      << "static inline ulong ps_slot_f32(float val) {\n"
      << "  return ulong(as_type<uint>(val));\n"
      << "}\n"
      << "static inline int ps_i32(ulong raw) {\n"
      << "  return int(uint(raw));\n"
      << "}\n"
      << "static inline ulong ps_slot_i32(int val) {\n"
      << "  return ulong(long(val));\n"
      << "}\n"
      << "static inline long ps_s64(ulong raw) {\n"
      << "  return long(raw);\n"
      << "}\n"
      << "static inline ulong ps_load(thread ulong *mem, ulong addr) {\n"
      << "  uint idx = uint(addr / PsSlotBytes);\n"
      << "  return idx < PsMslMemSlots ? mem[idx] : 0ul;\n"
      << "}\n"
      << "static inline void ps_store(thread ulong *mem, ulong addr, ulong val) {\n"
      << "  uint idx = uint(addr / PsSlotBytes);\n"
      << "  if (idx < PsMslMemSlots) { mem[idx] = val; }\n"
      << "}\n"
      << "static inline uint ps_load_u32_bytes(thread uchar *bytes, ulong addr) {\n"
      << "  uint off = addr >= PsMslByteTag ? uint(addr - PsMslByteTag) : uint(addr);\n"
      << "  if (off + 4u > PsMslByteArena) { return 0u; }\n"
      << "  return uint(bytes[off]) | (uint(bytes[off + 1u]) << 8u) |\n"
      << "         (uint(bytes[off + 2u]) << 16u) | (uint(bytes[off + 3u]) << 24u);\n"
      << "}\n"
      << "static inline void ps_store_u32_bytes(thread uchar *bytes, ulong addr, uint v) {\n"
      << "  uint off = addr >= PsMslByteTag ? uint(addr - PsMslByteTag) : uint(addr);\n"
      << "  if (off + 4u > PsMslByteArena) { return; }\n"
      << "  bytes[off] = uchar(v & 0xFFu);\n"
      << "  bytes[off + 1u] = uchar((v >> 8u) & 0xFFu);\n"
      << "  bytes[off + 2u] = uchar((v >> 16u) & 0xFFu);\n"
      << "  bytes[off + 3u] = uchar((v >> 24u) & 0xFFu);\n"
      << "}\n"
      << "static inline ulong ps_load_width(thread uchar *bytes, ulong addr, uint kind) {\n"
      << "  uint off = addr >= PsMslByteTag ? uint(addr - PsMslByteTag) : uint(addr);\n"
      << "  if (kind == 1u || kind == 2u) { return off < PsMslByteArena ? ulong(bytes[off]) : 0ul; "
         "}\n"
      << "  if (kind == 3u || kind == 4u) {\n"
      << "    if (off + 2u > PsMslByteArena) { return 0ul; }\n"
      << "    return ulong(uint(bytes[off]) | (uint(bytes[off + 1u]) << 8u));\n"
      << "  }\n"
      << "  if (kind == 7u || kind == 8u || kind == 10u) {\n"
      << "    ulong lo = ulong(ps_load_u32_bytes(bytes, addr));\n"
      << "    ulong hi = ulong(ps_load_u32_bytes(bytes, addr + 4ul));\n"
      << "    return lo | (hi << 32ul);\n"
      << "  }\n"
      << "  return ulong(ps_load_u32_bytes(bytes, addr));\n"
      << "}\n"
      << "static inline void ps_store_width(thread uchar *bytes, ulong addr, uint kind, ulong val) "
         "{\n"
      << "  uint off = addr >= PsMslByteTag ? uint(addr - PsMslByteTag) : uint(addr);\n"
      << "  if (kind == 1u || kind == 2u) { if (off < PsMslByteArena) { bytes[off] = uchar(val); } "
         "return; }\n"
      << "  if (kind == 3u || kind == 4u) {\n"
      << "    if (off + 2u > PsMslByteArena) { return; }\n"
      << "    bytes[off] = uchar(val & 0xFFul);\n"
      << "    bytes[off + 1u] = uchar((val >> 8ul) & 0xFFul);\n"
      << "    return;\n"
      << "  }\n"
      << "  if (kind == 7u || kind == 8u || kind == 10u) {\n"
      << "    ps_store_u32_bytes(bytes, addr, uint(val & 0xFFFFFFFFul));\n"
      << "    ps_store_u32_bytes(bytes, addr + 4ul, uint(val >> 32ul));\n"
      << "    return;\n"
      << "  }\n"
      << "  ps_store_u32_bytes(bytes, addr, uint(val & 0xFFFFFFFFul));\n"
      << "}\n"
      << "static inline int ps_div_i32(int a, int b) {\n"
      << "  return b == 0 ? 0 : (a / b);\n"
      << "}\n"
      << "static inline int ps_mod_i32(int a, int b) {\n"
      << "  return b == 0 ? 0 : (a % b);\n"
      << "}\n"
      << "static inline long ps_div_i64(long a, long b) {\n"
      << "  return b == 0 ? 0l : (a / b);\n"
      << "}\n"
      << "static inline ulong ps_div_u64(ulong a, ulong b) {\n"
      << "  return b == 0ul ? 0ul : (a / b);\n"
      << "}\n"
      << "static inline int ps_f32_to_i32(float v) {\n"
      << "  return (v != v) ? 0 : int(clamp(v, -2147483648.0f, 2147483520.0f));\n"
      << "}\n"
      << "static inline ulong ps_f32_to_u64(float v) {\n"
      << "  return (v != v || v <= 0.0f) ? 0ul : ulong(v);\n"
      << "}\n";
  if (hasTexture) {
    out << "static inline ulong ps_msl_sample_tex(\n"
        << "    thread uchar *bytes,\n"
        << "    texture2d<float> ps_tex0,\n"
        << "    sampler ps_samp0,\n"
        << "    ulong uvAddr,\n"
        << "    ulong outAddr) {\n"
        << "  float u = ps_f32(ulong(ps_load_u32_bytes(bytes, uvAddr)));\n"
        << "  float v = ps_f32(ulong(ps_load_u32_bytes(bytes, uvAddr + 4ul)));\n"
        << "  float4 c = ps_tex0.sample(ps_samp0, float2(u, v));\n"
        << "  ps_store_u32_bytes(bytes, outAddr + 0ul, as_type<uint>(c.x));\n"
        << "  ps_store_u32_bytes(bytes, outAddr + 4ul, as_type<uint>(c.y));\n"
        << "  ps_store_u32_bytes(bytes, outAddr + 8ul, as_type<uint>(c.z));\n"
        << "  ps_store_u32_bytes(bytes, outAddr + 12ul, as_type<uint>(c.w));\n"
        << "  return outAddr;\n"
        << "}\n";
  }
  out << "\n";
}

void emitFnSignature(std::ostringstream &out, const SsaFunction &fn, size_t idx, bool hasTexture) {
  out << "static ulong " << mslFnName(idx)
      << "(thread ulong *mem, thread uchar *bytes, thread uint &top, thread uint &byteTop";
  if (hasTexture) {
    out << ", texture2d<float> ps_tex0, sampler ps_samp0";
  }
  for (size_t p = 0; p < fn.parameterTypes.size(); ++p) {
    out << ", ulong a" << p;
  }
  out << ")";
}

void emitPhiAssignments(std::ostringstream &out,
                        const SsaFunction &fn,
                        const SsaBranchTarget &targetBranch) {
  if (targetBranch.block >= fn.blocks.size() || targetBranch.args.empty()) {
    return;
  }
  const SsaBlock &target = fn.blocks[targetBranch.block];
  const size_t n = std::min(targetBranch.args.size(), target.params.size());
  for (size_t i = 0; i < n; ++i) {
    out << "      " << mslValName(target.params[i]) << "_tmp = " << mslValName(targetBranch.args[i])
        << ";\n";
  }
  for (size_t i = 0; i < n; ++i) {
    out << "      " << mslValName(target.params[i]) << " = " << mslValName(target.params[i])
        << "_tmp;\n";
  }
}

std::string binaryF32(const std::string &op, const std::string &a, const std::string &b) {
  return "ps_slot_f32(ps_f32(" + a + ") " + op + " ps_f32(" + b + "))";
}

std::string binaryI32(const std::string &op, const std::string &a, const std::string &b) {
  return "ps_slot_i32(ps_i32(" + a + ") " + op + " ps_i32(" + b + "))";
}

std::string cmpF32(const std::string &op, const std::string &a, const std::string &b) {
  return "ulong((ps_f32(" + a + ") " + op + " ps_f32(" + b + ")) ? 1 : 0)";
}

std::string cmpI32(const std::string &op, const std::string &a, const std::string &b) {
  return "ulong((ps_i32(" + a + ") " + op + " ps_i32(" + b + ")) ? 1 : 0)";
}

std::string cmpI64(const std::string &op, const std::string &a, const std::string &b) {
  return "ulong((ps_s64(" + a + ") " + op + " ps_s64(" + b + ")) ? 1 : 0)";
}

std::string cmpU64(const std::string &op, const std::string &a, const std::string &b) {
  return "ulong((" + a + " " + op + " " + b + ") ? 1 : 0)";
}

bool emitSsaInstMsl(std::ostringstream &out,
                    const SsaModule &module,
                    const SsaFunction &fn,
                    const SsaInstruction &inst,
                    bool frameMode,
                    bool hasTexture,
                    std::string &error) {
  const std::string dst = inst.result != SsaNoValue ? mslValName(inst.result) : std::string{};
  auto arg = [&](size_t k) -> std::string {
    return k < inst.operands.size() ? mslValName(inst.operands[k]) : "0ul";
  };
  auto emitAssign = [&](const std::string &expr) {
    if (!dst.empty()) {
      out << "      " << dst << " = " << expr << ";\n";
    } else {
      out << "      (void)(" << expr << ");\n";
    }
  };

  if (inst.kind == SsaInstructionKind::Cast) {
    emitAssign(arg(0));
    return true;
  }
  if (inst.kind != SsaInstructionKind::Op) {
    return true;
  }

  switch (inst.op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF32:
    emitAssign(std::to_string(inst.imm) + "ul");
    return true;
  case IrOpcode::PushF64: {
    // Metal GPUs lack `double`: narrow IEEE-754 f64 constants to f32 slot bits.
    const double asDouble = std::bit_cast<double>(inst.imm);
    const uint32_t asFloatBits = std::bit_cast<uint32_t>(static_cast<float>(asDouble));
    emitAssign(std::to_string(static_cast<uint64_t>(asFloatBits)) + "ul");
    return true;
  }
  case IrOpcode::LoadLocal:
    if (frameMode) {
      emitAssign("mem[base + " + std::to_string(inst.imm) + "u]");
    } else {
      emitAssign(mslLocalName(inst.imm));
    }
    return true;
  case IrOpcode::StoreLocal:
    if (frameMode) {
      out << "      mem[base + " << inst.imm << "u] = " << arg(0) << ";\n";
    } else {
      out << "      " << mslLocalName(inst.imm) << " = " << arg(0) << ";\n";
    }
    return true;
  case IrOpcode::AddressOfLocal:
    emitAssign("ulong(base + " + std::to_string(inst.imm) + "u) * PsSlotBytes");
    return true;
  case IrOpcode::AddressOfLocalBytes:
    emitAssign("PsMslByteTag + ulong(byteBase + " + std::to_string(inst.imm * 8u) + "u)");
    return true;
  case IrOpcode::LoadWidth:
    emitAssign("ps_load_width(bytes, " + arg(0) + ", " + std::to_string(inst.imm) + "u)");
    return true;
  case IrOpcode::StoreWidth:
    out << "      ps_store_width(bytes, " << arg(0) << ", " << inst.imm << "u, " << arg(1)
        << ");\n";
    if (!dst.empty()) {
      out << "      " << dst << " = " << arg(1) << ";\n";
    }
    return true;
  case IrOpcode::LoadIndirect:
  case IrOpcode::LoadU8:
    emitAssign("ps_load(mem, " + arg(0) + ")");
    return true;
  case IrOpcode::StoreIndirect:
  case IrOpcode::StoreU8:
    out << "      ps_store(mem, " << arg(0) << ", " << arg(1) << ");\n";
    return true;
  case IrOpcode::AddI32:
    emitAssign(binaryI32("+", arg(0), arg(1)));
    return true;
  case IrOpcode::SubI32:
    emitAssign(binaryI32("-", arg(0), arg(1)));
    return true;
  case IrOpcode::MulI32:
    emitAssign(binaryI32("*", arg(0), arg(1)));
    return true;
  case IrOpcode::DivI32:
    emitAssign("ps_slot_i32(ps_div_i32(ps_i32(" + arg(0) + "), ps_i32(" + arg(1) + ")))");
    return true;
  case IrOpcode::NegI32:
    emitAssign("ps_slot_i32(-ps_i32(" + arg(0) + "))");
    return true;
  case IrOpcode::AndI32:
    emitAssign("ps_slot_i32(ps_i32(" + arg(0) + ") & ps_i32(" + arg(1) + "))");
    return true;
  case IrOpcode::OrI32:
    emitAssign("ps_slot_i32(ps_i32(" + arg(0) + ") | ps_i32(" + arg(1) + "))");
    return true;
  case IrOpcode::XorI32:
    emitAssign("ps_slot_i32(ps_i32(" + arg(0) + ") ^ ps_i32(" + arg(1) + "))");
    return true;
  case IrOpcode::ShlI32:
    emitAssign("ps_slot_i32(ps_i32(" + arg(0) + ") << (uint(ps_i32(" + arg(1) + ")) & 31u))");
    return true;
  case IrOpcode::ShrI32:
    emitAssign("ps_slot_i32(ps_i32(" + arg(0) + ") >> (uint(ps_i32(" + arg(1) + ")) & 31u))");
    return true;
  case IrOpcode::AddI64:
    emitAssign(arg(0) + " + " + arg(1));
    return true;
  case IrOpcode::SubI64:
    emitAssign(arg(0) + " - " + arg(1));
    return true;
  case IrOpcode::MulI64:
    emitAssign(arg(0) + " * " + arg(1));
    return true;
  case IrOpcode::DivI64:
    emitAssign("ulong(ps_div_i64(ps_s64(" + arg(0) + "), ps_s64(" + arg(1) + ")))");
    return true;
  case IrOpcode::DivU64:
    emitAssign("ps_div_u64(" + arg(0) + ", " + arg(1) + ")");
    return true;
  case IrOpcode::NegI64:
    emitAssign("ulong(-ps_s64(" + arg(0) + "))");
    return true;
  case IrOpcode::SextI32:
    emitAssign("ulong(long(ps_i32(" + arg(0) + ")))");
    return true;
  case IrOpcode::ZextU8:
    emitAssign("(" + arg(0) + " & 0xFFul)");
    return true;
  case IrOpcode::AndI64:
    emitAssign("(" + arg(0) + " & " + arg(1) + ")");
    return true;
  case IrOpcode::OrI64:
    emitAssign("(" + arg(0) + " | " + arg(1) + ")");
    return true;
  case IrOpcode::XorI64:
    emitAssign("(" + arg(0) + " ^ " + arg(1) + ")");
    return true;
  case IrOpcode::ShlI64:
    emitAssign("(" + arg(0) + " << (" + arg(1) + " & 63ul))");
    return true;
  case IrOpcode::ShrI64:
    emitAssign("ulong(ps_s64(" + arg(0) + ") >> (" + arg(1) + " & 63ul))");
    return true;
  case IrOpcode::ShrU64:
    emitAssign("(" + arg(0) + " >> (" + arg(1) + " & 63ul))");
    return true;
  case IrOpcode::AddF32:
  case IrOpcode::AddF64:
    emitAssign(binaryF32("+", arg(0), arg(1)));
    return true;
  case IrOpcode::SubF32:
  case IrOpcode::SubF64:
    emitAssign(binaryF32("-", arg(0), arg(1)));
    return true;
  case IrOpcode::MulF32:
  case IrOpcode::MulF64:
    emitAssign(binaryF32("*", arg(0), arg(1)));
    return true;
  case IrOpcode::DivF32:
  case IrOpcode::DivF64:
    emitAssign(binaryF32("/", arg(0), arg(1)));
    return true;
  case IrOpcode::NegF32:
  case IrOpcode::NegF64:
    emitAssign("ps_slot_f32(-ps_f32(" + arg(0) + "))");
    return true;
  case IrOpcode::FmaF32:
  case IrOpcode::FmaF64:
    emitAssign("ps_slot_f32(fma(ps_f32(" + arg(0) + "), ps_f32(" + arg(1) + "), ps_f32(" + arg(2) +
               ")))");
    return true;
  case IrOpcode::CmpEqI32:
    emitAssign(cmpI32("==", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpNeI32:
    emitAssign(cmpI32("!=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLtI32:
    emitAssign(cmpI32("<", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLeI32:
    emitAssign(cmpI32("<=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGtI32:
    emitAssign(cmpI32(">", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGeI32:
    emitAssign(cmpI32(">=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpEqI64:
    emitAssign(cmpI64("==", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpNeI64:
    emitAssign(cmpI64("!=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLtI64:
    emitAssign(cmpI64("<", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLeI64:
    emitAssign(cmpI64("<=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGtI64:
    emitAssign(cmpI64(">", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGeI64:
    emitAssign(cmpI64(">=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLtU64:
    emitAssign(cmpU64("<", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLeU64:
    emitAssign(cmpU64("<=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGtU64:
    emitAssign(cmpU64(">", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGeU64:
    emitAssign(cmpU64(">=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpEqF64:
    emitAssign(cmpF32("==", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpNeF64:
    emitAssign(cmpF32("!=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLtF64:
    emitAssign(cmpF32("<", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpLeF64:
    emitAssign(cmpF32("<=", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGtF64:
    emitAssign(cmpF32(">", arg(0), arg(1)));
    return true;
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpGeF64:
    emitAssign(cmpF32(">=", arg(0), arg(1)));
    return true;
  case IrOpcode::ConvertI32ToF32:
  case IrOpcode::ConvertI32ToF64:
    emitAssign("ps_slot_f32(float(ps_i32(" + arg(0) + ")))");
    return true;
  case IrOpcode::ConvertI64ToF32:
  case IrOpcode::ConvertI64ToF64:
    emitAssign("ps_slot_f32(float(ps_s64(" + arg(0) + ")))");
    return true;
  case IrOpcode::ConvertU64ToF32:
  case IrOpcode::ConvertU64ToF64:
    emitAssign("ps_slot_f32(float(" + arg(0) + "))");
    return true;
  case IrOpcode::ConvertF32ToI32:
  case IrOpcode::ConvertF64ToI32:
    emitAssign("ps_slot_i32(ps_f32_to_i32(ps_f32(" + arg(0) + ")))");
    return true;
  case IrOpcode::ConvertF32ToI64:
  case IrOpcode::ConvertF64ToI64:
    emitAssign("ulong(long(ps_f32_to_i32(ps_f32(" + arg(0) + "))))");
    return true;
  case IrOpcode::ConvertF32ToU64:
  case IrOpcode::ConvertF64ToU64:
    emitAssign("ps_f32_to_u64(ps_f32(" + arg(0) + "))");
    return true;
  case IrOpcode::ConvertF32ToF64:
  case IrOpcode::ConvertF64ToF32:
    emitAssign(arg(0));
    return true;
  case IrOpcode::Call:
  case IrOpcode::CallVoid: {
    if (inst.imm >= module.functions.size()) {
      error = "MSL shader lowering found invalid callee index in " + fn.name;
      return false;
    }
    const size_t calleeIdx = static_cast<size_t>(inst.imm);
    const SsaFunction &callee = module.functions[calleeIdx];
    std::ostringstream call;
    if (callee.name == kTextureSamplePath && inst.operands.size() == 3 && hasTexture) {
      call << "ps_msl_sample_tex(bytes, ps_tex0, ps_samp0, " << arg(1) << ", " << arg(2) << ")";
    } else {
      call << mslFnName(calleeIdx) << "(mem, bytes, top, byteTop";
      if (hasTexture) {
        call << ", ps_tex0, ps_samp0";
      }
      for (size_t k = 0; k < inst.operands.size(); ++k) {
        call << ", " << arg(k);
      }
      call << ")";
    }
    if (inst.op == IrOpcode::Call && !dst.empty()) {
      out << "      " << dst << " = " << call.str() << ";\n";
    } else {
      out << "      (void)" << call.str() << ";\n";
    }
    return true;
  }
  case IrOpcode::Dup:
  case IrOpcode::Pop:
    if (!dst.empty() && !inst.operands.empty()) {
      emitAssign(arg(0));
    }
    return true;
  case IrOpcode::ReturnVoid:
    out << "      top = base; byteTop = byteBase;\n      return 0ul;\n";
    return true;
  case IrOpcode::ReturnI32:
  case IrOpcode::ReturnI64:
  case IrOpcode::ReturnF32:
  case IrOpcode::ReturnF64:
    out << "      top = base; byteTop = byteBase;\n      return " << arg(0) << ";\n";
    return true;
  default:
    error = "MSL shader lowering encountered unsupported IR opcode #" +
            std::to_string(static_cast<unsigned>(inst.op)) + " in " + fn.name;
    return false;
  }
}

bool emitFunctionBodyMsl(std::ostringstream &out,
                         const SsaModule &module,
                         size_t idx,
                         bool hasTexture,
                         std::string &error) {
  const SsaFunction &fn = module.functions[idx];
  emitFnSignature(out, fn, idx, hasTexture);
  out << " {\n";
  const uint32_t localCount = countFunctionLocals(fn);
  const bool frameMode = usesMemArena(fn);
  out << "  uint base = top;\n";
  out << "  uint byteBase = byteTop;\n";
  if (frameMode && localCount > 0) {
    out << "  top = min(top + " << localCount << "u, PsMslMemSlots);\n";
    out << "  byteTop = min(byteTop + " << (localCount * 8u) << "u, PsMslByteArena);\n";
    out << "  for (uint i = base; i < top; ++i) { mem[i] = 0ul; }\n";
    out << "  for (uint i = byteBase; i < byteTop; ++i) { bytes[i] = uchar(0); }\n";
  } else {
    for (uint32_t l = 0; l < localCount; ++l) {
      out << "  ulong " << mslLocalName(l) << " = 0ul;\n";
    }
  }
  for (SsaValueId v = 0; v < static_cast<SsaValueId>(fn.values.size()); ++v) {
    out << "  ulong " << mslValName(v) << " = 0ul;\n";
  }
  for (const SsaBlock &block : fn.blocks) {
    for (const SsaValueId param : block.params) {
      out << "  ulong " << mslValName(param) << "_tmp = 0ul;\n";
    }
  }
  if (!fn.blocks.empty()) {
    const SsaBlock &entry = fn.blocks[0];
    const size_t n = std::min(entry.params.size(), fn.parameterTypes.size());
    for (size_t p = 0; p < n; ++p) {
      out << "  " << mslValName(entry.params[p]) << " = a" << p << ";\n";
    }
  }
  out << "  uint __bb = 0u;\n"
      << "  while (true) {\n"
      << "    switch (__bb) {\n";
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    const SsaBlock &block = fn.blocks[b];
    out << "    case " << b << "u: {\n";
    for (const SsaInstruction &inst : block.instructions) {
      if (!emitSsaInstMsl(out, module, fn, inst, frameMode, hasTexture, error)) {
        return false;
      }
    }
    const SsaTerminator &term = block.terminator;
    switch (term.kind) {
    case SsaTerminatorKind::Br:
      emitPhiAssignments(out, fn, term.onTrue);
      out << "      __bb = " << term.onTrue.block << "u;\n      break;\n";
      break;
    case SsaTerminatorKind::CondBr:
      out << "      if (" << mslValName(term.value) << " != 0ul) {\n";
      emitPhiAssignments(out, fn, term.onTrue);
      out << "        __bb = " << term.onTrue.block << "u;\n";
      out << "      } else {\n";
      emitPhiAssignments(out, fn, term.onFalse);
      out << "        __bb = " << term.onFalse.block << "u;\n";
      out << "      }\n      break;\n";
      break;
    case SsaTerminatorKind::Ret:
      out << "      top = base; byteTop = byteBase;\n      return "
          << (term.value != SsaNoValue ? mslValName(term.value) : "0ul") << ";\n";
      break;
    case SsaTerminatorKind::RetVoid:
    case SsaTerminatorKind::Trap:
    case SsaTerminatorKind::End:
    case SsaTerminatorKind::None:
      out << "      top = base; byteTop = byteBase;\n      return 0ul;\n";
      break;
    }
    out << "    }\n";
  }
  out << "    default:\n      top = base; byteTop = byteBase;\n      return 0ul;\n"
      << "    }\n  }\n}\n\n";
  return true;
}

} // namespace

bool emitShaderMslSource(const SsaModule &module,
                         size_t fnIndex,
                         std::string &mslOut,
                         std::string &error) {
  error.clear();
  if (fnIndex >= module.functions.size()) {
    error = "invalid shader function index for MSL lowering";
    return false;
  }
  const SsaFunction &shaderFn = module.functions[fnIndex];
  const IrShaderInfo &info = shaderFn.shaderInfo;
  if (info.stage == IrShaderStage::None) {
    error = "function is not marked as a shader: " + shaderFn.name;
    return false;
  }
  if (tryEmitDirectShaderMslSource(module, fnIndex, mslOut)) {
    return true;
  }
  std::vector<size_t> order;
  collectReachableFunctions(module, fnIndex, order);
  bool hasTexture = info.stage == IrShaderStage::Fragment;
  for (const size_t idx : order) {
    if (module.functions[idx].name == kTextureSamplePath) {
      hasTexture = true;
    }
  }

  std::ostringstream out;
  emitMslPreamble(out, hasTexture);
  for (const size_t idx : order) {
    if (module.functions[idx].name == kTextureSamplePath) {
      continue;
    }
    emitFnSignature(out, module.functions[idx], idx, hasTexture);
    out << ";\n";
  }
  out << "\n";
  for (const size_t idx : order) {
    if (module.functions[idx].name == kTextureSamplePath) {
      continue;
    }
    if (!emitFunctionBodyMsl(out, module, idx, hasTexture, error)) {
      return false;
    }
  }

  // Varying struct for Metal stage IO
  out << "struct VaryingMsl {\n"
      << "  float4 ps_position [[position]];\n";
  for (uint32_t k = 4; k < info.varyingFloats; ++k) {
    out << "  float v" << k << ";\n";
  }
  out << "};\n\n";

  const uint32_t uniformWords = info.uniformBytes / 4u;
  if (info.stage == IrShaderStage::Vertex) {
    const uint32_t vertexWords = info.vertexBytes / 4u;
    const uint32_t outByteOff = info.vertexBytes + info.uniformBytes;
    const uint32_t byteStart = outByteOff + info.varyingFloats * 4u;
    out << "vertex VaryingMsl ps_vertex_main(\n"
        << "    uint vid [[vertex_id]],\n"
        << "    device const uint *rawVertices [[buffer(0)]],\n"
        << "    device const uint *rawUniforms [[buffer(1)]]) {\n"
        << "  thread ulong mem[PsMslMemSlots];\n"
        << "  thread uchar bytes[PsMslByteArena];\n"
        << "  for (uint i = 0u; i < PsMslMemSlots; ++i) { mem[i] = 0ul; }\n"
        << "  for (uint i = 0u; i < PsMslByteArena; ++i) { bytes[i] = uchar(0); }\n"
        << "  uint baseVert = vid * " << vertexWords << "u;\n"
        << "  for (uint i = 0u; i < " << vertexWords << "u; ++i) {\n"
        << "    ps_store_u32_bytes(bytes, ulong(i * 4u), rawVertices[baseVert + i]);\n"
        << "  }\n"
        << "  for (uint i = 0u; i < " << uniformWords << "u; ++i) {\n"
        << "    ps_store_u32_bytes(bytes, ulong(" << info.vertexBytes
        << "u + i * 4u), rawUniforms[i]);\n"
        << "  }\n"
        << "  uint top = 0u;\n"
        << "  uint byteTop = " << byteStart << "u;\n"
        << "  (void)" << mslFnName(fnIndex) << "(mem, bytes, top, byteTop";
    if (hasTexture) {
      out << ", texture2d<float>(), sampler()";
    }
    out << ", PsMslByteTag + 0ul, PsMslByteTag + " << info.vertexBytes << "ul, PsMslByteTag + "
        << outByteOff << "ul);\n"
        << "  VaryingMsl o;\n"
        << "  o.ps_position = float4(\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << outByteOff << "ul))),\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << (outByteOff + 4u) << "ul))),\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << (outByteOff + 8u) << "ul))),\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << (outByteOff + 12u) << "ul))));\n";
    for (uint32_t k = 4; k < info.varyingFloats; ++k) {
      out << "  o.v" << k << " = ps_f32(ulong(ps_load_u32_bytes(bytes, " << (outByteOff + k * 4u)
          << "ul)));\n";
    }
    out << "  return o;\n"
        << "}\n";
  } else {
    const uint32_t varyBytes = info.varyingFloats * 4u;
    const uint32_t outByteOff = varyBytes + info.uniformBytes;
    const uint32_t byteStart = outByteOff + 16u;
    out << "fragment float4 ps_fragment_main(\n"
        << "    VaryingMsl in [[stage_in]],\n"
        << "    device const uint *rawUniforms [[buffer(1)]],\n"
        << "    texture2d<float> ps_tex0 [[texture(0)]],\n"
        << "    sampler ps_samp0 [[sampler(0)]]) {\n"
        << "  thread ulong mem[PsMslMemSlots];\n"
        << "  thread uchar bytes[PsMslByteArena];\n"
        << "  for (uint i = 0u; i < PsMslMemSlots; ++i) { mem[i] = 0ul; }\n"
        << "  for (uint i = 0u; i < PsMslByteArena; ++i) { bytes[i] = uchar(0); }\n"
        << "  ps_store_u32_bytes(bytes, 0ul, as_type<uint>(in.ps_position.x));\n"
        << "  ps_store_u32_bytes(bytes, 4ul, as_type<uint>(in.ps_position.y));\n"
        << "  ps_store_u32_bytes(bytes, 8ul, as_type<uint>(in.ps_position.z));\n"
        << "  ps_store_u32_bytes(bytes, 12ul, as_type<uint>(in.ps_position.w));\n";
    for (uint32_t k = 4; k < info.varyingFloats; ++k) {
      out << "  ps_store_u32_bytes(bytes, " << (k * 4u) << "ul, as_type<uint>(in.v" << k << "));\n";
    }
    out << "  for (uint i = 0u; i < " << uniformWords << "u; ++i) {\n"
        << "    ps_store_u32_bytes(bytes, ulong(" << varyBytes << "u + i * 4u), rawUniforms[i]);\n"
        << "  }\n";
    if (info.hasTextureArg) {
      out << "  mem[0] = 1ul;\n";
    }
    out << "  uint top = " << (info.hasTextureArg ? 3u : 0u) << "u;\n"
        << "  uint byteTop = " << byteStart << "u;\n"
        << "  (void)" << mslFnName(fnIndex) << "(mem, bytes, top, byteTop, ps_tex0, ps_samp0, "
        << "PsMslByteTag + 0ul, PsMslByteTag + " << varyBytes << "ul, ";
    if (info.hasTextureArg) {
      out << "0ul, ";
    }
    out << "PsMslByteTag + " << outByteOff << "ul);\n"
        << "  return float4(\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << outByteOff << "ul))),\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << (outByteOff + 4u) << "ul))),\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << (outByteOff + 8u) << "ul))),\n"
        << "      ps_f32(ulong(ps_load_u32_bytes(bytes, " << (outByteOff + 12u) << "ul))));\n"
        << "}\n";
  }

  mslOut = out.str();
  return true;
}

} // namespace primec::optcpp
