#include "IrToOptCppComputeMsl.h"
#include "IrToOptCppComputeMslAnalysis.h"
#include "IrToOptCppComputeMslMath.h"

#include "primec/ir/Ir.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::optcpp {
namespace {

using namespace compute_msl;

struct ComputeMslEmitter {
  const SsaModule &module;
  const SsaFunction &fn;
  const IrComputeInfo &info;
  std::ostringstream out;
  std::unordered_map<SsaValueId, ComputeValType> valTypes;
  std::unordered_map<SsaValueId, AddrInfo> addrInfo;
  std::unordered_map<SsaValueId, ConstInfo> constInfo;
  std::unordered_map<uint64_t, ComputeValType> localTypes;
  std::unordered_map<uint64_t, AddrInfo> localAddrInfo;
  std::unordered_map<SsaValueId, std::string> valExpr;
  bool usesHardwareRaytracing = false;
  std::vector<uint32_t> accelBufferParamIndices;
  std::vector<uint32_t> writtenBufferParamIndices;
  void markBufferWritten(uint32_t bi) {
    if (std::find(writtenBufferParamIndices.begin(), writtenBufferParamIndices.end(), bi) ==
        writtenBufferParamIndices.end()) {
      writtenBufferParamIndices.push_back(bi);
    }
  }

  ComputeMslEmitter(const SsaModule &mod, const SsaFunction &func)
      : module(mod), fn(func), info(func.computeInfo) {
  }

  std::string exprOf(SsaValueId id) const {
    auto it = valExpr.find(id);
    if (it != valExpr.end()) {
      return it->second;
    }
    return valName(id);
  }

  ComputeValType typeOf(SsaValueId id) const {
    auto it = valTypes.find(id);
    if (it != valTypes.end()) {
      return it->second;
    }
    if (id < fn.values.size()) {
      return valueTypeFromSsa(fn.values[id].type);
    }
    return ComputeValType::I32;
  }

  bool isAccelIntersectFn(uint64_t fnIndex) const {
    if (fnIndex >= module.functions.size()) {
      return false;
    }
    return module.functions[static_cast<size_t>(fnIndex)].name ==
           "/__ps_gpu_accel_intersect_triangles";
  }

  bool isAtomicAddFn(uint64_t fnIndex, bool &isFloatOut) const {
    if (fnIndex >= module.functions.size()) {
      return false;
    }
    const std::string &name = module.functions[static_cast<size_t>(fnIndex)].name;
    if (name == "/__ps_gpu_atomic_add_f32") {
      isFloatOut = true;
      return true;
    }
    if (name == "/__ps_gpu_atomic_add_i32") {
      isFloatOut = false;
      return true;
    }
    return false;
  }

  // First pass: infer types and buffer pointer provenance for values and locals.
  bool analyze() {
    if (fn.blocks.empty()) {
      return false;
    }
    const SsaBlock &entry = fn.blocks[0];
    if (entry.params.size() != 3 + info.params.size()) {
      return false;
    }
    // Entry params 0, 1, 2 are gid_x, gid_y, gid_z.
    valTypes[entry.params[0]] = ComputeValType::I32;
    valExpr[entry.params[0]] = "int(ps_gid.x)";
    valTypes[entry.params[1]] = ComputeValType::I32;
    valExpr[entry.params[1]] = "int(ps_gid.y)";
    valTypes[entry.params[2]] = ComputeValType::I32;
    valExpr[entry.params[2]] = "int(ps_gid.z)";
    for (size_t i = 0; i < info.params.size(); ++i) {
      const SsaValueId pid = entry.params[3 + i];
      const IrComputeParamInfo &pInfo = info.params[i];
      if (pInfo.kind == IrComputeParamKind::Buffer) {
        valTypes[pid] = ComputeValType::BufferPtr;
        AddrInfo ai;
        ai.isBufferBase = true;
        ai.isHeader = true;
        ai.bufferParamIndex = static_cast<uint32_t>(i);
        addrInfo[pid] = ai;
        valExpr[pid] = "0";
      } else {
        const ComputeValType st = valueTypeFromIr(pInfo.elemType);
        valTypes[pid] = st;
        valExpr[pid] = scalarParamName(static_cast<uint32_t>(i));
      }
    }

    // Seed block parameter types from SSA definitions.
    for (size_t b = 1; b < fn.blocks.size(); ++b) {
      for (size_t p = 0; p < fn.blocks[b].params.size(); ++p) {
        const SsaValueId pid = fn.blocks[b].params[p];
        valTypes[pid] = valueTypeFromSsa(fn.values[pid].type);
        valExpr[pid] = blockParamName(static_cast<SsaBlockId>(b), p);
      }
    }

    // Fixed-point propagation of local types, buffer provenance, and constants.
    for (int iter = 0; iter < 6; ++iter) {
      bool changed = false;
      auto setValType = [&](SsaValueId id, ComputeValType t) {
        auto it = valTypes.find(id);
        if (it == valTypes.end() || it->second != t) {
          valTypes[id] = t;
          changed = true;
        }
      };
      auto setLocalType = [&](uint64_t slot, ComputeValType t) {
        auto it = localTypes.find(slot);
        if (it == localTypes.end() || it->second != t) {
          localTypes[slot] = t;
          changed = true;
        }
      };
      auto setValAddr = [&](SsaValueId id, const AddrInfo &ai) {
        auto it = addrInfo.find(id);
        if (it == addrInfo.end() || it->second.isBufferBase != ai.isBufferBase ||
            it->second.isBufferElem != ai.isBufferElem ||
            it->second.bufferParamIndex != ai.bufferParamIndex ||
            it->second.isHeader != ai.isHeader || it->second.elemIndexExpr != ai.elemIndexExpr) {
          addrInfo[id] = ai;
          changed = true;
        }
      };
      auto setLocalAddr = [&](uint64_t slot, const AddrInfo &ai) {
        auto it = localAddrInfo.find(slot);
        if (it == localAddrInfo.end() || it->second.isBufferBase != ai.isBufferBase ||
            it->second.bufferParamIndex != ai.bufferParamIndex) {
          localAddrInfo[slot] = ai;
          changed = true;
        }
      };

      for (const SsaBlock &block : fn.blocks) {
        for (const SsaInstruction &inst : block.instructions) {
          if (inst.kind == SsaInstructionKind::Cast && inst.operands.size() == 1 &&
              inst.result != SsaNoValue) {
            const SsaValueId src = inst.operands[0];
            auto ai = addrInfo.find(src);
            if (ai != addrInfo.end()) {
              setValAddr(inst.result, ai->second);
              setValType(inst.result, typeOf(src));
            } else {
              const ComputeValType dstType = valueTypeFromSsa(fn.values[inst.result].type);
              setValType(inst.result, dstType);
            }
            continue;
          }
          if (inst.kind != SsaInstructionKind::Op) {
            continue;
          }
          switch (inst.op) {
          case IrOpcode::PushI32:
            if (inst.result != SsaNoValue) {
              setValType(inst.result, ComputeValType::I32);
              constInfo[inst.result] = {true, inst.imm & 0xFFFFFFFFull, ComputeValType::I32};
            }
            break;
          case IrOpcode::PushI64:
            if (inst.result != SsaNoValue) {
              setValType(inst.result, ComputeValType::I64);
              constInfo[inst.result] = {true, inst.imm, ComputeValType::I64};
            }
            break;
          case IrOpcode::PushF32:
            if (inst.result != SsaNoValue) {
              setValType(inst.result, ComputeValType::F32);
              constInfo[inst.result] = {true, inst.imm & 0xFFFFFFFFull, ComputeValType::F32};
            }
            break;
          case IrOpcode::StoreLocal:
            if (inst.operands.size() == 1) {
              const SsaValueId src = inst.operands[0];
              setLocalType(inst.imm, typeOf(src));
              if (auto ai = addrInfo.find(src); ai != addrInfo.end() && ai->second.isBufferBase) {
                setLocalAddr(inst.imm, ai->second);
              }
            }
            break;
          case IrOpcode::LoadLocal:
            if (inst.result != SsaNoValue) {
              if (auto li = localTypes.find(inst.imm); li != localTypes.end()) {
                setValType(inst.result, li->second);
              }
              if (auto la = localAddrInfo.find(inst.imm); la != localAddrInfo.end()) {
                setValAddr(inst.result, la->second);
              }
            }
            break;
          case IrOpcode::AddI64:
          case IrOpcode::AddI32:
            if (inst.operands.size() == 2 && inst.result != SsaNoValue) {
              auto a0 = addrInfo.find(inst.operands[0]);
              auto a1 = addrInfo.find(inst.operands[1]);
              if (a0 != addrInfo.end() && a0->second.isBufferBase) {
                AddrInfo elem;
                elem.isBufferElem = true;
                elem.bufferParamIndex = a0->second.bufferParamIndex;
                setValAddr(inst.result, elem);
                setValType(inst.result, ComputeValType::BufferElemPtr);
              } else if (a1 != addrInfo.end() && a1->second.isBufferBase) {
                AddrInfo elem;
                elem.isBufferElem = true;
                elem.bufferParamIndex = a1->second.bufferParamIndex;
                setValAddr(inst.result, elem);
                setValType(inst.result, ComputeValType::BufferElemPtr);
              } else if (inst.op == IrOpcode::AddI32) {
                setValType(inst.result, ComputeValType::I32);
              } else {
                setValType(inst.result, ComputeValType::I64);
              }
            }
            break;
          case IrOpcode::AddF32:
          case IrOpcode::SubF32:
          case IrOpcode::MulF32:
          case IrOpcode::DivF32:
          case IrOpcode::NegF32:
          case IrOpcode::FmaF32:
          case IrOpcode::ConvertI32ToF32:
          case IrOpcode::ConvertI64ToF32:
          case IrOpcode::ConvertU64ToF32:
            if (inst.result != SsaNoValue) {
              setValType(inst.result, ComputeValType::F32);
            }
            break;
          case IrOpcode::Call:
            if (inst.result != SsaNoValue && lookupGpuMathCall(module, inst.imm).has_value()) {
              setValType(inst.result, ComputeValType::F32);
            }
            break;
          case IrOpcode::LoadIndirect:
            if (inst.operands.size() == 1 && inst.result != SsaNoValue) {
              auto ai = addrInfo.find(inst.operands[0]);
              if (ai != addrInfo.end()) {
                if (ai->second.isBufferBase) {
                  setValType(inst.result, ComputeValType::I32);
                } else if (ai->second.isBufferElem &&
                           ai->second.bufferParamIndex < info.params.size()) {
                  setValType(inst.result,
                             valueTypeFromIr(info.params[ai->second.bufferParamIndex].elemType));
                }
              }
            }
            break;
          case IrOpcode::CmpEqI32:
          case IrOpcode::CmpNeI32:
          case IrOpcode::CmpLtI32:
          case IrOpcode::CmpLeI32:
          case IrOpcode::CmpGtI32:
          case IrOpcode::CmpGeI32:
          case IrOpcode::CmpEqI64:
          case IrOpcode::CmpNeI64:
          case IrOpcode::CmpLtI64:
          case IrOpcode::CmpLeI64:
          case IrOpcode::CmpGtI64:
          case IrOpcode::CmpGeI64:
          case IrOpcode::CmpLtU64:
          case IrOpcode::CmpLeU64:
          case IrOpcode::CmpGtU64:
          case IrOpcode::CmpGeU64:
          case IrOpcode::CmpEqF32:
          case IrOpcode::CmpNeF32:
          case IrOpcode::CmpLtF32:
          case IrOpcode::CmpLeF32:
          case IrOpcode::CmpGtF32:
          case IrOpcode::CmpGeF32:
            if (inst.result != SsaNoValue) {
              setValType(inst.result, ComputeValType::Bool);
            }
            break;
          default:
            break;
          }
        }
      }
      if (!changed) {
        break;
      }
    }
    return true;
  }

  // Computes the 0-based buffer element index expression from a byte-offset expression.
  // In PrimeStruct Buffer<T> IR, slot 0 is count and slot 1+idx is element idx,
  // where each slot step is ComputeSlotBytes (16).
  bool resolveElemIndexFromOffset(const SsaValueId offsetId,
                                  const std::unordered_map<SsaValueId, std::string> &offsetExprs,
                                  std::string &indexOut) const {
    auto it = offsetExprs.find(offsetId);
    if (it == offsetExprs.end()) {
      return false;
    }
    indexOut = "int((long(" + it->second + ") / " + std::to_string(ComputeSlotBytes) + "l) - 1l)";
    return true;
  }

  bool emit() {
    if (!analyze()) {
      return false;
    }

    // Pre-scan for hardware ray-tracing calls so we can emit headers & accel bindings.
    for (const SsaBlock &block : fn.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::CallVoid &&
            isAccelIntersectFn(inst.imm)) {
          if (inst.operands.size() != 17) {
            return false;
          }
          auto aTri = addrInfo.find(inst.operands[0]);
          auto aOutF = addrInfo.find(inst.operands[11]);
          auto aOutI = addrInfo.find(inst.operands[15]);
          if (aTri == addrInfo.end() || !aTri->second.isBufferBase || aOutF == addrInfo.end() ||
              !aOutF->second.isBufferBase || aOutI == addrInfo.end() ||
              !aOutI->second.isBufferBase) {
            return false;
          }
          usesHardwareRaytracing = true;
          const uint32_t bi = aTri->second.bufferParamIndex;
          if (std::find(accelBufferParamIndices.begin(), accelBufferParamIndices.end(), bi) ==
              accelBufferParamIndices.end()) {
            accelBufferParamIndices.push_back(bi);
          }
        }
      }
    }

    out << "#include <metal_stdlib>\n";
    if (usesHardwareRaytracing) {
      out << "#include <metal_raytracing>\n";
    }
    out << "using namespace metal;\n\n";

    // Parameter struct holding buffer element counts and scalar arguments.
    out << "struct PsComputeParams {\n";
    for (size_t i = 0; i < info.params.size(); ++i) {
      if (info.params[i].kind == IrComputeParamKind::Buffer) {
        out << "  uint count_" << i << ";\n";
      } else {
        out << "  " << mslTypeStr(valueTypeFromIr(info.params[i].elemType)) << " scalar_" << i
            << ";\n";
      }
    }
    if (info.params.empty()) {
      out << "  uint _unused;\n";
    }
    out << "};\n\n";

    // Kernel signature.
    out << "kernel void ps_compute_main(\n";
    uint32_t bufferBindIndex = 0;
    for (size_t i = 0; i < info.params.size(); ++i) {
      if (info.params[i].kind == IrComputeParamKind::Buffer) {
        out << "    device " << mslElemTypeStr(info.params[i].elemType) << " *" << bufName(i)
            << " [[buffer(" << bufferBindIndex++ << ")]],\n";
      }
    }
    out << "    constant PsComputeParams &ps_params [[buffer(" << bufferBindIndex << ")]],\n";
    uint32_t accelBindIndex = bufferBindIndex + 1;
    for (const uint32_t bi : accelBufferParamIndices) {
      out << "    metal::raytracing::primitive_acceleration_structure ps_accel_" << bi
          << " [[buffer(" << accelBindIndex++ << ")]],\n";
    }
    out << "    uint3 ps_gid [[thread_position_in_grid]]) {\n";

    // Build structured superblocks and exact lexical scoping for values, locals, and block params.
    const ComputeMslSuperblockPlan plan = buildComputeMslSuperblockPlan(fn, addrInfo);

    auto defaultInitFor = [](ComputeValType t) -> const char * {
      return t == ComputeValType::F32 ? "0.0f" : (t == ComputeValType::Bool ? "false" : "0");
    };

    auto isEmitVal = [&](const SsaInstruction &inst) -> bool {
      if (inst.result == SsaNoValue) {
        return false;
      }
      if (inst.kind == SsaInstructionKind::Op &&
          (inst.op == IrOpcode::PushI32 || inst.op == IrOpcode::PushI64 ||
           inst.op == IrOpcode::PushF32 || inst.op == IrOpcode::Pop || inst.op == IrOpcode::Dup)) {
        return false;
      }
      const ComputeValType vt = typeOf(inst.result);
      return vt != ComputeValType::BufferPtr && vt != ComputeValType::BufferElemPtr &&
             vt != ComputeValType::Void;
    };

    // Group superblock-local `l_<slot>` declarations by superblock entry and emit
    // only cross-superblock locals at function scope.
    std::vector<std::vector<uint64_t>> sbLocals(fn.blocks.size());
    std::vector<uint64_t> sortedLocals;
    sortedLocals.reserve(localTypes.size());
    for (const auto &[slot, _] : localTypes) {
      sortedLocals.push_back(slot);
    }
    std::sort(sortedLocals.begin(), sortedLocals.end());
    size_t fnLocalCount = 0;
    size_t totalLocalCount = 0;
    for (const uint64_t slot : sortedLocals) {
      if (localAddrInfo.contains(slot)) {
        continue;
      }
      const ComputeValType lt = localTypes[slot];
      if (lt == ComputeValType::BufferPtr || lt == ComputeValType::BufferElemPtr ||
          lt == ComputeValType::Void) {
        continue;
      }
      const auto scopeIt = plan.localScope.find(slot);
      if (scopeIt == plan.localScope.end()) {
        continue; // unused in reachable blocks
      }
      ++totalLocalCount;
      if (scopeIt->second == ComputeMslSuperblockPlan::kCrossSuperblockScope) {
        ++fnLocalCount;
        out << "  " << mslTypeStr(lt) << " " << localName(slot) << " = " << defaultInitFor(lt)
            << ";\n";
      } else {
        sbLocals[scopeIt->second].push_back(slot);
      }
    }

    // Group superblock-local `bp_<b>_<p>` declarations by superblock entry and emit
    // only cross-superblock block params at function scope.
    std::vector<std::vector<std::pair<size_t, size_t>>> sbBlockParams(fn.blocks.size());
    size_t fnBpCount = 0;
    size_t totalBpCount = 0;
    for (size_t b = 1; b < fn.blocks.size(); ++b) {
      if (plan.reachable[b] == 0) {
        continue;
      }
      const size_t bpScope = plan.blockParamScope[b];
      for (size_t p = 0; p < fn.blocks[b].params.size(); ++p) {
        const SsaValueId pid = fn.blocks[b].params[p];
        const ComputeValType pt = typeOf(pid);
        ++totalBpCount;
        if (bpScope == ComputeMslSuperblockPlan::kCrossSuperblockScope ||
            bpScope == ComputeMslSuperblockPlan::kNoBlock) {
          ++fnBpCount;
          out << "  " << mslTypeStr(pt) << " " << blockParamName(static_cast<SsaBlockId>(b), p)
              << " = " << defaultInitFor(pt) << ";\n";
        } else {
          sbBlockParams[bpScope].push_back({b, p});
        }
      }
    }

    // Declare only cross-superblock SSA value registers at function scope so
    // values stay local inside their superblock and Metal can keep them in registers.
    std::vector<uint8_t> isEmittedVal(fn.values.size(), 0);
    size_t fnScopeValCount = 0;
    size_t totalValCount = 0;
    for (const size_t b : plan.rpoOrder) {
      for (const SsaInstruction &inst : fn.blocks[b].instructions) {
        if (!isEmitVal(inst)) {
          continue;
        }
        isEmittedVal[inst.result] = 1;
        ++totalValCount;
        if (!plan.isCrossSuperblock(inst.result)) {
          continue;
        }
        const ComputeValType vt = typeOf(inst.result);
        ++fnScopeValCount;
        out << "  " << mslTypeStr(vt) << " " << valName(inst.result) << " = " << defaultInitFor(vt)
            << ";\n";
      }
    }
    if (const char *dbg = std::getenv("PRIMESTRUCT_GPU_DEBUG"); dbg != nullptr && dbg[0] == '1') {
      std::fprintf(stderr,
                   "[primestruct-gpu-msl] %s: blocks=%zu superblocks=%zu fn_scope_vals=%zu/%zu "
                   "fn_locals=%zu/%zu fn_bp=%zu/%zu\n",
                   fn.name.c_str(),
                   fn.blocks.size(),
                   plan.superblockEntries.size(),
                   fnScopeValCount,
                   totalValCount,
                   fnLocalCount,
                   totalLocalCount,
                   fnBpCount,
                   totalBpCount);
    }

    // Track per-value element index expressions for resolved buffer pointers.
    std::unordered_map<SsaValueId, std::string> elemIdxExprs;
    std::unordered_map<SsaValueId, uint32_t> elemBufIdx;
    std::unordered_map<SsaValueId, std::string> rawExprs;

    auto emitValAssign = [&](const std::string &pad, SsaValueId id, const std::string &rhs) {
      if (plan.isCrossSuperblock(id) || plan.isSuperblockScoped(id)) {
        out << pad << valName(id) << " = " << rhs << ";\n";
      } else {
        out << pad << "const " << mslTypeStr(typeOf(id)) << " " << valName(id) << " = " << rhs
            << ";\n";
      }
      rawExprs[id] = valName(id);
    };

    auto getOperand = [&](SsaValueId id, ComputeValType targetType) -> std::string {
      if (auto ci = constInfo.find(id); ci != constInfo.end() && ci->second.known) {
        if (targetType == ComputeValType::F32) {
          const float f = std::bit_cast<float>(static_cast<uint32_t>(ci->second.bits));
          return formatMslFloat(f);
        }
        if (targetType == ComputeValType::Bool) {
          return (ci->second.bits != 0) ? "true" : "false";
        }
        if (targetType == ComputeValType::I64) {
          return std::to_string(static_cast<int64_t>(ci->second.bits)) + "l";
        }
        if (targetType == ComputeValType::U64) {
          return std::to_string(ci->second.bits) + "ul";
        }
        return std::to_string(static_cast<int32_t>(static_cast<uint32_t>(ci->second.bits)));
      }
      if (auto it = valExpr.find(id); it != valExpr.end()) {
        return castValue(it->second, typeOf(id), targetType);
      }
      if (auto it = rawExprs.find(id); it != rawExprs.end()) {
        return castValue(it->second, typeOf(id), targetType);
      }
      return castValue(valName(id), typeOf(id), targetType);
    };

    auto emitJumpArgs =
        [&](const std::string &pad, SsaBlockId target, const std::vector<SsaValueId> &args) {
          if (target >= fn.blocks.size()) {
            return;
          }
          const SsaBlock &targetBlock = fn.blocks[target];
          const size_t n = std::min(targetBlock.params.size(), args.size());
          for (size_t p = 0; p < n; ++p) {
            const ComputeValType pt = typeOf(targetBlock.params[p]);
            out << pad << blockParamName(target, p) << " = " << getOperand(args[p], pt) << ";\n";
          }
        };

    auto emitBlockInstructions = [&](const std::string &pad, size_t b) -> bool {
      const SsaBlock &block = fn.blocks[b];
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind == SsaInstructionKind::Cast && inst.operands.size() == 1 &&
            inst.result != SsaNoValue) {
          const SsaValueId src = inst.operands[0];
          if (auto ai = addrInfo.find(src); ai != addrInfo.end()) {
            addrInfo[inst.result] = ai->second;
            if (auto ei = elemIdxExprs.find(src); ei != elemIdxExprs.end()) {
              elemIdxExprs[inst.result] = ei->second;
              elemBufIdx[inst.result] = elemBufIdx[src];
            }
            continue;
          }
          const ComputeValType dt = typeOf(inst.result);
          emitValAssign(pad, inst.result, getOperand(src, dt));
          continue;
        }
        if (inst.kind != SsaInstructionKind::Op) {
          continue;
        }
        const IrOpcode op = inst.op;
        switch (op) {
        case IrOpcode::PushI32:
          if (inst.result != SsaNoValue) {
            rawExprs[inst.result] =
                std::to_string(static_cast<int32_t>(static_cast<uint32_t>(inst.imm)));
          }
          break;
        case IrOpcode::PushI64:
          if (inst.result != SsaNoValue) {
            rawExprs[inst.result] = std::to_string(static_cast<int64_t>(inst.imm)) + "l";
          }
          break;
        case IrOpcode::PushF32:
          if (inst.result != SsaNoValue) {
            rawExprs[inst.result] =
                formatMslFloat(std::bit_cast<float>(static_cast<uint32_t>(inst.imm)));
          }
          break;
        case IrOpcode::StoreLocal:
          if (inst.operands.size() == 1) {
            if (localAddrInfo.contains(inst.imm)) {
              break;
            }
            const ComputeValType lt = localTypes[inst.imm];
            if (lt == ComputeValType::BufferPtr || lt == ComputeValType::BufferElemPtr ||
                lt == ComputeValType::Void) {
              break;
            }
            out << pad << localName(inst.imm) << " = " << getOperand(inst.operands[0], lt) << ";\n";
          }
          break;
        case IrOpcode::LoadLocal:
          if (inst.result != SsaNoValue) {
            if (auto la = localAddrInfo.find(inst.imm); la != localAddrInfo.end()) {
              addrInfo[inst.result] = la->second;
              break;
            }
            emitValAssign(pad, inst.result, localName(inst.imm));
          }
          break;
        case IrOpcode::AddI64:
        case IrOpcode::AddI32: {
          if (inst.operands.size() != 2 || inst.result == SsaNoValue) {
            break;
          }
          auto a0 = addrInfo.find(inst.operands[0]);
          auto a1 = addrInfo.find(inst.operands[1]);
          if (a0 != addrInfo.end() && a0->second.isBufferBase) {
            std::string idx;
            if (!resolveElemIndexFromOffset(inst.operands[1], rawExprs, idx)) {
              return false;
            }
            elemIdxExprs[inst.result] = idx;
            elemBufIdx[inst.result] = a0->second.bufferParamIndex;
            break;
          }
          if (a1 != addrInfo.end() && a1->second.isBufferBase) {
            std::string idx;
            if (!resolveElemIndexFromOffset(inst.operands[0], rawExprs, idx)) {
              return false;
            }
            elemIdxExprs[inst.result] = idx;
            elemBufIdx[inst.result] = a1->second.bufferParamIndex;
            break;
          }
          const ComputeValType rt =
              op == IrOpcode::AddI32 ? ComputeValType::I32 : ComputeValType::I64;
          emitValAssign(pad,
                        inst.result,
                        getOperand(inst.operands[0], rt) + " + " +
                            getOperand(inst.operands[1], rt));
          break;
        }
        case IrOpcode::SubI32:
        case IrOpcode::MulI32:
        case IrOpcode::DivI32:
        case IrOpcode::SubI64:
        case IrOpcode::MulI64:
        case IrOpcode::DivI64: {
          if (inst.operands.size() != 2 || inst.result == SsaNoValue) {
            break;
          }
          const bool is64 =
              (op == IrOpcode::SubI64 || op == IrOpcode::MulI64 || op == IrOpcode::DivI64);
          const ComputeValType rt = is64 ? ComputeValType::I64 : ComputeValType::I32;
          const char *sym =
              (op == IrOpcode::SubI32 || op == IrOpcode::SubI64)
                  ? " - "
                  : ((op == IrOpcode::MulI32 || op == IrOpcode::MulI64) ? " * " : " / ");
          emitValAssign(pad,
                        inst.result,
                        getOperand(inst.operands[0], rt) + sym + getOperand(inst.operands[1], rt));
          break;
        }
        case IrOpcode::NegI32:
        case IrOpcode::NegI64: {
          if (inst.operands.size() != 1 || inst.result == SsaNoValue) {
            break;
          }
          const ComputeValType rt =
              op == IrOpcode::NegI64 ? ComputeValType::I64 : ComputeValType::I32;
          emitValAssign(pad, inst.result, "-" + getOperand(inst.operands[0], rt));
          break;
        }
        case IrOpcode::AddF32:
        case IrOpcode::SubF32:
        case IrOpcode::MulF32:
        case IrOpcode::DivF32: {
          if (inst.operands.size() != 2 || inst.result == SsaNoValue) {
            break;
          }
          const char *sym =
              op == IrOpcode::AddF32
                  ? " + "
                  : (op == IrOpcode::SubF32 ? " - " : (op == IrOpcode::MulF32 ? " * " : " / "));
          emitValAssign(pad,
                        inst.result,
                        getOperand(inst.operands[0], ComputeValType::F32) + sym +
                            getOperand(inst.operands[1], ComputeValType::F32));
          break;
        }
        case IrOpcode::NegF32:
          if (inst.operands.size() == 1 && inst.result != SsaNoValue) {
            emitValAssign(
                pad, inst.result, "-" + getOperand(inst.operands[0], ComputeValType::F32));
          }
          break;
        case IrOpcode::AndI32:
        case IrOpcode::OrI32:
        case IrOpcode::XorI32:
        case IrOpcode::ShlI32:
        case IrOpcode::ShrI32: {
          if (inst.operands.size() != 2 || inst.result == SsaNoValue) {
            break;
          }
          const char *sym =
              op == IrOpcode::AndI32
                  ? " & "
                  : (op == IrOpcode::OrI32
                         ? " | "
                         : (op == IrOpcode::XorI32 ? " ^ "
                                                   : (op == IrOpcode::ShlI32 ? " << " : " >> ")));
          emitValAssign(pad,
                        inst.result,
                        getOperand(inst.operands[0], ComputeValType::I32) + sym +
                            getOperand(inst.operands[1], ComputeValType::I32));
          break;
        }
        case IrOpcode::AndI64:
        case IrOpcode::OrI64:
        case IrOpcode::XorI64:
        case IrOpcode::ShlI64:
        case IrOpcode::ShrI64:
        case IrOpcode::ShrU64: {
          if (inst.operands.size() != 2 || inst.result == SsaNoValue) {
            break;
          }
          if (op == IrOpcode::ShrU64) {
            emitValAssign(pad,
                          inst.result,
                          "long(ulong(" + getOperand(inst.operands[0], ComputeValType::I64) +
                              ") >> (uint(" + getOperand(inst.operands[1], ComputeValType::I64) +
                              ") & 63u))");
          } else {
            const char *sym =
                op == IrOpcode::AndI64
                    ? " & "
                    : (op == IrOpcode::OrI64
                           ? " | "
                           : (op == IrOpcode::XorI64 ? " ^ "
                                                     : (op == IrOpcode::ShlI64 ? " << " : " >> ")));
            if (op == IrOpcode::ShlI64 || op == IrOpcode::ShrI64) {
              emitValAssign(pad,
                            inst.result,
                            getOperand(inst.operands[0], ComputeValType::I64) + sym + "(long(" +
                                getOperand(inst.operands[1], ComputeValType::I64) + ") & 63l)");
            } else {
              emitValAssign(pad,
                            inst.result,
                            getOperand(inst.operands[0], ComputeValType::I64) + sym +
                                getOperand(inst.operands[1], ComputeValType::I64));
            }
          }
          break;
        }
        case IrOpcode::FmaF32:
          if (inst.operands.size() == 3 && inst.result != SsaNoValue) {
            emitValAssign(pad,
                          inst.result,
                          "fma(" + getOperand(inst.operands[0], ComputeValType::F32) + ", " +
                              getOperand(inst.operands[1], ComputeValType::F32) + ", " +
                              getOperand(inst.operands[2], ComputeValType::F32) + ")");
          }
          break;
        case IrOpcode::ConvertI32ToF32:
        case IrOpcode::ConvertI64ToF32:
        case IrOpcode::ConvertU64ToF32:
          if (inst.operands.size() == 1 && inst.result != SsaNoValue) {
            const ComputeValType srcT =
                op == IrOpcode::ConvertI32ToF32
                    ? ComputeValType::I32
                    : (op == IrOpcode::ConvertI64ToF32 ? ComputeValType::I64 : ComputeValType::U64);
            emitValAssign(pad, inst.result, "float(" + getOperand(inst.operands[0], srcT) + ")");
          }
          break;
        case IrOpcode::ConvertF32ToI32:
          if (inst.operands.size() == 1 && inst.result != SsaNoValue) {
            emitValAssign(
                pad, inst.result, "int(" + getOperand(inst.operands[0], ComputeValType::F32) + ")");
          }
          break;
        case IrOpcode::CmpEqI32:
        case IrOpcode::CmpNeI32:
        case IrOpcode::CmpLtI32:
        case IrOpcode::CmpLeI32:
        case IrOpcode::CmpGtI32:
        case IrOpcode::CmpGeI32:
        case IrOpcode::CmpEqI64:
        case IrOpcode::CmpNeI64:
        case IrOpcode::CmpLtI64:
        case IrOpcode::CmpLeI64:
        case IrOpcode::CmpGtI64:
        case IrOpcode::CmpGeI64:
        case IrOpcode::CmpEqF32:
        case IrOpcode::CmpNeF32:
        case IrOpcode::CmpLtF32:
        case IrOpcode::CmpLeF32:
        case IrOpcode::CmpGtF32:
        case IrOpcode::CmpGeF32: {
          if (inst.operands.size() != 2 || inst.result == SsaNoValue) {
            break;
          }
          ComputeValType ct = ComputeValType::I32;
          const char *sym = " == ";
          if (op >= IrOpcode::CmpEqI64 && op <= IrOpcode::CmpGeI64) {
            ct = ComputeValType::I64;
          } else if (op >= IrOpcode::CmpEqF32 && op <= IrOpcode::CmpGeF32) {
            ct = ComputeValType::F32;
          }
          switch (op) {
          case IrOpcode::CmpEqI32:
          case IrOpcode::CmpEqI64:
          case IrOpcode::CmpEqF32:
            sym = " == ";
            break;
          case IrOpcode::CmpNeI32:
          case IrOpcode::CmpNeI64:
          case IrOpcode::CmpNeF32:
            sym = " != ";
            break;
          case IrOpcode::CmpLtI32:
          case IrOpcode::CmpLtI64:
          case IrOpcode::CmpLtF32:
            sym = " < ";
            break;
          case IrOpcode::CmpLeI32:
          case IrOpcode::CmpLeI64:
          case IrOpcode::CmpLeF32:
            sym = " <= ";
            break;
          case IrOpcode::CmpGtI32:
          case IrOpcode::CmpGtI64:
          case IrOpcode::CmpGtF32:
            sym = " > ";
            break;
          default:
            sym = " >= ";
            break;
          }
          emitValAssign(pad,
                        inst.result,
                        "(" + getOperand(inst.operands[0], ct) + sym +
                            getOperand(inst.operands[1], ct) + ")");
          break;
        }
        case IrOpcode::LoadIndirect: {
          if (inst.operands.size() != 1 || inst.result == SsaNoValue) {
            return false;
          }
          const SsaValueId addrId = inst.operands[0];
          if (auto ei = elemIdxExprs.find(addrId); ei != elemIdxExprs.end()) {
            const uint32_t bi = elemBufIdx[addrId];
            const ComputeValType et = valueTypeFromIr(info.params[bi].elemType);
            const std::string zero = (et == ComputeValType::F32) ? "0.0f" : "0";
            emitValAssign(pad,
                          inst.result,
                          "(uint(" + ei->second + ") < " + bufCountName(bi) + ") ? " + bufName(bi) +
                              "[uint(" + ei->second + ")] : " + zero);
            break;
          }
          if (auto ai = addrInfo.find(addrId); ai != addrInfo.end() && ai->second.isBufferBase) {
            const uint32_t bi = ai->second.bufferParamIndex;
            emitValAssign(pad, inst.result, "int(" + bufCountName(bi) + ")");
            break;
          }
          return false;
        }
        case IrOpcode::StoreIndirect: {
          if (inst.operands.size() != 2) {
            return false;
          }
          const SsaValueId addrId = inst.operands[0];
          if (auto ei = elemIdxExprs.find(addrId); ei != elemIdxExprs.end()) {
            const uint32_t bi = elemBufIdx[addrId];
            markBufferWritten(bi);
            const ComputeValType et = valueTypeFromIr(info.params[bi].elemType);
            out << pad << "if (uint(" << ei->second << ") < " << bufCountName(bi) << ") { "
                << bufName(bi) << "[uint(" << ei->second
                << ")] = " << getOperand(inst.operands[1], et) << "; }\n";
            break;
          }
          return false;
        }
        case IrOpcode::Call: {
          if (inst.result != SsaNoValue) {
            if (const auto gpuMath = lookupGpuMathCall(module, inst.imm)) {
              if (inst.operands.size() == gpuMath->arity) {
                std::vector<std::string> args;
                args.reserve(inst.operands.size());
                for (const SsaValueId opId : inst.operands) {
                  args.push_back(getOperand(opId, ComputeValType::F32));
                }
                emitValAssign(pad,
                              inst.result,
                              castValue(formatGpuMathMslCall(*gpuMath, args),
                                        ComputeValType::F32,
                                        typeOf(inst.result)));
                break;
              }
            }
          }
          if (const char *dbg = std::getenv("PRIMESTRUCT_GPU_DEBUG");
              dbg != nullptr && dbg[0] == '1') {
            std::fprintf(stderr,
                         "[primestruct-gpu-msl] unsupported Call imm=%llu in %s\n",
                         static_cast<unsigned long long>(inst.imm),
                         fn.name.c_str());
          }
          return false;
        }
        case IrOpcode::CallVoid: {
          if (isAccelIntersectFn(inst.imm) && inst.operands.size() == 17) {
            const uint32_t triBi = addrInfo.at(inst.operands[0]).bufferParamIndex;
            const uint32_t outFBi = addrInfo.at(inst.operands[11]).bufferParamIndex;
            const uint32_t outIBi = addrInfo.at(inst.operands[15]).bufferParamIndex;
            markBufferWritten(outFBi);
            markBufferWritten(outIBi);
            auto fArg = [&](size_t idx) {
              return getOperand(inst.operands[idx], ComputeValType::F32);
            };
            auto iArg = [&](size_t idx) {
              return getOperand(inst.operands[idx], ComputeValType::I32);
            };
            out << pad << "{\n"
                << pad << "  int _tc = " << iArg(1) << ";\n"
                << pad << "  float _tmin = " << fArg(8) << ", _tmax = " << fArg(9) << ";\n"
                << pad << "  int _any = " << iArg(10) << ";\n"
                << pad << "  float _bestT = _tmax, _bestU = 0.0f, _bestV = 0.0f;\n"
                << pad << "  int _bestPrim = (_any != 0) ? 0 : -1;\n"
                << pad << "  if (_tc > 0 && _tmax > _tmin) {\n"
                << pad << "    metal::raytracing::ray _ray(float3(" << fArg(2) << ", " << fArg(3)
                << ", " << fArg(4) << "), float3(" << fArg(5) << ", " << fArg(6) << ", " << fArg(7)
                << "), _tmin, _tmax);\n"
                << pad
                << "    metal::raytracing::intersector<metal::raytracing::triangle_data> _inter;\n"
                << pad << "    _inter.accept_any_intersection(_any != 0);\n"
                << pad << "    auto _hit = _inter.intersect(_ray, ps_accel_" << triBi << ");\n"
                << pad << "    if (_hit.type != metal::raytracing::intersection_type::none) {\n"
                << pad << "      if (_any != 0) {\n"
                << pad << "        _bestPrim = 1;\n"
                << pad << "      } else {\n"
                << pad << "        _bestT = _hit.distance;\n"
                << pad << "        _bestU = _hit.triangle_barycentric_coord.x;\n"
                << pad << "        _bestV = _hit.triangle_barycentric_coord.y;\n"
                << pad << "        _bestPrim = int(_hit.primitive_id);\n"
                << pad << "      }\n"
                << pad << "    }\n"
                << pad << "  }\n"
                << pad << "  if (_any == 0) {\n"
                << pad << "    int _it = " << iArg(12) << ", _iu = " << iArg(13)
                << ", _iv = " << iArg(14) << ";\n"
                << pad << "    if (uint(_it) < " << bufCountName(outFBi) << ") { "
                << bufName(outFBi) << "[uint(_it)] = _bestT; }\n"
                << pad << "    if (uint(_iu) < " << bufCountName(outFBi) << ") { "
                << bufName(outFBi) << "[uint(_iu)] = _bestU; }\n"
                << pad << "    if (uint(_iv) < " << bufCountName(outFBi) << ") { "
                << bufName(outFBi) << "[uint(_iv)] = _bestV; }\n"
                << pad << "  }\n"
                << pad << "  int _ip = " << iArg(16) << ";\n"
                << pad << "  if (uint(_ip) < " << bufCountName(outIBi) << ") { " << bufName(outIBi)
                << "[uint(_ip)] = _bestPrim; }\n"
                << pad << "}\n";
            break;
          }
          bool isFloat = false;
          if (isAtomicAddFn(inst.imm, isFloat) && inst.operands.size() == 3) {
            auto ai = addrInfo.find(inst.operands[0]);
            if (ai == addrInfo.end() || !ai->second.isBufferBase) {
              if (const char *dbg = std::getenv("PRIMESTRUCT_GPU_DEBUG");
                  dbg != nullptr && dbg[0] == '1') {
                std::fprintf(stderr,
                             "[primestruct-gpu-msl] atomic_add missing buffer base in %s\n",
                             fn.name.c_str());
              }
              return false;
            }
            const uint32_t bi = ai->second.bufferParamIndex;
            markBufferWritten(bi);
            const std::string idxExpr = getOperand(inst.operands[1], ComputeValType::I32);
            const std::string deltaExpr =
                getOperand(inst.operands[2], isFloat ? ComputeValType::F32 : ComputeValType::I32);
            out << pad << "if (uint(" << idxExpr << ") < " << bufCountName(bi) << ") {\n"
                << pad << "  atomic_fetch_add_explicit(reinterpret_cast<device "
                << (isFloat ? "atomic_float" : "atomic_int") << " *>(&" << bufName(bi) << "[uint("
                << idxExpr << ")]), " << deltaExpr << ", memory_order_relaxed);\n"
                << pad << "}\n";
            break;
          }
          return false;
        }
        case IrOpcode::SextI32:
          if (inst.operands.size() == 1 && inst.result != SsaNoValue) {
            emitValAssign(
                pad,
                inst.result,
                castValue("long(int(" + getOperand(inst.operands[0], ComputeValType::I32) + "))",
                          ComputeValType::I64,
                          typeOf(inst.result)));
          }
          break;
        case IrOpcode::ZextU8:
          if (inst.operands.size() == 1 && inst.result != SsaNoValue) {
            emitValAssign(pad,
                          inst.result,
                          castValue("long(ulong(uchar(" +
                                        getOperand(inst.operands[0], ComputeValType::I32) + ")))",
                                    ComputeValType::I64,
                                    typeOf(inst.result)));
          }
          break;
        case IrOpcode::Pop:
        case IrOpcode::Dup:
          break;
        default:
          if (const char *dbg = std::getenv("PRIMESTRUCT_GPU_DEBUG");
              dbg != nullptr && dbg[0] == '1') {
            std::fprintf(stderr,
                         "[primestruct-gpu-msl] unsupported op=%d in %s\n",
                         static_cast<int>(op),
                         fn.name.c_str());
          }
          return false;
        }
      }
      return true;
    };

    auto emitNodes = [&](auto &self, const std::vector<size_t> &nodeList, int indent) -> bool {
      const std::string pad(static_cast<size_t>(indent), ' ');
      for (const size_t ni : nodeList) {
        const RegionNode &node = plan.nodes[ni];
        switch (node.kind) {
        case RegionNodeKind::Block:
          if (!emitBlockInstructions(pad, node.blockId)) {
            return false;
          }
          break;
        case RegionNodeKind::JumpArgs: {
          const auto &term = fn.blocks[node.srcBlock].terminator;
          const auto &args = node.useFalseArm ? term.onFalse.args : term.onTrue.args;
          emitJumpArgs(pad, static_cast<SsaBlockId>(node.blockId), args);
          break;
        }
        case RegionNodeKind::IfElse: {
          const std::string cond =
              getOperand(fn.blocks[node.blockId].terminator.value, ComputeValType::Bool);
          out << pad << "if (" << (node.negateCond ? ("!(" + cond + ")") : cond) << ") {\n";
          if (!self(self, node.thenNodes, indent + 2)) {
            return false;
          }
          if (!node.elseNodes.empty()) {
            out << pad << "} else {\n";
            if (!self(self, node.elseNodes, indent + 2)) {
              return false;
            }
          }
          out << pad << "}\n";
          break;
        }
        case RegionNodeKind::SwitchJump:
          out << pad << "_ps_bb = " << node.blockId << "u;\n" << pad << "continue;\n";
          break;
        case RegionNodeKind::Return:
          out << pad << "return;\n";
          break;
        }
      }
      return true;
    };

    out << "  uint _ps_bb = 0u;\n"
        << "  for (;;) {\n"
        << "    switch (_ps_bb) {\n";

    for (const size_t sbEntry : plan.superblockEntries) {
      out << "    case " << sbEntry << "u: {\n";
      for (const uint64_t slot : sbLocals[sbEntry]) {
        const ComputeValType lt = localTypes[slot];
        out << "      " << mslTypeStr(lt) << " " << localName(slot) << " = " << defaultInitFor(lt)
            << ";\n";
      }
      for (const auto &[b, p] : sbBlockParams[sbEntry]) {
        const ComputeValType pt = typeOf(fn.blocks[b].params[p]);
        out << "      " << mslTypeStr(pt) << " " << blockParamName(static_cast<SsaBlockId>(b), p)
            << " = " << defaultInitFor(pt) << ";\n";
      }
      for (const SsaValueId vid : plan.superblockScopedValues[sbEntry]) {
        if (vid >= isEmittedVal.size() || isEmittedVal[vid] == 0) {
          continue;
        }
        const ComputeValType vt = typeOf(vid);
        out << "      " << mslTypeStr(vt) << " " << valName(vid) << " = " << defaultInitFor(vt)
            << ";\n";
      }
      if (!emitNodes(emitNodes, plan.superblockRoots[sbEntry], 6)) {
        return false;
      }
      out << "    }\n";
    }

    out << "    default: return;\n"
        << "    }\n"
        << "  }\n"
        << "}\n";
    return true;
  }
};

} // namespace

bool tryEmitComputeMslSource(const SsaModule &module,
                             size_t fnIndex,
                             std::string &mslOut,
                             ComputeMslInfo *infoOut) {
  mslOut.clear();
  if (infoOut != nullptr) {
    *infoOut = ComputeMslInfo{};
  }
  if (fnIndex >= module.functions.size()) {
    return false;
  }
  const SsaFunction &fn = module.functions[fnIndex];
  if (!fn.computeInfo.isCompute) {
    return false;
  }
  ComputeMslEmitter emitter(module, fn);
  if (!emitter.emit()) {
    return false;
  }
  mslOut = emitter.out.str();
  if (infoOut != nullptr) {
    infoOut->usesHardwareRaytracing = emitter.usesHardwareRaytracing;
    infoOut->accelBufferParamIndices = emitter.accelBufferParamIndices;
    std::sort(emitter.writtenBufferParamIndices.begin(), emitter.writtenBufferParamIndices.end());
    infoOut->writtenBufferParamIndices = emitter.writtenBufferParamIndices;
  }
  return true;
}

} // namespace primec::optcpp
