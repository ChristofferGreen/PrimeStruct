#pragma once

#include "WasmEmitterInternal.h"

#include "primec/ir/ssa/SsaModule.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace primec {

enum class StructuredPlacement : uint8_t {
  Skip = 0,
  Drop,
  Remat,
  Stack,
  Tee,
  Local,
};

struct StructuredBlockPlan {
  std::vector<StructuredPlacement> placement;
  std::vector<uint8_t> convertAtDef;
  std::vector<size_t> firstOperandMatch; // how many leading operands are already on stack
  std::vector<bool> skipEmit;            // true when a Remat/Cast/dead-pure op is omitted at def
  bool termValueOnStack = false;
  bool yieldedParamConsumed = false;
};

inline bool isStructuredIntegerType(uint8_t type) {
  return type == WasmTypeI32 || type == WasmTypeI64;
}

inline bool isStructuredConvertibleType(uint8_t from, uint8_t to) {
  return (isStructuredIntegerType(from) && isStructuredIntegerType(to)) || from == WasmTypeSlot ||
         to == WasmTypeSlot;
}

bool planStructuredBlock(
    const SsaFunction &ssa,
    SsaBlockId blockId,
    SsaValueId yieldedParam,
    bool includeTerminator,
    size_t entryPrologueCount,
    const std::vector<uint32_t> &useCount,
    const std::vector<bool> &usedOutsideBlock,
    const std::function<SsaValueId(SsaValueId)> &resolve,
    const std::function<uint8_t(SsaValueId)> &valueType,
    const std::function<bool(const SsaInstruction &, std::vector<uint8_t> &, uint8_t &)>
        &getOpWantedTypes,
    StructuredBlockPlan &plan);

} // namespace primec
