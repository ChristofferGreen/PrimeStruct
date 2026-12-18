#pragma once

// C callbacks on arm64 (docs/spec/transforms.md, C callbacks). A foreign parameter whose pointee is `^sig`
// takes the address `FunctionAddress f` pushed (`f + 1`); the call passes C the address of a trampoline for `f` instead.
// The trampoline is the C ABI face of the function: it saves the callee-saved registers (x19-x28 and d8-d15: the
// emitted code uses several for itself and C expects them preserved), pushes the integer argument registers on the
// value stack (x28, which C preserved) in the order a Call leaves them, calls the function, and returns its result in x0. `sig` is the C signature: the kinds
// of the result and of the parameters (each an `IrForeignValueKind` number), separated by commas.
//
// Each signature has a table with one word per function, the distance from the word to the function's trampoline (or
// to the fault trap when the function takes another number of parameters than the signature).

namespace arm64_callbacks {

inline std::vector<IrForeignValueKind> parseSignature(const std::string &signature) {
  std::vector<IrForeignValueKind> kinds;
  size_t at = 0;
  while (at <= signature.size()) {
    const size_t comma = signature.find(',', at);
    const std::string part =
        signature.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
    kinds.push_back(static_cast<IrForeignValueKind>(std::stoi(part)));
    if (comma == std::string::npos) {
      break;
    }
    at = comma + 1;
  }
  return kinds;
}

// STP/LDP of two 64-bit registers at [sp, #offset]: `mode` 0 signed offset, 1 pre-index, 2 post-index.
inline uint32_t pairWord(bool load, uint8_t first, uint8_t second, int32_t offset, int mode) {
  static constexpr uint32_t Store[] = {0xA9000000u, 0xA9800000u, 0xA8800000u};
  static constexpr uint32_t Load[] = {0xA9400000u, 0xA9C00000u, 0xA8C00000u};
  const uint32_t imm7 = static_cast<uint32_t>((offset / 8) & 0x7F);
  return (load ? Load[mode] : Store[mode]) | (imm7 << 15) | (static_cast<uint32_t>(second) << 10) |
         (31u << 5) | first;
}

// STP/LDP of two doubles d<first>, d<second> at [sp, #offset].
inline uint32_t floatPairWord(bool load, uint8_t first, uint8_t second, int32_t offset) {
  const uint32_t imm7 = static_cast<uint32_t>((offset / 8) & 0x7F);
  return (load ? 0x6D400000u : 0x6D000000u) | (imm7 << 15) | (static_cast<uint32_t>(second) << 10) |
         (31u << 5) | first;
}

// The frame of a trampoline: x29/x30, x19-x28 and d8-d15, which C expects the callback to preserve.
inline constexpr int32_t FrameBytes = 160;

} // namespace arm64_callbacks

// The pointer C gets for the function address in `reg`: the trampoline of the function, found through the table of
// signature `signature` (patched in by emitCallbackRuntime).
inline void Arm64Emitter::emitCallbackPointer(uint8_t reg, const std::string &signature) {
  size_t id = 0;
  while (id < callbackSignatures_.size() && callbackSignatures_[id] != signature) {
    ++id;
  }
  if (id == callbackSignatures_.size()) {
    callbackSignatures_.push_back(signature);
  }
  // The address of function f is f + 1: index f, scaled to a doubleword, added to the table.
  emit(encodeSubRegImm(reg, reg, 1));
  for (int doubling = 0; doubling < 3; ++doubling) {
    emit(encodeAddReg(reg, reg, reg));
  }
  callbackTableSites_.push_back({currentWordIndex(), id});
  emit(0); // ADR x16, table
  emit(encodeAddReg(16, 16, reg));
  emit(encodeLdrRegBase(17, 16, 0));
  emit(encodeAddReg(reg, 16, 17));
}

inline void Arm64Emitter::emitCallbackRuntime(const std::vector<size_t> &functionOffsets,
                                              const std::vector<uint32_t> &parameterCounts,
                                              const std::vector<bool> &emitted) {
  using arm64_callbacks::pairWord;
  constexpr uint8_t ValueStack = 28;
  constexpr uint32_t Ret = 0xD65F03C0u;
  const size_t fault = currentWordIndex();
  emitTrap(3);
  std::vector<std::vector<size_t>> trampolines(callbackSignatures_.size());
  for (size_t id = 0; id < callbackSignatures_.size(); ++id) {
    const std::vector<IrForeignValueKind> kinds =
        arm64_callbacks::parseSignature(callbackSignatures_[id]);
    const size_t count = kinds.size() - 1;
    trampolines[id].assign(functionOffsets.size(), fault);
    for (size_t f = 0; f < functionOffsets.size(); ++f) {
      if (!emitted[f] || parameterCounts[f] != count) {
        continue;
      }
      trampolines[id][f] = currentWordIndex();
      emit(pairWord(false, 29, 30, -arm64_callbacks::FrameBytes, 1));
      for (uint8_t pair = 0; pair < 5; ++pair) {
        emit(pairWord(false,
                      static_cast<uint8_t>(19 + pair * 2),
                      static_cast<uint8_t>(20 + pair * 2),
                      16 + pair * 16,
                      0));
      }
      for (uint8_t pair = 0; pair < 4; ++pair) {
        emit(arm64_callbacks::floatPairWord(false,
                                            static_cast<uint8_t>(8 + pair * 2),
                                            static_cast<uint8_t>(9 + pair * 2),
                                            96 + pair * 16));
      }
      uint8_t integerRegister = 0;
      uint8_t floatRegister = 0;
      for (size_t p = 0; p < count; ++p) {
        const IrForeignValueKind kind = kinds[p + 1];
        uint8_t source = 15;
        if (kind == IrForeignValueKind::F32) {
          emit(0x1E260000u | (static_cast<uint32_t>(floatRegister++) << 5) |
               source); // FMOV W15, Sn
        } else if (kind == IrForeignValueKind::F64) {
          emit(0x9E660000u | (static_cast<uint32_t>(floatRegister++) << 5) |
               source); // FMOV X15, Dn
        } else {
          source = integerRegister++;
          if (const uint32_t extend = foreign_arm64::extendWord(kind, source); extend != 0) {
            emit(extend);
          }
        }
        emitSubRegImm(ValueStack, ValueStack, 16);
        emit(encodeStrRegBase(source, ValueStack, 0));
      }
      emit(encodeBl(static_cast<int32_t>(functionOffsets[f]) -
                    static_cast<int32_t>(currentWordIndex())));
      if (kinds.front() == IrForeignValueKind::F32) {
        emit(0x1E270000u); // FMOV S0, W0
      } else if (kinds.front() == IrForeignValueKind::F64) {
        emit(0x9E670000u); // FMOV D0, X0
      }
      for (uint8_t pair = 0; pair < 4; ++pair) {
        emit(arm64_callbacks::floatPairWord(true,
                                            static_cast<uint8_t>(8 + pair * 2),
                                            static_cast<uint8_t>(9 + pair * 2),
                                            96 + pair * 16));
      }
      for (uint8_t pair = 0; pair < 5; ++pair) {
        emit(pairWord(true,
                      static_cast<uint8_t>(19 + pair * 2),
                      static_cast<uint8_t>(20 + pair * 2),
                      16 + pair * 16,
                      0));
      }
      emit(pairWord(true, 29, 30, arm64_callbacks::FrameBytes, 2));
      emit(Ret);
    }
  }
  std::vector<size_t> tables(callbackSignatures_.size());
  for (size_t id = 0; id < callbackSignatures_.size(); ++id) {
    tables[id] = currentWordIndex();
    for (size_t f = 0; f < functionOffsets.size(); ++f) {
      const int64_t bytes =
          (static_cast<int64_t>(trampolines[id][f]) - static_cast<int64_t>(currentWordIndex())) * 4;
      emit(static_cast<uint32_t>(bytes & 0xFFFFFFFF));
      emit(static_cast<uint32_t>((bytes >> 32) & 0xFFFFFFFF));
    }
  }
  for (const auto &[site, id] : callbackTableSites_) {
    patchWord(site, encodeAdr(16, static_cast<int32_t>((tables[id] - site) * 4)));
  }
}
