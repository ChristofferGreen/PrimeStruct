#define FAST_LOCAL_LOCAL_STORE(NAME, EXPR, LENGTH)                                                 \
  case NAME:                                                                                       \
    lbl_##NAME : {                                                                                 \
      const uint64_t lhs = locals[inst.a];                                                         \
      const uint64_t rhs = locals[inst.b];                                                         \
      locals[inst.imm] = (EXPR);                                                                   \
      ip += (LENGTH);                                                                              \
      DISPATCH();                                                                                  \
    }
      FAST_LOCAL_LOCAL_STORE(FastOpLocalAddLocalStore, lhs + rhs, 4)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalSubLocalStore, lhs - rhs, 4)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalMulLocalStore, lhs * rhs, 4)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalAddLocalSextStore, sext32(lhs + rhs), 5)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalSubLocalSextStore, sext32(lhs - rhs), 5)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalMulLocalSextStore, sext32(lhs * rhs), 5)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalAddLocalStoreF64, pureF64(IrOpcode::AddF64, lhs, rhs), 4)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalSubLocalStoreF64, pureF64(IrOpcode::SubF64, lhs, rhs), 4)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalMulLocalStoreF64, pureF64(IrOpcode::MulF64, lhs, rhs), 4)
      FAST_LOCAL_LOCAL_STORE(FastOpLocalDivLocalStoreF64, pureF64(IrOpcode::DivF64, lhs, rhs), 4)
#undef FAST_LOCAL_LOCAL_STORE
#define FAST_LOCAL_IMM_STORE_F64(NAME, OPCODE)                                                     \
  case NAME:                                                                                       \
    lbl_##NAME : locals[inst.b] = pureF64(IrOpcode::OPCODE, locals[inst.a], inst.imm);             \
    ip += 4;                                                                                       \
    DISPATCH();
      FAST_LOCAL_IMM_STORE_F64(FastOpLocalAddImmStoreF64, AddF64)
      FAST_LOCAL_IMM_STORE_F64(FastOpLocalSubImmStoreF64, SubF64)
      FAST_LOCAL_IMM_STORE_F64(FastOpLocalMulImmStoreF64, MulF64)
      FAST_LOCAL_IMM_STORE_F64(FastOpLocalDivImmStoreF64, DivF64)
#undef FAST_LOCAL_IMM_STORE_F64
#define FAST_STACK_STORE(NAME, EXPR, LENGTH)                                                       \
  case NAME:                                                                                       \
    lbl_##NAME : {                                                                                 \
      const uint64_t lhs = sp[-2];                                                                 \
      const uint64_t rhs = sp[-1];                                                                 \
      sp -= 2;                                                                                     \
      locals[inst.a] = (EXPR);                                                                     \
      ip += (LENGTH);                                                                              \
      DISPATCH();                                                                                  \
    }
      FAST_STACK_STORE(FastOpAddStore, lhs + rhs, 2)
      FAST_STACK_STORE(FastOpSubStore, lhs - rhs, 2)
      FAST_STACK_STORE(FastOpMulStore, lhs * rhs, 2)
      FAST_STACK_STORE(FastOpAddSextStore, sext32(lhs + rhs), 3)
      FAST_STACK_STORE(FastOpSubSextStore, sext32(lhs - rhs), 3)
      FAST_STACK_STORE(FastOpMulSextStore, sext32(lhs * rhs), 3)
      FAST_STACK_STORE(FastOpAddStoreF64, pureF64(IrOpcode::AddF64, lhs, rhs), 2)
      FAST_STACK_STORE(FastOpSubStoreF64, pureF64(IrOpcode::SubF64, lhs, rhs), 2)
      FAST_STACK_STORE(FastOpMulStoreF64, pureF64(IrOpcode::MulF64, lhs, rhs), 2)
      FAST_STACK_STORE(FastOpDivStoreF64, pureF64(IrOpcode::DivF64, lhs, rhs), 2)
#undef FAST_STACK_STORE
    case FastOpLocalNegStoreF64:
    lbl_FastOpLocalNegStoreF64:
      locals[inst.b] = pureF64(IrOpcode::NegF64, locals[inst.a], locals[inst.a]);
      ip += 3;
      DISPATCH();

    // Dense (stride-1) register-to-register opcodes emitted directly from SsaModule.
    case FastOpSsaCopy:
    lbl_FastOpSsaCopy:
      locals[inst.b] = locals[inst.a];
      ++ip;
      DISPATCH();
    case FastOpSsaImm:
    lbl_FastOpSsaImm:
      locals[inst.a] = inst.imm;
      ++ip;
      DISPATCH();
    case FastOpSsaJmpZero:
    lbl_FastOpSsaJmpZero:
      COND_JUMP(locals[inst.a] != 0, 1, current->code.data() + inst.b);
    case FastOpSsaAdd:
    lbl_FastOpSsaAdd:
      locals[inst.imm] = locals[inst.a] + locals[inst.b];
      ++ip;
      DISPATCH();
    case FastOpSsaSub:
    lbl_FastOpSsaSub:
      locals[inst.imm] = locals[inst.a] - locals[inst.b];
      ++ip;
      DISPATCH();
    case FastOpSsaMul:
    lbl_FastOpSsaMul:
      locals[inst.imm] = locals[inst.a] * locals[inst.b];
      ++ip;
      DISPATCH();
    case FastOpSsaAddSext:
    lbl_FastOpSsaAddSext:
      locals[inst.imm] = sext32(locals[inst.a] + locals[inst.b]);
      ++ip;
      DISPATCH();
    case FastOpSsaSubSext:
    lbl_FastOpSsaSubSext:
      locals[inst.imm] = sext32(locals[inst.a] - locals[inst.b]);
      ++ip;
      DISPATCH();
    case FastOpSsaMulSext:
    lbl_FastOpSsaMulSext:
      locals[inst.imm] = sext32(locals[inst.a] * locals[inst.b]);
      ++ip;
      DISPATCH();
    case FastOpSsaAddImm:
    lbl_FastOpSsaAddImm:
      locals[inst.b] = locals[inst.a] + inst.imm;
      ++ip;
      DISPATCH();
    case FastOpSsaSubImm:
    lbl_FastOpSsaSubImm:
      locals[inst.b] = locals[inst.a] - inst.imm;
      ++ip;
      DISPATCH();
    case FastOpSsaMulImm:
    lbl_FastOpSsaMulImm:
      locals[inst.b] = locals[inst.a] * inst.imm;
      ++ip;
      DISPATCH();
    case FastOpSsaAddImmSext:
    lbl_FastOpSsaAddImmSext:
      locals[inst.b] = sext32(locals[inst.a] + inst.imm);
      ++ip;
      DISPATCH();
    case FastOpSsaSubImmSext:
    lbl_FastOpSsaSubImmSext:
      locals[inst.b] = sext32(locals[inst.a] - inst.imm);
      ++ip;
      DISPATCH();
    case FastOpSsaMulImmSext:
    lbl_FastOpSsaMulImmSext:
      locals[inst.b] = sext32(locals[inst.a] * inst.imm);
      ++ip;
      DISPATCH();
    case FastOpSsaAddF64:
    lbl_FastOpSsaAddF64:
      locals[inst.imm] = pureF64(IrOpcode::AddF64, locals[inst.a], locals[inst.b]);
      ++ip;
      DISPATCH();
    case FastOpSsaSubF64:
    lbl_FastOpSsaSubF64:
      locals[inst.imm] = pureF64(IrOpcode::SubF64, locals[inst.a], locals[inst.b]);
      ++ip;
      DISPATCH();
    case FastOpSsaMulF64:
    lbl_FastOpSsaMulF64:
      locals[inst.imm] = pureF64(IrOpcode::MulF64, locals[inst.a], locals[inst.b]);
      ++ip;
      DISPATCH();
    case FastOpSsaDivF64:
    lbl_FastOpSsaDivF64:
      locals[inst.imm] = pureF64(IrOpcode::DivF64, locals[inst.a], locals[inst.b]);
      ++ip;
      DISPATCH();
    case FastOpSsaAddImmF64:
    lbl_FastOpSsaAddImmF64:
      locals[inst.b] = pureF64(IrOpcode::AddF64, locals[inst.a], inst.imm);
      ++ip;
      DISPATCH();
    case FastOpSsaSubImmF64:
    lbl_FastOpSsaSubImmF64:
      locals[inst.b] = pureF64(IrOpcode::SubF64, locals[inst.a], inst.imm);
      ++ip;
      DISPATCH();
    case FastOpSsaMulImmF64:
    lbl_FastOpSsaMulImmF64:
      locals[inst.b] = pureF64(IrOpcode::MulF64, locals[inst.a], inst.imm);
      ++ip;
      DISPATCH();
    case FastOpSsaDivImmF64:
    lbl_FastOpSsaDivImmF64:
      locals[inst.b] = pureF64(IrOpcode::DivF64, locals[inst.a], inst.imm);
      ++ip;
      DISPATCH();
    case FastOpSsaNegF64:
    lbl_FastOpSsaNegF64:
      locals[inst.b] = pureF64(IrOpcode::NegF64, locals[inst.a], locals[inst.a]);
      ++ip;
      DISPATCH();
    case FastOpSsaRetI32:
    lbl_FastOpSsaRetI32:
      returnValue = sext32(locals[inst.a]);
      goto return_to_caller;
    case FastOpSsaRetI64:
    lbl_FastOpSsaRetI64:
      returnValue = locals[inst.a];
      goto return_to_caller;
    case FastOpSsaRetF32:
    lbl_FastOpSsaRetF32:
      returnValue = static_cast<uint64_t>(static_cast<uint32_t>(locals[inst.a]));
      goto return_to_caller;
    case FastOpSsaLoadIndirect:
    lbl_FastOpSsaLoadIndirect:
      {
        uint64_t *slot = nullptr;
        if (!indirectSlot(locals[inst.a], slot)) [[unlikely]] {
          return false;
        }
        locals[inst.b] = *slot;
        ++ip;
        DISPATCH();
      }
    case FastOpSsaStoreIndirect:
    lbl_FastOpSsaStoreIndirect:
      {
        uint64_t *slot = nullptr;
        if (!indirectSlot(locals[inst.a], slot)) [[unlikely]] {
          return false;
        }
        *slot = locals[inst.b];
        ++ip;
        DISPATCH();
      }
    case FastOpSsaCall1:
    lbl_FastOpSsaCall1:
      STOP_IF_REQUESTED();
      *sp++ = locals[inst.a];
      callee = &functions[static_cast<size_t>(inst.imm)];
      calleeReturnsValue = true;
      goto enter_call;
    case FastOpSsaLoadStringByte:
    lbl_FastOpSsaLoadStringByte:
      {
        const std::string *text = nullptr;
        if (!resolveString(inst.imm, text)) {
          return false;
        }
        const uint64_t position = locals[inst.a];
        if (position >= text->size()) {
          FAULT("string index out of bounds in IR");
        }
        locals[inst.b] = static_cast<uint8_t>((*text)[static_cast<size_t>(position)]);
        ++ip;
        DISPATCH();
      }
#define FAST_CASE_SSA_JMP_CMP_IMM(N, O)                                                            \
  case FastOpSsaJmpCmpImm##N:                                                                      \
    lbl_FastOpSsaJmpCmpImm##N                                                                      \
        : COND_JUMP(static_cast<int64_t>(locals[inst.a]) O static_cast<int64_t>(inst.imm),         \
                    1,                                                                             \
                    current->code.data() + inst.b);
#define FAST_CASE_SSA_JMP_CMP(N, O)                                                                \
  case FastOpSsaJmpCmp##N:                                                                         \
    lbl_FastOpSsaJmpCmp##N                                                                         \
        : COND_JUMP(static_cast<int64_t>(locals[inst.a]) O static_cast<int64_t>(locals[inst.b]),   \
                    1,                                                                             \
                    current->code.data() + inst.imm);
      FAST_CMPS(FAST_CASE_SSA_JMP_CMP_IMM)
      FAST_CMPS(FAST_CASE_SSA_JMP_CMP)
#undef FAST_CASE_SSA_JMP_CMP_IMM
    case FastOpSsaSimdCopy:
    lbl_FastOpSsaSimdCopy:
      simdLocals[inst.b] = simdLocals[inst.a];
      ++ip;
      DISPATCH();
    case FastOpSsaSimd:
    lbl_FastOpSsaSimd:
      if (!executeFastSimdOp(
              current->simdDescs[inst.imm], locals, simdLocals, host, noLocals, error))
          [[unlikely]] {
        return false;
      }
      ++ip;
      DISPATCH();
