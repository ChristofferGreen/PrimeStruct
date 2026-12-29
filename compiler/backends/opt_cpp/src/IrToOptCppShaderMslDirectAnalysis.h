#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp::msldirect {

inline constexpr const char *kTextureSamplePath = "/std/gfx/Texture/sample";

enum class MslRegType : uint8_t {
  Void = 0,
  Float,
  Int,
  Uint,
  Long,
  Ulong,
  Bool,
};

MslRegType toMslRegType(SsaType t);
const char *mslTypeName(MslRegType t);
const char *mslZeroLiteral(MslRegType t);
MslRegType regTypeOfWordKind(IrForeignValueKind kind);
bool isScalarSsaType(SsaType t);
bool isSupportedWordKind(uint64_t imm, IrForeignValueKind &kindOut, uint32_t &bytesOut);
bool isSupportedScalarOp(IrOpcode op);

enum class PtrBaseKind : uint8_t {
  Unknown = 0,
  VertexInput,
  VaryingInput,
  UniformInput,
  ReturnOutput,
  LocalBytes,
  TextureParam,
  Conflicted,
};

struct PtrOrigin {
  PtrBaseKind kind = PtrBaseKind::Unknown;
  uint64_t localSlot = 0;
  int64_t byteOffset = 0;

  bool isKnown() const {
    return kind != PtrBaseKind::Unknown && kind != PtrBaseKind::Conflicted;
  }
  bool sameBase(const PtrOrigin &other) const {
    return kind == other.kind &&
           (kind != PtrBaseKind::LocalBytes || localSlot == other.localSlot) &&
           byteOffset == other.byteOffset;
  }
};

struct ConstInt {
  bool known = false;
  bool conflicted = false;
  int64_t value = 0;
};

struct PromotedByteKey {
  uint64_t slot = 0;
  uint32_t wordIdx = 0;
  bool operator==(const PromotedByteKey &o) const {
    return slot == o.slot && wordIdx == o.wordIdx;
  }
};

struct PromotedByteKeyHash {
  size_t operator()(const PromotedByteKey &k) const {
    return std::hash<uint64_t>{}(k.slot) ^ (std::hash<uint32_t>{}(k.wordIdx) << 17);
  }
};

struct EntryAnalysis {
  std::vector<PtrOrigin> ptrs;
  std::vector<ConstInt> constInts;
  std::unordered_map<uint64_t, PtrOrigin> localPtrs;
  std::unordered_map<uint64_t, ConstInt> localConstInts;
  std::unordered_map<PromotedByteKey, MslRegType, PromotedByteKeyHash> promotedRegs;
  std::vector<PromotedByteKey> promotedOrder;
  std::unordered_set<uint64_t> scalarLocals;
  std::unordered_map<uint64_t, MslRegType> scalarLocalTypes;
  uint32_t texSampleCounter = 0;
  bool usesHelpers = false;

  void recordPromoted(uint64_t slot, uint32_t wordIdx, MslRegType type);
};

void collectReachableFunctions(const SsaModule &module,
                               size_t entryIndex,
                               std::vector<size_t> &orderOut);

bool isScalarHelperEligible(const SsaModule &module,
                            size_t fnIdx,
                            std::unordered_set<size_t> &visiting,
                            std::unordered_set<size_t> &eligible,
                            std::unordered_set<size_t> &ineligible);

bool analyzeEntryFunction(const SsaModule &module,
                          size_t fnIndex,
                          const std::unordered_set<size_t> &eligibleHelpers,
                          EntryAnalysis &analysis);

} // namespace primec::optcpp::msldirect
