#include "IrToOptCppShaderMslDirectAnalysis.h"

#include "primec/ir/IrOpcodeTable.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::optcpp::msldirect {

MslRegType toMslRegType(SsaType t) {
  switch (t) {
  case SsaType::F32:
  case SsaType::F64:
    return MslRegType::Float;
  case SsaType::I32:
    return MslRegType::Int;
  case SsaType::U8:
    return MslRegType::Uint;
  case SsaType::I64:
    return MslRegType::Long;
  case SsaType::U64:
    return MslRegType::Ulong;
  case SsaType::Bool:
    return MslRegType::Bool;
  case SsaType::Void:
  case SsaType::Ptr:
  default:
    return MslRegType::Void;
  }
}

const char *mslTypeName(MslRegType t) {
  switch (t) {
  case MslRegType::Float:
    return "float";
  case MslRegType::Int:
    return "int";
  case MslRegType::Uint:
    return "uint";
  case MslRegType::Long:
    return "long";
  case MslRegType::Ulong:
    return "ulong";
  case MslRegType::Bool:
    return "bool";
  case MslRegType::Void:
  default:
    return "void";
  }
}

const char *mslZeroLiteral(MslRegType t) {
  switch (t) {
  case MslRegType::Float:
    return "0.0f";
  case MslRegType::Int:
    return "0";
  case MslRegType::Uint:
    return "0u";
  case MslRegType::Long:
    return "0l";
  case MslRegType::Ulong:
    return "0ul";
  case MslRegType::Bool:
    return "false";
  case MslRegType::Void:
  default:
    return "0";
  }
}


bool isScalarSsaType(SsaType t) {
  return toMslRegType(t) != MslRegType::Void;
}

bool isSupportedWordKind(uint64_t imm, IrForeignValueKind &kindOut, uint32_t &bytesOut) {
  const auto kind = static_cast<IrForeignValueKind>(imm);
  if (kind == IrForeignValueKind::F32 || kind == IrForeignValueKind::I32 ||
      kind == IrForeignValueKind::U32) {
    kindOut = kind;
    bytesOut = 4u;
    return true;
  }
  if (kind == IrForeignValueKind::U64 || kind == IrForeignValueKind::I64) {
    kindOut = kind;
    bytesOut = 8u;
    return true;
  }
  return false;
}

MslRegType regTypeOfWordKind(IrForeignValueKind kind) {
  switch (kind) {
  case IrForeignValueKind::F32:
    return MslRegType::Float;
  case IrForeignValueKind::I32:
    return MslRegType::Int;
  case IrForeignValueKind::I64:
    return MslRegType::Long;
  case IrForeignValueKind::U64:
    return MslRegType::Ulong;
  case IrForeignValueKind::U32:
  default:
    return MslRegType::Uint;
  }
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


namespace {

void mergePtr(PtrOrigin &dst, const PtrOrigin &src) {
  if (src.kind == PtrBaseKind::Unknown) {
    return;
  }
  if (dst.kind == PtrBaseKind::Unknown) {
    dst = src;
    return;
  }
  if (!dst.sameBase(src)) {
    dst.kind = PtrBaseKind::Conflicted;
  }
}

void mergeConstInt(ConstInt &dst, int64_t val) {
  if (dst.conflicted) {
    return;
  }
  if (!dst.known) {
    dst.known = true;
    dst.value = val;
    return;
  }
  if (dst.value != val) {
    dst.known = false;
    dst.conflicted = true;
  }
}

void mergeConstInt(ConstInt &dst, const ConstInt &src) {
  if (src.conflicted) {
    dst.known = false;
    dst.conflicted = true;
    return;
  }
  if (src.known) {
    mergeConstInt(dst, src.value);
  }
}

} // namespace

void EntryAnalysis::recordPromoted(uint64_t slot, uint32_t wordIdx, MslRegType type) {
  PromotedByteKey key{slot, wordIdx};
  auto it = promotedRegs.find(key);
  if (it == promotedRegs.end()) {
    promotedRegs.emplace(key, type);
    promotedOrder.push_back(key);
  } else if (it->second != type) {
    it->second = MslRegType::Uint;
  }
}

bool isSupportedScalarOp(IrOpcode op) {
  switch (op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF32:
  case IrOpcode::PushF64:
  case IrOpcode::LoadLocal:
  case IrOpcode::StoreLocal:
  case IrOpcode::AddI32:
  case IrOpcode::SubI32:
  case IrOpcode::MulI32:
  case IrOpcode::DivI32:
  case IrOpcode::NegI32:
  case IrOpcode::AndI32:
  case IrOpcode::OrI32:
  case IrOpcode::XorI32:
  case IrOpcode::ShlI32:
  case IrOpcode::ShrI32:
  case IrOpcode::AddI64:
  case IrOpcode::SubI64:
  case IrOpcode::MulI64:
  case IrOpcode::DivI64:
  case IrOpcode::DivU64:
  case IrOpcode::NegI64:
  case IrOpcode::SextI32:
  case IrOpcode::ZextU8:
  case IrOpcode::AndI64:
  case IrOpcode::OrI64:
  case IrOpcode::XorI64:
  case IrOpcode::ShlI64:
  case IrOpcode::ShrI64:
  case IrOpcode::ShrU64:
  case IrOpcode::AddF32:
  case IrOpcode::AddF64:
  case IrOpcode::SubF32:
  case IrOpcode::SubF64:
  case IrOpcode::MulF32:
  case IrOpcode::MulF64:
  case IrOpcode::DivF32:
  case IrOpcode::DivF64:
  case IrOpcode::NegF32:
  case IrOpcode::NegF64:
  case IrOpcode::FmaF32:
  case IrOpcode::FmaF64:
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
  case IrOpcode::CmpEqF64:
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpNeF64:
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLtF64:
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpLeF64:
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGtF64:
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpGeF64:
  case IrOpcode::ConvertI32ToF32:
  case IrOpcode::ConvertI32ToF64:
  case IrOpcode::ConvertI64ToF32:
  case IrOpcode::ConvertI64ToF64:
  case IrOpcode::ConvertU64ToF32:
  case IrOpcode::ConvertU64ToF64:
  case IrOpcode::ConvertF32ToI32:
  case IrOpcode::ConvertF64ToI32:
  case IrOpcode::ConvertF32ToI64:
  case IrOpcode::ConvertF64ToI64:
  case IrOpcode::ConvertF32ToU64:
  case IrOpcode::ConvertF64ToU64:
  case IrOpcode::ConvertF32ToF64:
  case IrOpcode::ConvertF64ToF32:
  case IrOpcode::Call:
  case IrOpcode::CallVoid:
  case IrOpcode::Dup:
  case IrOpcode::Pop:
  case IrOpcode::ReturnVoid:
  case IrOpcode::ReturnI32:
  case IrOpcode::ReturnI64:
  case IrOpcode::ReturnF32:
  case IrOpcode::ReturnF64:
    return true;
  default:
    return false;
  }
}

bool isScalarHelperEligible(const SsaModule &module,
                            size_t fnIdx,
                            std::unordered_set<size_t> &visiting,
                            std::unordered_set<size_t> &eligible,
                            std::unordered_set<size_t> &ineligible) {
  if (eligible.count(fnIdx)) {
    return true;
  }
  if (ineligible.count(fnIdx) || fnIdx >= module.functions.size()) {
    return false;
  }
  if (visiting.count(fnIdx)) {
    // Allow direct recursion conservatively? Bail out for simplicity.
    return false;
  }
  const SsaFunction &fn = module.functions[fnIdx];
  if (fn.name == kTextureSamplePath || fn.blocks.empty()) {
    ineligible.insert(fnIdx);
    return false;
  }
  if (fn.returnType != SsaType::Void && !isScalarSsaType(fn.returnType)) {
    ineligible.insert(fnIdx);
    return false;
  }
  for (SsaType p : fn.parameterTypes) {
    if (!isScalarSsaType(p)) {
      ineligible.insert(fnIdx);
      return false;
    }
  }
  for (const SsaValue &v : fn.values) {
    if (v.type == SsaType::Ptr || (v.type != SsaType::Void && !isScalarSsaType(v.type))) {
      ineligible.insert(fnIdx);
      return false;
    }
  }
  visiting.insert(fnIdx);
  for (const SsaBlock &block : fn.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        continue;
      }
      if (inst.kind != SsaInstructionKind::Op || !isSupportedScalarOp(inst.op)) {
        visiting.erase(fnIdx);
        ineligible.insert(fnIdx);
        return false;
      }
      if (inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) {
        if (inst.imm >= module.functions.size() ||
            !isScalarHelperEligible(module, static_cast<size_t>(inst.imm), visiting, eligible,
                                    ineligible)) {
          visiting.erase(fnIdx);
          ineligible.insert(fnIdx);
          return false;
        }
      }
    }
  }
  visiting.erase(fnIdx);
  eligible.insert(fnIdx);
  return true;
}


namespace {

bool checkPtrBounds(const IrShaderInfo &info, const PtrOrigin &origin, uint32_t accessBytes) {
  if (!origin.isKnown() || origin.byteOffset < 0 || (origin.byteOffset % 4) != 0) {
    return false;
  }
  const uint64_t end = static_cast<uint64_t>(origin.byteOffset) + accessBytes;
  switch (origin.kind) {
  case PtrBaseKind::VertexInput:
    return end <= info.vertexBytes;
  case PtrBaseKind::UniformInput:
    return end <= info.uniformBytes;
  case PtrBaseKind::VaryingInput:
    return end <= static_cast<uint64_t>(info.varyingFloats) * 4u;
  case PtrBaseKind::ReturnOutput:
    return info.stage == IrShaderStage::Vertex ? end <= static_cast<uint64_t>(info.varyingFloats) * 4u
                                               : end <= 16u;
  case PtrBaseKind::LocalBytes:
    return true;
  case PtrBaseKind::TextureParam:
  case PtrBaseKind::Unknown:
  case PtrBaseKind::Conflicted:
  default:
    return false;
  }
}


} // namespace

bool analyzeEntryFunction(const SsaModule &module,
                          size_t fnIndex,
                          const std::unordered_set<size_t> &eligibleHelpers,
                          EntryAnalysis &analysis) {
  const SsaFunction &fn = module.functions[fnIndex];
  const IrShaderInfo &info = fn.shaderInfo;
  if (fn.blocks.empty()) {
    return false;
  }
  const SsaBlock &entry = fn.blocks[0];
  const size_t expectedParams =
      (info.stage == IrShaderStage::Fragment && info.hasTextureArg) ? 4u : 3u;
  if (entry.params.size() != expectedParams) {
    return false;
  }

  analysis.ptrs.assign(fn.values.size(), PtrOrigin{});
  analysis.constInts.assign(fn.values.size(), ConstInt{});

  analysis.ptrs[entry.params[0]] =
      PtrOrigin{info.stage == IrShaderStage::Vertex ? PtrBaseKind::VertexInput
                                                    : PtrBaseKind::VaryingInput,
                0,
                0};
  analysis.ptrs[entry.params[1]] = PtrOrigin{PtrBaseKind::UniformInput, 0, 0};
  if (info.stage == IrShaderStage::Fragment && info.hasTextureArg) {
    analysis.ptrs[entry.params[2]] = PtrOrigin{PtrBaseKind::TextureParam, 0, 0};
    analysis.ptrs[entry.params[3]] = PtrOrigin{PtrBaseKind::ReturnOutput, 0, 0};
  } else {
    analysis.ptrs[entry.params[2]] = PtrOrigin{PtrBaseKind::ReturnOutput, 0, 0};
  }

  auto snapshotState = [&]() {
    return std::make_pair(analysis.ptrs.size(), analysis.localPtrs.size());
  };
  (void)snapshotState;

  bool changed = true;
  for (int iter = 0; iter < 16 && changed; ++iter) {
    changed = false;
    auto updatePtr = [&](SsaValueId dst, const PtrOrigin &src) {
      if (dst == SsaNoValue || dst >= analysis.ptrs.size() || src.kind == PtrBaseKind::Unknown) {
        return;
      }
      const PtrOrigin prev = analysis.ptrs[dst];
      mergePtr(analysis.ptrs[dst], src);
      if (analysis.ptrs[dst].kind != prev.kind || analysis.ptrs[dst].localSlot != prev.localSlot ||
          analysis.ptrs[dst].byteOffset != prev.byteOffset) {
        changed = true;
      }
    };
    auto updateConst = [&](SsaValueId dst, const ConstInt &src) {
      if (dst == SsaNoValue || dst >= analysis.constInts.size() ||
          (!src.known && !src.conflicted)) {
        return;
      }
      const ConstInt prev = analysis.constInts[dst];
      mergeConstInt(analysis.constInts[dst], src);
      if (analysis.constInts[dst].known != prev.known ||
          analysis.constInts[dst].conflicted != prev.conflicted ||
          analysis.constInts[dst].value != prev.value) {
        changed = true;
      }
    };

    for (const SsaBlock &block : fn.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        const SsaValueId dst = inst.result;
        if (inst.kind == SsaInstructionKind::Cast) {
          if (!inst.operands.empty()) {
            const SsaValueId src = inst.operands[0];
            updatePtr(dst, analysis.ptrs[src]);
            updateConst(dst, analysis.constInts[src]);
          }
          continue;
        }
        if (inst.kind != SsaInstructionKind::Op) {
          continue;
        }
        switch (inst.op) {
        case IrOpcode::PushI32: {
          ConstInt c{true, false, static_cast<int64_t>(static_cast<int32_t>(inst.imm))};
          updateConst(dst, c);
          break;
        }
        case IrOpcode::PushI64: {
          ConstInt c{true, false, static_cast<int64_t>(inst.imm)};
          updateConst(dst, c);
          break;
        }
        case IrOpcode::AddressOfLocalBytes:
          updatePtr(dst, PtrOrigin{PtrBaseKind::LocalBytes, inst.imm, 0});
          break;
        case IrOpcode::Dup:
        case IrOpcode::Pop:
          if (dst != SsaNoValue && !inst.operands.empty()) {
            updatePtr(dst, analysis.ptrs[inst.operands[0]]);
            updateConst(dst, analysis.constInts[inst.operands[0]]);
          }
          break;
        case IrOpcode::SextI32:
          if (!inst.operands.empty()) {
            updateConst(dst, analysis.constInts[inst.operands[0]]);
          }
          break;
        case IrOpcode::LoadLocal: {
          auto pit = analysis.localPtrs.find(inst.imm);
          if (pit != analysis.localPtrs.end()) {
            updatePtr(dst, pit->second);
          }
          auto cit = analysis.localConstInts.find(inst.imm);
          if (cit != analysis.localConstInts.end()) {
            updateConst(dst, cit->second);
          }
          break;
        }
        case IrOpcode::StoreLocal:
          if (!inst.operands.empty()) {
            const SsaValueId val = inst.operands[0];
            const PtrOrigin &p = analysis.ptrs[val];
            if (p.kind != PtrBaseKind::Unknown) {
              PtrOrigin prev = analysis.localPtrs[inst.imm];
              mergePtr(analysis.localPtrs[inst.imm], p);
              if (analysis.localPtrs[inst.imm].kind != prev.kind ||
                  analysis.localPtrs[inst.imm].localSlot != prev.localSlot ||
                  analysis.localPtrs[inst.imm].byteOffset != prev.byteOffset) {
                changed = true;
              }
            }
            const ConstInt &c = analysis.constInts[val];
            if (c.known || c.conflicted) {
              ConstInt prev = analysis.localConstInts[inst.imm];
              mergeConstInt(analysis.localConstInts[inst.imm], c);
              if (analysis.localConstInts[inst.imm].known != prev.known ||
                  analysis.localConstInts[inst.imm].conflicted != prev.conflicted ||
                  analysis.localConstInts[inst.imm].value != prev.value) {
                changed = true;
              }
            }
          }
          break;
        case IrOpcode::AddI64:
        case IrOpcode::SubI64: {
          if (inst.operands.size() == 2) {
            const SsaValueId a = inst.operands[0];
            const SsaValueId b = inst.operands[1];
            const int64_t sign = inst.op == IrOpcode::AddI64 ? 1 : -1;
            if (analysis.ptrs[a].isKnown() && analysis.constInts[b].known) {
              PtrOrigin o = analysis.ptrs[a];
              o.byteOffset += sign * analysis.constInts[b].value;
              updatePtr(dst, o);
            } else if (inst.op == IrOpcode::AddI64 && analysis.ptrs[b].isKnown() &&
                       analysis.constInts[a].known) {
              PtrOrigin o = analysis.ptrs[b];
              o.byteOffset += analysis.constInts[a].value;
              updatePtr(dst, o);
            } else if (analysis.constInts[a].known && analysis.constInts[b].known) {
              ConstInt c{true, false,
                         analysis.constInts[a].value + sign * analysis.constInts[b].value};
              updateConst(dst, c);
            } else if (analysis.ptrs[a].kind == PtrBaseKind::Conflicted ||
                       analysis.ptrs[b].kind == PtrBaseKind::Conflicted ||
                       (analysis.ptrs[a].isKnown() && !analysis.constInts[b].known) ||
                       (analysis.ptrs[b].isKnown() && !analysis.constInts[a].known)) {
              updatePtr(dst, PtrOrigin{PtrBaseKind::Conflicted, 0, 0});
            }
          }
          break;
        }
        case IrOpcode::AddI32:
        case IrOpcode::SubI32: {
          if (inst.operands.size() == 2 && analysis.constInts[inst.operands[0]].known &&
              analysis.constInts[inst.operands[1]].known) {
            const int64_t sign = inst.op == IrOpcode::AddI32 ? 1 : -1;
            ConstInt c{true, false,
                       analysis.constInts[inst.operands[0]].value +
                           sign * analysis.constInts[inst.operands[1]].value};
            updateConst(dst, c);
          }
          break;
        }
        case IrOpcode::Call: {
          if (inst.imm < module.functions.size() &&
              module.functions[inst.imm].name == kTextureSamplePath &&
              inst.operands.size() == 3) {
            updatePtr(dst, analysis.ptrs[inst.operands[2]]);
          }
          break;
        }
        default:
          break;
        }
      }
      auto propagateBranch = [&](const SsaBranchTarget &target) {
        if (target.block >= fn.blocks.size()) {
          return;
        }
        const SsaBlock &tb = fn.blocks[target.block];
        const size_t n = std::min(target.args.size(), tb.params.size());
        for (size_t i = 0; i < n; ++i) {
          updatePtr(tb.params[i], analysis.ptrs[target.args[i]]);
          updateConst(tb.params[i], analysis.constInts[target.args[i]]);
        }
      };
      if (block.terminator.kind == SsaTerminatorKind::Br) {
        propagateBranch(block.terminator.onTrue);
      } else if (block.terminator.kind == SsaTerminatorKind::CondBr) {
        propagateBranch(block.terminator.onTrue);
        propagateBranch(block.terminator.onFalse);
      }
    }
  }

  // Validate every instruction and collect promoted LocalBytes words & scalar locals.
  for (const SsaBlock &block : fn.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        continue;
      }
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      switch (inst.op) {
      case IrOpcode::AddressOfLocalBytes:
        break;
      case IrOpcode::LoadWidth: {
        IrForeignValueKind kind{};
        uint32_t bytes = 0;
        if (inst.operands.empty() || !isSupportedWordKind(inst.imm, kind, bytes)) {
          return false;
        }
        const PtrOrigin &p = analysis.ptrs[inst.operands[0]];
        if (!checkPtrBounds(info, p, bytes)) {
          return false;
        }
        if (p.kind == PtrBaseKind::LocalBytes) {
          const uint32_t baseWord = static_cast<uint32_t>(p.byteOffset / 4);
          if (bytes == 8u) {
            analysis.recordPromoted(p.localSlot, baseWord, MslRegType::Float);
            analysis.recordPromoted(p.localSlot, baseWord + 1u, MslRegType::Float);
          } else {
            analysis.recordPromoted(p.localSlot, baseWord, regTypeOfWordKind(kind));
          }
        }
        break;
      }
      case IrOpcode::StoreWidth: {
        IrForeignValueKind kind{};
        uint32_t bytes = 0;
        if (inst.operands.size() < 2 || !isSupportedWordKind(inst.imm, kind, bytes)) {
          return false;
        }
        const PtrOrigin &p = analysis.ptrs[inst.operands[0]];
        if (p.kind != PtrBaseKind::ReturnOutput && p.kind != PtrBaseKind::LocalBytes) {
          return false;
        }
        if (!checkPtrBounds(info, p, bytes)) {
          return false;
        }
        if (p.kind == PtrBaseKind::LocalBytes) {
          const uint32_t baseWord = static_cast<uint32_t>(p.byteOffset / 4);
          if (bytes == 8u) {
            analysis.recordPromoted(p.localSlot, baseWord, MslRegType::Float);
            analysis.recordPromoted(p.localSlot, baseWord + 1u, MslRegType::Float);
          } else {
            analysis.recordPromoted(p.localSlot, baseWord, regTypeOfWordKind(kind));
          }
        }
        break;
      }
      case IrOpcode::LoadLocal:
        if (!analysis.localPtrs.count(inst.imm)) {
          analysis.scalarLocals.insert(inst.imm);
          if (inst.result != SsaNoValue) {
            const MslRegType t = toMslRegType(fn.values[inst.result].type);
            if (t != MslRegType::Void && !analysis.scalarLocalTypes.count(inst.imm)) {
              analysis.scalarLocalTypes[inst.imm] = t;
            }
          }
        }
        break;
      case IrOpcode::StoreLocal:
        if (!analysis.localPtrs.count(inst.imm) && !inst.operands.empty()) {
          analysis.scalarLocals.insert(inst.imm);
          const MslRegType t = toMslRegType(fn.values[inst.operands[0]].type);
          if (t != MslRegType::Void) {
            analysis.scalarLocalTypes[inst.imm] = t;
          }
        }
        break;
      case IrOpcode::Call:
      case IrOpcode::CallVoid: {
        if (inst.imm >= module.functions.size()) {
          return false;
        }
        const size_t calleeIdx = static_cast<size_t>(inst.imm);
        const SsaFunction &callee = module.functions[calleeIdx];
        if (callee.name == kTextureSamplePath) {
          if (inst.operands.size() != 3) {
            return false;
          }
          const PtrOrigin &uv = analysis.ptrs[inst.operands[1]];
          const PtrOrigin &outP = analysis.ptrs[inst.operands[2]];
          if ((uv.kind != PtrBaseKind::LocalBytes && uv.kind != PtrBaseKind::VaryingInput &&
               uv.kind != PtrBaseKind::UniformInput) ||
              !checkPtrBounds(info, uv, 8u)) {
            return false;
          }
          if ((outP.kind != PtrBaseKind::LocalBytes && outP.kind != PtrBaseKind::ReturnOutput) ||
              !checkPtrBounds(info, outP, 16u)) {
            return false;
          }
          const uint32_t uvBase = static_cast<uint32_t>(uv.byteOffset / 4);
          const uint32_t outBase = static_cast<uint32_t>(outP.byteOffset / 4);
          if (uv.kind == PtrBaseKind::LocalBytes) {
            analysis.recordPromoted(uv.localSlot, uvBase, MslRegType::Float);
            analysis.recordPromoted(uv.localSlot, uvBase + 1u, MslRegType::Float);
          }
          if (outP.kind == PtrBaseKind::LocalBytes) {
            for (uint32_t c = 0; c < 4; ++c) {
              analysis.recordPromoted(outP.localSlot, outBase + c, MslRegType::Float);
            }
          }
        } else {
          if (!eligibleHelpers.count(calleeIdx)) {
            return false;
          }
          for (SsaValueId op : inst.operands) {
            if (analysis.ptrs[op].kind != PtrBaseKind::Unknown) {
              return false;
            }
          }
          analysis.usesHelpers = true;
        }
        break;
      }
      default:
        if (!isSupportedScalarOp(inst.op)) {
          return false;
        }
        break;
      }
    }
  }
  return true;
}

} // namespace primec::optcpp::msldirect
