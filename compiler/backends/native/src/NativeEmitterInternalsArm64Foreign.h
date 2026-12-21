#pragma once

// Calls of C functions a program declares with `[extern(abi="c")]` (CallForeign): the arguments are popped into
// the AAPCS64 argument registers by their foreign kinds (integers and pointers in x0-x7, floats in v0-v7, a
// narrow integer extended to the width the caller owes the callee), the function is called through its
// dyld-bound pointer slot, and the result is extended by its kind and pushed.
//
// A frame slot holds a value widened to 64 bits and is IrSlotBytes wide, so a pointer to a slot is a pointer to
// the value in its low bytes (little endian). That is what a pointee of a scalar needs: the address is passed
// as it is, and a signed pointee is widened in place after the call because C wrote only its low bytes. A
// `RawPointer` pointee (a struct of a marker slot and the address) passes the address of its address slot.

namespace foreign_arm64 {

// The extension of the low bytes of `reg` to 64 bits: SXTB/SXTH/SXTW for a signed kind, UXTB/UXTH/a 32-bit move
// for an unsigned one. Zero when the kind needs none.
inline uint32_t extendWord(IrForeignValueKind kind, uint8_t reg) {
  const uint32_t rn = static_cast<uint32_t>(reg) << 5;
  const uint32_t rd = reg;
  switch (kind) {
  case IrForeignValueKind::I8:
    return 0x93401C00u | rn | rd; // SXTB x, w
  case IrForeignValueKind::I16:
    return 0x93403C00u | rn | rd; // SXTH x, w
  case IrForeignValueKind::I32:
    return 0x93407C00u | rn | rd; // SXTW x, w
  case IrForeignValueKind::U8:
    return 0x53001C00u | rn | rd; // UXTB w, w
  case IrForeignValueKind::U16:
    return 0x53003C00u | rn | rd; // UXTH w, w
  case IrForeignValueKind::U32:
    return 0x2A0003E0u | (static_cast<uint32_t>(reg) << 16) | rd; // MOV w, w
  default:
    return 0;
  }
}

inline bool isSignedNarrow(IrForeignValueKind kind) {
  return kind == IrForeignValueKind::I8 || kind == IrForeignValueKind::I16 ||
         kind == IrForeignValueKind::I32;
}

// The scalar a pointee names, if it is one.
inline bool pointeeScalarKind(const std::string &pointee, IrForeignValueKind &kind) {
  static const std::pair<const char *, IrForeignValueKind> names[] = {
      {"i8", IrForeignValueKind::I8},
      {"i16", IrForeignValueKind::I16},
      {"i32", IrForeignValueKind::I32},
      {"i64", IrForeignValueKind::I64},
      {"u8", IrForeignValueKind::U8},
      {"u16", IrForeignValueKind::U16},
      {"u32", IrForeignValueKind::U32},
      {"u64", IrForeignValueKind::U64},
      {"f32", IrForeignValueKind::F32},
      {"f64", IrForeignValueKind::F64},
      {"bool", IrForeignValueKind::Bool}};
  for (const auto &entry : names) {
    if (pointee == entry.first) {
      kind = entry.second;
      return true;
    }
  }
  return false;
}

} // namespace foreign_arm64

namespace foreign_arm64 {

// One scalar in the C bytes of a struct.
struct FlatField {
  uint32_t offset = 0;
  IrForeignValueKind kind = IrForeignValueKind::U8;
};

// How AAPCS64 passes or returns a struct by value: in the floating-point registers when it is 1 to 4 floats of one
// type (a homogeneous floating-point aggregate), in one or two integer registers when it is 16 bytes or less, and
// else in memory the caller names (a copy for a parameter, the block x8 holds for a result).
enum class StructClass : uint8_t { Hfa, IntegerRegisters, Memory };

struct StructShape {
  uint32_t size = 0;
  uint32_t alignment = 1;
  std::vector<FlatField> fields;
  StructClass shape = StructClass::Memory;
  IrForeignValueKind hfaKind = IrForeignValueKind::F64;
};

inline bool flattenStruct(const IrModule &module,
                          const std::string &path,
                          uint32_t base,
                          StructShape &out,
                          std::string &error) {
  const IrStructLayout *layout = nullptr;
  for (const IrStructLayout &candidate : module.structLayouts) {
    if (candidate.name == path) {
      layout = &candidate;
      break;
    }
  }
  if (layout == nullptr) {
    error = "native backend found no layout for the C struct " + path;
    return false;
  }
  if (out.size == 0) {
    out.size = layout->totalSizeBytes; // the outermost struct comes first
    out.alignment = layout->alignmentBytes;
  }
  for (const IrStructField &field : layout->fields) {
    if (field.isStatic) {
      continue;
    }
    IrForeignValueKind kind = IrForeignValueKind::Void;
    if (pointeeScalarKind(field.envelope, kind)) {
      out.fields.push_back({base + field.offsetBytes, kind});
    } else if (field.envelope.rfind("RawPointer", 0) == 0) {
      out.fields.push_back({base + field.offsetBytes, IrForeignValueKind::Pointer});
    } else if (!flattenStruct(module, field.envelope, base + field.offsetBytes, out, error)) {
      return false;
    }
  }
  return true;
}

inline bool describeStruct(const IrModule &module,
                           const std::string &path,
                           StructShape &out,
                           std::string &error) {
  out = StructShape{};
  if (!flattenStruct(module, path, 0, out, error)) {
    return false;
  }
  bool hfa = !out.fields.empty() && out.fields.size() <= 4;
  for (const FlatField &field : out.fields) {
    hfa = hfa && (field.kind == IrForeignValueKind::F32 || field.kind == IrForeignValueKind::F64) &&
          field.kind == out.fields.front().kind;
  }
  if (hfa) {
    out.shape = StructClass::Hfa;
    out.hfaKind = out.fields.front().kind;
  } else {
    out.shape = out.size <= 16 ? StructClass::IntegerRegisters : StructClass::Memory;
  }
  if (out.alignment > 8) {
    error = "native backend does not pass a C struct with 16-byte alignment by value yet: " + path;
    return false;
  }
  if (out.size > 4000) {
    error = "native backend does not pass a C struct of more than 4000 bytes by value: " + path;
    return false;
  }
  return true;
}

// LDR/STR (unsigned offset) of a SIMD&FP register: S for 4 bytes, D for 8.
inline uint32_t
floatMemoryWord(bool load, IrForeignValueKind kind, uint8_t reg, uint8_t base, uint32_t offset) {
  const bool single = kind == IrForeignValueKind::F32;
  const uint32_t opcode =
      single ? (load ? 0xBD400000u : 0xBD000000u) : (load ? 0xFD400000u : 0xFD000000u);
  return opcode | ((offset / (single ? 4u : 8u)) << 10) | (static_cast<uint32_t>(base) << 5) | reg;
}

} // namespace foreign_arm64

// The `bytes` low bytes of x`reg` stored at [x`base`, #offset], no byte past them (x13 is scratch): the pieces of 4,
// 2 and 1 bytes, shifting right between them.
inline void
Arm64Emitter::emitStoreBytes(uint8_t reg, uint8_t base, uint32_t offset, uint32_t bytes) {
  if (bytes == 8) {
    emit(encodeStrRegBase(reg, base, static_cast<uint16_t>(offset)));
    return;
  }
  emitMovReg(13, reg);
  uint32_t done = 0;
  for (const uint32_t piece : {4u, 2u, 1u}) {
    while (bytes - done >= piece) {
      const uint32_t store = piece == 4 ? 0xB9000000u : (piece == 2 ? 0x79000000u : 0x39000000u);
      emit(store | (((offset + done) / piece) << 10) | (static_cast<uint32_t>(base) << 5) | 13u);
      done += piece;
      if (bytes - done != 0) {
        emit(0xD340FC00u | ((piece * 8u) << 16) | (13u << 5) | 13u); // LSR x13, x13, #(piece * 8)
      }
    }
  }
}

inline bool Arm64Emitter::emitForeignCall(const ForeignCallSite &site, std::string &error) {
  const IrForeignImport &import = *site.import;
  const std::vector<IrForeignValueKind> &parameters = import.parameters;
  enum class Plan : uint8_t {
    Scalar,
    Float,
    Pointer,
    SignedPointee,
    RawPointee,
    StructHfa,
    StructRegisters,
    StructCopy,
    ResultBlock
  };
  struct Argument {
    Plan plan = Plan::Scalar;
    uint8_t reg = 0;       // the first register of the argument
    uint8_t registers = 1; // how many it takes
    foreign_arm64::StructShape shape;
    IrForeignValueKind pointee = IrForeignValueKind::Void;
  };
  std::vector<Argument> plan(parameters.size());
  uint8_t integerRegisters = 0;
  uint8_t floatRegisters = 0;
  bool resultInMemory = false;
  foreign_arm64::StructShape resultShape;
  for (size_t i = 0; i < parameters.size(); ++i) {
    Argument &argument = plan[i];
    const IrForeignValueKind kind = parameters[i];
    const std::string pointee =
        i < import.parameterPointees.size() ? import.parameterPointees[i] : std::string();
    if (pointee.rfind("@>", 0) == 0) {
      argument.plan = Plan::ResultBlock;
      if (i + 1 != parameters.size()) {
        error = "native backend found a struct result block that is not the last argument of " +
                import.symbol;
        return false;
      }
      if (!foreign_arm64::describeStruct(*site.module, pointee.substr(2), resultShape, error)) {
        return false;
      }
      resultInMemory = resultShape.shape == foreign_arm64::StructClass::Memory;
      continue;
    }
    if (pointee.rfind("@=", 0) == 0) {
      if (!foreign_arm64::describeStruct(*site.module, pointee.substr(2), argument.shape, error)) {
        return false;
      }
      switch (argument.shape.shape) {
      case foreign_arm64::StructClass::Hfa:
        argument.plan = Plan::StructHfa;
        argument.registers = static_cast<uint8_t>(argument.shape.fields.size());
        argument.reg = floatRegisters;
        floatRegisters = static_cast<uint8_t>(floatRegisters + argument.registers);
        break;
      case foreign_arm64::StructClass::IntegerRegisters:
        argument.plan = Plan::StructRegisters;
        argument.registers = static_cast<uint8_t>((argument.shape.size + 7) / 8);
        argument.reg = integerRegisters;
        integerRegisters = static_cast<uint8_t>(integerRegisters + argument.registers);
        break;
      case foreign_arm64::StructClass::Memory:
        argument.plan = Plan::StructCopy;
        argument.reg = integerRegisters++;
        break;
      }
      if (integerRegisters > 8 || floatRegisters > 8) {
        error = "native backend foreign calls take at most 8 integer and 8 floating-point argument "
                "registers (" +
                import.symbol + ")";
        return false;
      }
      continue;
    }
    const bool isFloat = kind == IrForeignValueKind::F32 || kind == IrForeignValueKind::F64;
    uint8_t &next = isFloat ? floatRegisters : integerRegisters;
    if (next >= 8) {
      error =
          "native backend foreign calls take at most 8 integer and 8 floating-point arguments (" +
          import.symbol + ")";
      return false;
    }
    argument.reg = next++;
    argument.plan = isFloat ? Plan::Float : Plan::Scalar;
    if (kind != IrForeignValueKind::Pointer || pointee.empty() || pointee.front() == '@' ||
        pointee.front() == '$' || pointee.front() == '^') {
      continue;
    }
    if (foreign_arm64::pointeeScalarKind(pointee, argument.pointee)) {
      argument.plan =
          foreign_arm64::isSignedNarrow(argument.pointee) ? Plan::SignedPointee : Plan::Pointer;
    } else if (pointee == "RawPointer") {
      argument.plan = Plan::RawPointee;
    } else {
      error = "native backend passes a struct to foreign function " + import.symbol +
              " only in C layout: " + pointee + " is not a flat layout(c) struct";
      return false;
    }
  }

  flushValueStackCache();
  // What the call leaves on the machine stack, in push order: a signed pointee to widen (address), a struct copy
  // (its bytes), and the address of a struct result block that registers return.
  struct Held {
    enum Kind : uint8_t { Widen, Copy, ResultAddress } kind = Widen;
    IrForeignValueKind pointee = IrForeignValueKind::Void;
    uint32_t bytes = 0;
  };
  std::vector<Held> held;
  // The last argument is on top of the stack.
  for (size_t i = parameters.size(); i-- > 0;) {
    const Argument &argument = plan[i];
    const uint8_t reg = argument.reg;
    switch (argument.plan) {
    case Plan::Float:
      emitPopReg(15);
      emit((parameters[i] == IrForeignValueKind::F32 ? 0x1E270000u : 0x9E670000u) | (15u << 5) |
           reg);
      break;
    case Plan::ResultBlock:
      if (resultInMemory) {
        emitPopReg(12); // x8 moves in just before the call: the emitter's own pops may use it
      } else {
        emitPopReg(15);
        emit(0xF81F0C00u | (31u << 5) | 15u); // STR x15, [sp, #-16]!
        held.push_back({Held::ResultAddress, IrForeignValueKind::Void, 0});
      }
      break;
    case Plan::StructHfa:
      emitPopReg(15);
      for (size_t f = 0; f < argument.shape.fields.size(); ++f) {
        emit(foreign_arm64::floatMemoryWord(true,
                                            argument.shape.hfaKind,
                                            static_cast<uint8_t>(reg + f),
                                            15,
                                            argument.shape.fields[f].offset));
      }
      break;
    case Plan::StructRegisters:
      emitPopReg(15);
      for (uint8_t r = 0; r < argument.registers; ++r) {
        emit(encodeLdrRegBase(static_cast<uint8_t>(reg + r), 15, static_cast<uint16_t>(r * 8)));
      }
      break;
    case Plan::StructCopy: {
      // The callee owns its copy: bytes on the machine stack, whose address is the argument.
      const uint32_t padded = (argument.shape.size + 15u) & ~15u;
      emitPopReg(15);
      emitSubRegImm(31, 31, static_cast<uint16_t>(padded));
      for (uint32_t offset = 0; offset < argument.shape.size; offset += 8) {
        emit(encodeLdrRegBase(14, 15, static_cast<uint16_t>(offset)));
        emit(encodeStrRegBase(14, 31, static_cast<uint16_t>(offset)));
      }
      emitMovReg(reg, 31);
      held.push_back({Held::Copy, IrForeignValueKind::Void, padded});
      break;
    }
    default: {
      emitPopReg(reg);
      if (const uint32_t extend = foreign_arm64::extendWord(parameters[i], reg); extend != 0) {
        emit(extend);
      }
      if (parameters[i] == IrForeignValueKind::Bool) {
        emit(0x53001C00u | (static_cast<uint32_t>(reg) << 5) | reg); // UXTB
        emitCompareRegZero(reg);
        emit(0x9A9F07E0u | reg); // CSET x<reg>, NE
      }
      if (const std::string &callback =
              i < import.parameterPointees.size() ? import.parameterPointees[i] : std::string();
          !callback.empty() && callback.front() == '^') {
        emitCallbackPointer(reg, callback.substr(1));
      }
      if (foreignRegions_ && i < import.parameterPointees.size() && import.parameterPointees[i] == "$") {
        // A text or view pointer may name a foreign byte region (a view of C++ memory): C reads machine memory, so
        // the address resolves first (a fault by name when it is released or its count passes the end). The count is
        // the next argument's when it is the length of a pointer-and-length pair, else one byte is checked.
        const bool lengthFollows = i + 1 < parameters.size() && i + 1 < import.parameterPointees.size() &&
                                   import.parameterPointees[i + 1] == "#";
        emit(0xD37FFC00u | (static_cast<uint32_t>(reg) << 5) | 15u); // LSR x15, x<reg>, #63
        const size_t jumpPlain = currentWordIndex();
        emit(encodeCbz(15, 0));
        for (uint8_t pair = 0; pair < 8; pair += 2) {
          emit(0xA9BF0000u | (static_cast<uint32_t>(pair + 1) << 10) | (31u << 5) | pair); // STP x<pair>, x<pair+1>, [sp, #-16]!
        }
        emitMovReg(12, reg);
        if (lengthFollows) {
          emitMovReg(13, plan[i + 1].reg);
        } else {
          emitMovImm64(13, 1);
        }
        emitForeignResolveReg(12, 13, false);
        for (uint8_t pair = 8; pair > 0; pair -= 2) {
          emit(0xA8C10000u | (static_cast<uint32_t>(pair - 1) << 10) | (31u << 5) | (pair - 2u)); // LDP x<pair-2>, x<pair-1>, [sp], #16
        }
        emitMovReg(reg, 12);
        patchWord(jumpPlain, encodeCbz(15, static_cast<int32_t>(currentWordIndex() - jumpPlain)));
      }
      if (argument.plan == Plan::SignedPointee) {
        emit(0xF81F0C00u | (31u << 5) | reg); // STR x<reg>, [sp, #-16]!
        held.push_back({Held::Widen, argument.pointee, 0});
      }
      if (argument.plan == Plan::RawPointee) {
        emitCompareRegZero(reg);
        const size_t jumpNull = emitCondBranchPlaceholder(CondCode::Eq);
        emitAddRegImm(reg, reg, static_cast<uint16_t>(IrSlotBytes));
        patchCondBranch(
            jumpNull, static_cast<int32_t>(currentWordIndex() - jumpNull), CondCode::Eq);
      }
      break;
    }
    }
  }

  if (resultInMemory) {
    emitMovReg(8, 12);
  }
  *site.slotFixup = emitHostSlotLoad(16);
  emit(0xD63F0200u); // BLR x16

  // A scalar result moves to x9 (extended by its kind) before the stack is unwound.
  switch (import.returnKind) {
  case IrForeignValueKind::Void:
    break;
  case IrForeignValueKind::Bool:
    emit(0x53001C00u); // UXTB w0, w0
    emitCompareRegZero(0);
    emit(0x9A9F07E0u); // CSET x0, NE
    emitMovReg(9, 0);
    break;
  case IrForeignValueKind::F32:
    emit(0x1E260000u | 9u); // FMOV W9, S0
    break;
  case IrForeignValueKind::F64:
    emit(0x9E660000u | 9u); // FMOV X9, D0
    break;
  default:
    if (const uint32_t extend = foreign_arm64::extendWord(import.returnKind, 0); extend != 0) {
      emit(extend);
    }
    emitMovReg(9, 0);
    break;
  }
  for (size_t k = held.size(); k-- > 0;) {
    switch (held[k].kind) {
    case Held::Copy:
      emitAddRegImm(31, 31, static_cast<uint16_t>(held[k].bytes));
      break;
    case Held::Widen: {
      emit(0xF8410400u | (31u << 5) | 10u); // LDR x10, [sp], #16
      emitCompareRegZero(10);
      const size_t jumpNull = emitCondBranchPlaceholder(CondCode::Eq);
      emit(encodeLdrRegBase(11, 10, 0));
      emit(foreign_arm64::extendWord(held[k].pointee, 11));
      emit(encodeStrRegBase(11, 10, 0));
      patchCondBranch(jumpNull, static_cast<int32_t>(currentWordIndex() - jumpNull), CondCode::Eq);
      break;
    }
    case Held::ResultAddress:
      emit(0xF8410400u | (31u << 5) | 10u); // LDR x10, [sp], #16
      if (resultShape.shape == foreign_arm64::StructClass::Hfa) {
        for (size_t f = 0; f < resultShape.fields.size(); ++f) {
          emit(foreign_arm64::floatMemoryWord(false,
                                              resultShape.hfaKind,
                                              static_cast<uint8_t>(f),
                                              10,
                                              resultShape.fields[f].offset));
        }
      } else {
        emitStoreBytes(0, 10, 0, std::min<uint32_t>(8, resultShape.size));
        if (resultShape.size > 8) {
          emitStoreBytes(1, 10, 8, resultShape.size - 8);
        }
      }
      break;
    }
  }
  if (import.returnKind != IrForeignValueKind::Void) {
    emitPushReg(9);
  }
  return true;
}

// LoadWidth: the address is popped and the value of `kind` read from it at its real width is pushed, widened into a
// 64-bit slot (a signed integer by its sign, an unsigned one by zeros, a float as its bits, a bool as 0 or 1).
inline bool Arm64Emitter::emitLoadWidth(IrForeignValueKind kind, std::string &error) {
  emitPopReg(0);
  const uint32_t base = 0u << 5;
  uint32_t load = 0;
  switch (kind) {
  case IrForeignValueKind::I8:
    load = 0x39800000u; // LDRSB x1, [x0]
    break;
  case IrForeignValueKind::I16:
    load = 0x79800000u; // LDRSH x1, [x0]
    break;
  case IrForeignValueKind::I32:
    load = 0xB9800000u; // LDRSW x1, [x0]
    break;
  case IrForeignValueKind::U8:
  case IrForeignValueKind::Bool:
    load = 0x39400000u; // LDRB w1, [x0]
    break;
  case IrForeignValueKind::U16:
    load = 0x79400000u; // LDRH w1, [x0]
    break;
  case IrForeignValueKind::U32:
  case IrForeignValueKind::F32:
    load = 0xB9400000u; // LDR w1, [x0]
    break;
  case IrForeignValueKind::I64:
  case IrForeignValueKind::U64:
  case IrForeignValueKind::F64:
  case IrForeignValueKind::Pointer:
    load = 0xF9400000u; // LDR x1, [x0]
    break;
  case IrForeignValueKind::Void:
    error = "native backend found a LoadWidth of void";
    return false;
  }
  emit(load | base | 1u);
  if (kind == IrForeignValueKind::Bool) {
    emitCompareRegZero(1);
    emit(0x9A9F07E1u); // CSET x1, NE
  }
  emitPushReg(1);
  return true;
}

// StoreWidth: the value (on top) and the address are popped, the value is written cut to the width of `kind`, and
// the value is pushed back.
inline bool Arm64Emitter::emitStoreWidth(IrForeignValueKind kind, std::string &error) {
  emitPopReg(0);
  emitPopReg(1);
  uint32_t store = 0;
  switch (kind) {
  case IrForeignValueKind::I8:
  case IrForeignValueKind::U8:
  case IrForeignValueKind::Bool:
    store = 0x39000000u; // STRB w0, [x1]
    break;
  case IrForeignValueKind::I16:
  case IrForeignValueKind::U16:
    store = 0x79000000u; // STRH w0, [x1]
    break;
  case IrForeignValueKind::I32:
  case IrForeignValueKind::U32:
  case IrForeignValueKind::F32:
    store = 0xB9000000u; // STR w0, [x1]
    break;
  case IrForeignValueKind::I64:
  case IrForeignValueKind::U64:
  case IrForeignValueKind::F64:
  case IrForeignValueKind::Pointer:
    store = 0xF9000000u; // STR x0, [x1]
    break;
  case IrForeignValueKind::Void:
    error = "native backend found a StoreWidth of void";
    return false;
  }
  emit(store | (1u << 5) | 0u);
  emitPushReg(0);
  return true;
}
