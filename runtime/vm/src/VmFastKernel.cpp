#include "VmFastKernel.h"
#include "VmFastKernelProgram.h"

#include "primec/ir/IrCfg.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/runtime/VmHeapCore.h"
#include "primec/runtime/VmStringLookup.h"
#include "VmKernelSelection.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <string_view>
#include <vector>

namespace primec {
namespace testing {
namespace {
std::atomic<bool> FastKernelEnabled{true};
std::atomic<uint64_t> FastTaskRuns{0};
} // namespace

void setVmFastKernelEnabled(bool enabled) {
  FastKernelEnabled.store(enabled, std::memory_order_relaxed);
}

uint64_t vmFastTaskRunCount() {
  return FastTaskRuns.load(std::memory_order_relaxed);
}

} // namespace testing

namespace vm_detail {

void noteVmFastTaskRun() {
  testing::FastTaskRuns.fetch_add(1, std::memory_order_relaxed);
}

bool vmFastKernelEnabled() {
  if (!testing::FastKernelEnabled.load(std::memory_order_relaxed)) {
    return false;
  }
  // Diagnostic switch for comparing the two kernels from the command line, e.g.
  // scripts/checks/differential_opt_check.py --baseline-kernel step.
  const char *selection = std::getenv("PRIMEVM_KERNEL");
  return selection == nullptr || std::string_view(selection) != "step";
}

namespace {

constexpr size_t InitialStackSlots = 4096;

#define OP(name) static_cast<uint16_t>(IrOpcode::name)

// Every FastOp and IrOpcode value is below this, so the dispatch table needs no bounds check.
constexpr size_t VmFastDispatchSlots = 0x200;
static_assert(FastOpEnd <= VmFastDispatchSlots, "dispatch table too small for the fused opcodes");
static_assert(static_cast<size_t>(IrOpcode::SextI32) < 0x100,
              "IR opcodes must stay below the fused range");

// Float arithmetic with the shared pure semantics; the opcode is a constant at every use, so the
// switch inside folds away.
inline uint64_t pureF64(IrOpcode op, uint64_t lhs, uint64_t rhs) {
  uint64_t value = 0;
  (void)evalPureOpcode(op, lhs, rhs, value);
  return value;
}

// Fault messages are built out of line so the handlers that can fault stay small.
[[gnu::cold, gnu::noinline]] bool
addressFault(std::string &error, const char *message, uint64_t address) {
  error = message + std::to_string(address);
  return false;
}

} // namespace

// Threaded dispatch uses the GNU labels-as-values extension (clang and GCC).
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wgnu-label-as-value"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif

// Runs `task` until its root function returns, a trap, or (with `forTasks`) an opcode of the task scheduler. A
// plain run is one task that never suspends. The loop keeps the stack, the arena and the frames in locals and
// hands them back to `task` only when it suspends.
// `Poll` is the threads-mode instantiation: calls and jumps that go back look at the task's stop flags. The default
// one compiles to the loop without them.
template <bool Poll>
VM_FAST_LOOP_ATTRIBUTES static bool runVmFastTaskImpl(const IrModule &module,
                                                      VmKernelHost &host,
                                                      const std::vector<FastFunction> &functions,
                                                      VmFastTask &task,
                                                      bool forTasks,
                                                      uint64_t &result,
                                                      VmFastRunOutcome &outcome,
                                                      std::string &error) {
  outcome = VmFastRunOutcome::Finished;
  const size_t maxCallDepth = host.maxCallDepth();
  constexpr uint64_t slotBytes = IrSlotBytes;
  static_assert((IrSlotBytes & (IrSlotBytes - 1)) == 0, "slot size must be a power of two");
  const uint64_t argc =
      static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(host.argumentCount())));
  const auto resolveString = [&](uint64_t index, const std::string *&text) {
    return resolveVmString(module, index, text, error);
  };

  [[maybe_unused]] const std::atomic<bool> *const stopFlag = task.stop;
  [[maybe_unused]] const std::atomic<bool> *const cancelFlag = task.cancel;
  // True when the run is ending: the stop flag a fault or the main task's return sets, or the embedder's cancel.
  [[maybe_unused]] const auto stopRequested = [&]() {
    return stopFlag->load(std::memory_order_relaxed) ||
           (cancelFlag != nullptr && cancelFlag->load(std::memory_order_relaxed));
  };
  const FastFunction *current = task.current;
  std::vector<uint64_t> stack = std::move(task.stack);
  const size_t usedSlots = stack.size();
  // Room above the operands for the function's deepest use (a call checks the callee's the same way).
  const size_t stackWanted = usedSlots + current->stackHeadroom +
                             current->function->parameterCount +
                             (forTasks ? size_t{64} : InitialStackSlots);
  if (stack.size() < stackWanted) {
    stack.resize(stackWanted, 0);
  }
  uint64_t *sp = stack.data() + usedSlots;
  std::vector<uint64_t> localsArena = std::move(task.localsArena);
  std::vector<FastFrame> frames = std::move(task.frames);
  frames.reserve(forTasks ? size_t{8} : size_t{64});
  std::vector<uint64_t> scratch;
  std::vector<uint64_t> noLocals;
  std::vector<uint64_t> frameLocalsCopy;

  size_t localsBase = task.localsBase;
  if (localsArena.size() < localsBase + std::max<size_t>(current->localCount, 4)) {
    localsArena.resize(localsBase + std::max<size_t>(current->localCount, 4), 0);
  }
  uint64_t *locals = localsArena.data() + localsBase;
  const FastInst *ip = task.ip;
  const FastFunction *callee = nullptr;
  bool calleeReturnsValue = false;

  // The slot an indirect address names, or false with the fault in `error`.
  const auto indirectSlot = [&](uint64_t address, uint64_t *&slot) -> bool {
    if ((address & (slotBytes - 1)) != 0) [[unlikely]] {
      return addressFault(error, "unaligned indirect address in IR: ", address);
    }
    if ((address & (uint64_t{1} << 63)) != 0) {
      return host.resolveIndirectAddress(address, noLocals, slot, error);
    }
    // Local addresses number the locals arena, so an address of a caller's local stays valid in its callees.
    // Every live frame's locals lie below the end of the current frame's. Address 0 wraps the index to the
    // largest value, so it faults with the rest.
    const uint64_t index = address / slotBytes - 1;
    if (index >= localsBase + current->localCount) [[unlikely]] {
      return addressFault(error, "invalid indirect address in IR: ", address);
    }
    slot = localsArena.data() + index;
    return true;
  };

  // Reserves `extra` operand slots above sp, moving the stack if it must grow.
  const auto ensureStack = [&](size_t extra) {
    const size_t used = static_cast<size_t>(sp - stack.data());
    if (used + extra > stack.size()) {
      stack.resize(std::max(stack.size() * 2, used + extra));
      sp = stack.data() + used;
    }
  };

#define FAULT(message)                                                                             \
  do {                                                                                             \
    error = (message);                                                                             \
    return false;                                                                                  \
  } while (0)

  // Threaded dispatch: every case ends by jumping straight to the next instruction's
  // handler through this table, which gives each opcode its own indirect branch for the
  // predictor instead of one shared by the whole switch. Opcodes without a case of their
  // own (pure arithmetic and host calls) go to the generic tail.
  // The table is filled once per process (a run with tasks enters this function at every switch point), which
  // is why the function must not be cloned or inlined: the label addresses belong to this one body.
  static const void *table[VmFastDispatchSlots];
  static std::atomic<bool> tableReady{false};
  static std::mutex tableMutex;
  if (!tableReady.load(std::memory_order_acquire)) {
    const std::lock_guard<std::mutex> lock(tableMutex);
    if (!tableReady.load(std::memory_order_relaxed)) {
      for (const void *&entry : table) {
        entry = &&lbl_generic;
      }
      table[OP(PushI32)] = &&lbl_PushI32;
      table[OP(PushI64)] = &&lbl_PushI64;
      table[OP(PushF32)] = &&lbl_PushF32;
      table[OP(PushF64)] = &&lbl_PushF64;
      table[OP(PushArgc)] = &&lbl_PushArgc;
      table[OP(LoadLocal)] = &&lbl_LoadLocal;
      table[OP(StoreLocal)] = &&lbl_StoreLocal;
      table[OP(AddressOfLocal)] = &&lbl_AddressOfLocal;
      table[OP(Dup)] = &&lbl_Dup;
      table[OP(Pop)] = &&lbl_Pop;
      table[OP(Jump)] = &&lbl_Jump;
      table[OP(JumpIfZero)] = &&lbl_JumpIfZero;
      table[FastOpStoreLocalDupPop] = &&lbl_FastOpStoreLocalDupPop;
      table[FastOpStoreLocalImm] = &&lbl_FastOpStoreLocalImm;
      table[FastOpCopyLocal] = &&lbl_FastOpCopyLocal;
      table[FastOpJmpLocalZero] = &&lbl_FastOpJmpLocalZero;
      table[FastOpPushLocalAddImm] = &&lbl_FastOpPushLocalAddImm;
      table[FastOpPushLocalSubImm] = &&lbl_FastOpPushLocalSubImm;
      table[FastOpPushLocalMulImm] = &&lbl_FastOpPushLocalMulImm;
      table[FastOpPushLocalAddLocal] = &&lbl_FastOpPushLocalAddLocal;
      table[FastOpPushLocalSubLocal] = &&lbl_FastOpPushLocalSubLocal;
      table[FastOpPushLocalMulLocal] = &&lbl_FastOpPushLocalMulLocal;
      table[FastOpLocalAddImmStore] = &&lbl_FastOpLocalAddImmStore;
      table[FastOpLocalSubImmStore] = &&lbl_FastOpLocalSubImmStore;
      table[FastOpPushLocalAddImmSext] = &&lbl_FastOpPushLocalAddImmSext;
      table[FastOpPushLocalSubImmSext] = &&lbl_FastOpPushLocalSubImmSext;
      table[FastOpPushLocalMulImmSext] = &&lbl_FastOpPushLocalMulImmSext;
      table[FastOpPushLocalAddLocalSext] = &&lbl_FastOpPushLocalAddLocalSext;
      table[FastOpPushLocalSubLocalSext] = &&lbl_FastOpPushLocalSubLocalSext;
      table[FastOpPushLocalMulLocalSext] = &&lbl_FastOpPushLocalMulLocalSext;
      table[FastOpLocalAddImmStoreSext] = &&lbl_FastOpLocalAddImmStoreSext;
      table[FastOpLocalSubImmStoreSext] = &&lbl_FastOpLocalSubImmStoreSext;
      table[FastOpLocalStringByteStore] = &&lbl_FastOpLocalStringByteStore;
      table[FastOpPushLocalStringByte] = &&lbl_FastOpPushLocalStringByte;
#define FAST_TABLE_ENTRY(N) table[N] = &&lbl_##N;
  FAST_STORE_FORMS(FAST_TABLE_ENTRY)
#undef FAST_TABLE_ENTRY
  table[FastOpSwitchLocal] = &&lbl_FastOpSwitchLocal;
  table[FastOpAddSext] = &&lbl_FastOpAddSext;
  table[FastOpSubSext] = &&lbl_FastOpSubSext;
  table[FastOpMulSext] = &&lbl_FastOpMulSext;
  table[FastOpPushLocalAddLocalF64] = &&lbl_FastOpPushLocalAddLocalF64;
  table[FastOpPushLocalSubLocalF64] = &&lbl_FastOpPushLocalSubLocalF64;
  table[FastOpPushLocalMulLocalF64] = &&lbl_FastOpPushLocalMulLocalF64;
  table[FastOpPushLocalDivLocalF64] = &&lbl_FastOpPushLocalDivLocalF64;
  table[FastOpPushLocalAddImmF64] = &&lbl_FastOpPushLocalAddImmF64;
  table[FastOpPushLocalSubImmF64] = &&lbl_FastOpPushLocalSubImmF64;
  table[FastOpPushLocalMulImmF64] = &&lbl_FastOpPushLocalMulImmF64;
  table[FastOpPushLocalDivImmF64] = &&lbl_FastOpPushLocalDivImmF64;
  table[OP(AddI32)] = &&lbl_AddI32;
  table[OP(AddI64)] = &&lbl_AddI64;
  table[OP(SubI32)] = &&lbl_SubI32;
  table[OP(SubI64)] = &&lbl_SubI64;
  table[OP(MulI32)] = &&lbl_MulI32;
  table[OP(MulI64)] = &&lbl_MulI64;
  table[OP(NegI32)] = &&lbl_NegI32;
  table[OP(NegI64)] = &&lbl_NegI64;
  table[OP(SextI32)] = &&lbl_SextI32;
  table[OP(CmpEqI32)] = &&lbl_CmpEqI32;
  table[OP(CmpEqI64)] = &&lbl_CmpEqI64;
  table[OP(CmpNeI32)] = &&lbl_CmpNeI32;
  table[OP(CmpNeI64)] = &&lbl_CmpNeI64;
  table[OP(CmpLtI32)] = &&lbl_CmpLtI32;
  table[OP(CmpLtI64)] = &&lbl_CmpLtI64;
  table[OP(CmpLeI32)] = &&lbl_CmpLeI32;
  table[OP(CmpLeI64)] = &&lbl_CmpLeI64;
  table[OP(CmpGtI32)] = &&lbl_CmpGtI32;
  table[OP(CmpGtI64)] = &&lbl_CmpGtI64;
  table[OP(CmpGeI32)] = &&lbl_CmpGeI32;
  table[OP(CmpGeI64)] = &&lbl_CmpGeI64;
  table[OP(CmpLtU64)] = &&lbl_CmpLtU64;
  table[OP(CmpLeU64)] = &&lbl_CmpLeU64;
  table[OP(CmpGtU64)] = &&lbl_CmpGtU64;
  table[OP(CmpGeU64)] = &&lbl_CmpGeU64;
  table[OP(LoadIndirect)] = &&lbl_LoadIndirect;
  table[OP(StoreIndirect)] = &&lbl_StoreIndirect;
  table[OP(LoadU8)] = &&lbl_LoadU8;
  table[OP(StoreU8)] = &&lbl_StoreU8;
  table[OP(HeapAllocBytes)] = &&lbl_HeapAllocBytes;
  table[OP(HeapAlloc)] = &&lbl_HeapAlloc;
  table[OP(HeapFree)] = &&lbl_HeapFree;
  table[OP(HeapRealloc)] = &&lbl_HeapRealloc;
  table[OP(LoadStringByte)] = &&lbl_LoadStringByte;
  table[OP(LoadStringByteDynamic)] = &&lbl_LoadStringByteDynamic;
  table[OP(LoadStringLength)] = &&lbl_LoadStringLength;
  table[OP(Call)] = &&lbl_Call;
  table[OP(CallVoid)] = &&lbl_CallVoid;
  table[OP(CallIndirect)] = &&lbl_CallIndirect;
  table[OP(CallIndirectVoid)] = &&lbl_CallIndirectVoid;
  table[OP(FunctionAddress)] = &&lbl_FunctionAddress;
  table[OP(ReturnVoid)] = &&lbl_ReturnVoid;
  table[OP(Trap)] = &&lbl_Trap;
  table[OP(ReturnI32)] = &&lbl_ReturnI32;
  table[OP(ReturnI64)] = &&lbl_ReturnI64;
  table[OP(ReturnF32)] = &&lbl_ReturnF32;
  table[OP(ReturnF64)] = &&lbl_ReturnF64;
  table[FastOpMissingReturn] = &&lbl_FastOpMissingReturn;
#define FAST_TABLE_FLOAT(N) table[OP(N)] = &&lbl_##N;
  FAST_FLOAT_BINARY(FAST_TABLE_FLOAT)
  FAST_FLOAT_UNARY(FAST_TABLE_FLOAT)
#undef FAST_TABLE_FLOAT
  table[OP(FmaF32)] = &&lbl_FmaF32;
  table[OP(FmaF64)] = &&lbl_FmaF64;
#define FAST_TABLE_CMP(N, O)                                                                       \
  table[FastOpStoreJmpCmpLocalImm##N] = &&lbl_FastOpStoreJmpCmpLocalImm##N;                        \
  table[FastOpJmpCmpLocalImm##N] = &&lbl_FastOpJmpCmpLocalImm##N;                                  \
  table[FastOpJmpCmpLocalLocal##N] = &&lbl_FastOpJmpCmpLocalLocal##N;                              \
  table[FastOpJmpCmp##N] = &&lbl_FastOpJmpCmp##N;                                                  \
  table[FastOpSsaJmpCmpImm##N] = &&lbl_FastOpSsaJmpCmpImm##N;                                      \
  table[FastOpSsaJmpCmp##N] = &&lbl_FastOpSsaJmpCmp##N;
  FAST_CMPS(FAST_TABLE_CMP)
#undef FAST_TABLE_CMP
  table[FastOpSsaCopy] = &&lbl_FastOpSsaCopy;
  table[FastOpSsaImm] = &&lbl_FastOpSsaImm;
  table[FastOpSsaJmpZero] = &&lbl_FastOpSsaJmpZero;
  table[FastOpSsaAdd] = &&lbl_FastOpSsaAdd;
  table[FastOpSsaSub] = &&lbl_FastOpSsaSub;
  table[FastOpSsaMul] = &&lbl_FastOpSsaMul;
  table[FastOpSsaAddSext] = &&lbl_FastOpSsaAddSext;
  table[FastOpSsaSubSext] = &&lbl_FastOpSsaSubSext;
  table[FastOpSsaMulSext] = &&lbl_FastOpSsaMulSext;
  table[FastOpSsaAddImm] = &&lbl_FastOpSsaAddImm;
  table[FastOpSsaSubImm] = &&lbl_FastOpSsaSubImm;
  table[FastOpSsaMulImm] = &&lbl_FastOpSsaMulImm;
  table[FastOpSsaAddImmSext] = &&lbl_FastOpSsaAddImmSext;
  table[FastOpSsaSubImmSext] = &&lbl_FastOpSsaSubImmSext;
  table[FastOpSsaMulImmSext] = &&lbl_FastOpSsaMulImmSext;
  table[FastOpSsaAddF64] = &&lbl_FastOpSsaAddF64;
  table[FastOpSsaSubF64] = &&lbl_FastOpSsaSubF64;
  table[FastOpSsaMulF64] = &&lbl_FastOpSsaMulF64;
  table[FastOpSsaDivF64] = &&lbl_FastOpSsaDivF64;
  table[FastOpSsaAddImmF64] = &&lbl_FastOpSsaAddImmF64;
  table[FastOpSsaSubImmF64] = &&lbl_FastOpSsaSubImmF64;
  table[FastOpSsaMulImmF64] = &&lbl_FastOpSsaMulImmF64;
  table[FastOpSsaDivImmF64] = &&lbl_FastOpSsaDivImmF64;
  table[FastOpSsaNegF64] = &&lbl_FastOpSsaNegF64;
  table[FastOpSsaRetI32] = &&lbl_FastOpSsaRetI32;
  table[FastOpSsaRetI64] = &&lbl_FastOpSsaRetI64;
  table[FastOpSsaRetF32] = &&lbl_FastOpSsaRetF32;
  table[FastOpSsaLoadIndirect] = &&lbl_FastOpSsaLoadIndirect;
  table[FastOpSsaStoreIndirect] = &&lbl_FastOpSsaStoreIndirect;
  table[FastOpSsaCall1] = &&lbl_FastOpSsaCall1;
  table[FastOpSsaLoadStringByte] = &&lbl_FastOpSsaLoadStringByte;
  for (const IrOpcode switchOp : {IrOpcode::TaskSpawn,
                                  IrOpcode::TaskWait,
                                  IrOpcode::AtomicLoad,
                                  IrOpcode::AtomicStore,
                                  IrOpcode::AtomicAdd,
                                  IrOpcode::AtomicExchange,
                                  IrOpcode::AtomicCompareExchange,
                                  IrOpcode::MutexLock,
                                  IrOpcode::MutexUnlock,
                                  IrOpcode::ConditionWait,
                                  IrOpcode::ConditionNotify}) {
    table[static_cast<uint16_t>(switchOp)] = &&lbl_switch_point;
  }
  tableReady.store(true, std::memory_order_release);
    }
  }
#define DISPATCH()                                                                                 \
  do {                                                                                             \
    instp = ip;                                                                                    \
    goto *table[instp->op];                                                                        \
  } while (0)
#define inst (*instp)
  // Ends the run's loop for this task when a threads-mode poll finds a stop; `ip` still names the current instruction.
#define STOP_IF_REQUESTED()                                                                        \
  do {                                                                                             \
    if constexpr (Poll) {                                                                          \
      if (stopRequested()) [[unlikely]] {                                                          \
        outcome = VmFastRunOutcome::Stopped;                                                       \
        return true;                                                                               \
      }                                                                                            \
    }                                                                                              \
  } while (0)
  // Continues at `target`; a jump that goes back (to this instruction or before it) polls in threads mode.
#define JUMP_TO(target)                                                                            \
  do {                                                                                             \
    const FastInst *const jumpTarget = (target);                                                   \
    if constexpr (Poll) {                                                                          \
      if (jumpTarget <= ip) {                                                                      \
        STOP_IF_REQUESTED();                                                                       \
      }                                                                                            \
    }                                                                                              \
    ip = jumpTarget;                                                                               \
    DISPATCH();                                                                                    \
  } while (0)
  // Falls through by `length` instructions when `fall` holds, else jumps to `target`.
#define COND_JUMP(fall, length, target)                                                            \
  do {                                                                                             \
    if constexpr (Poll) {                                                                          \
      if (fall) {                                                                                  \
        ip += (length);                                                                            \
        DISPATCH();                                                                                \
      }                                                                                            \
      JUMP_TO(target);                                                                             \
    } else {                                                                                       \
      ip = (fall) ? ip + (length) : (target);                                                      \
      DISPATCH();                                                                                  \
    }                                                                                              \
  } while (0)
  const FastInst *instp = ip;

  error.clear();
  uint64_t returnValue = 0;
  for (;;) {
    instp = ip;
    switch (instp->op) {
    case OP(PushI32):
    lbl_PushI32:
      *sp++ = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(inst.imm)));
      ++ip;
      DISPATCH();
    case OP(PushI64):
    lbl_PushI64:
    case OP(PushF32):
    lbl_PushF32:
    case OP(PushF64):
    lbl_PushF64:
      *sp++ = inst.imm;
      ++ip;
      DISPATCH();
    case OP(FunctionAddress):
    lbl_FunctionAddress:
      *sp++ = inst.imm + 1; // the address of function imm, so that 0 names no function
      ++ip;
      DISPATCH();
    case OP(PushArgc):
    lbl_PushArgc:
      *sp++ = argc;
      ++ip;
      DISPATCH();
    case OP(LoadLocal):
    lbl_LoadLocal:
      *sp++ = locals[inst.imm];
      ++ip;
      DISPATCH();
    case OP(StoreLocal):
    lbl_StoreLocal:
      locals[inst.imm] = *--sp;
      ++ip;
      DISPATCH();
    case OP(AddressOfLocal):
    lbl_AddressOfLocal:
      *sp++ = (localsBase + inst.imm + 1) * slotBytes;
      ++ip;
      DISPATCH();
    case OP(Dup):
    lbl_Dup:
      sp[0] = sp[-1];
      ++sp;
      ++ip;
      DISPATCH();
    case OP(Pop):
    lbl_Pop:
      --sp;
      ++ip;
      DISPATCH();
    case OP(Jump):
    lbl_Jump:
      JUMP_TO(current->code.data() + inst.imm);
    case OP(JumpIfZero):
    lbl_JumpIfZero:
      {
        const bool notZero = *--sp != 0;
        COND_JUMP(notZero, 1, current->code.data() + inst.imm);
      }

    case FastOpStoreLocalDupPop:
    lbl_FastOpStoreLocalDupPop:
      locals[inst.a] = *--sp;
      ip += 3;
      DISPATCH();
    case FastOpStoreLocalImm:
    lbl_FastOpStoreLocalImm:
      locals[inst.a] = inst.imm;
      ip += 2;
      DISPATCH();
    case FastOpCopyLocal:
    lbl_FastOpCopyLocal:
      locals[inst.b] = locals[inst.a];
      ip += 2;
      DISPATCH();
    case FastOpJmpLocalZero:
    lbl_FastOpJmpLocalZero:
      COND_JUMP(locals[inst.a] != 0, 2, current->code.data() + inst.b);
    case FastOpPushLocalAddImm:
    lbl_FastOpPushLocalAddImm:
      *sp++ = locals[inst.a] + inst.imm;
      ip += 3;
      DISPATCH();
    case FastOpPushLocalSubImm:
    lbl_FastOpPushLocalSubImm:
      *sp++ = locals[inst.a] - inst.imm;
      ip += 3;
      DISPATCH();
    case FastOpPushLocalMulImm:
    lbl_FastOpPushLocalMulImm:
      *sp++ = locals[inst.a] * inst.imm;
      ip += 3;
      DISPATCH();
    case FastOpPushLocalAddLocal:
    lbl_FastOpPushLocalAddLocal:
      *sp++ = locals[inst.a] + locals[inst.b];
      ip += 3;
      DISPATCH();
    case FastOpPushLocalSubLocal:
    lbl_FastOpPushLocalSubLocal:
      *sp++ = locals[inst.a] - locals[inst.b];
      ip += 3;
      DISPATCH();
    case FastOpPushLocalMulLocal:
    lbl_FastOpPushLocalMulLocal:
      *sp++ = locals[inst.a] * locals[inst.b];
      ip += 3;
      DISPATCH();
    case FastOpLocalAddImmStore:
    lbl_FastOpLocalAddImmStore:
      locals[inst.b] = locals[inst.a] + inst.imm;
      ip += 4;
      DISPATCH();
    case FastOpLocalSubImmStore:
    lbl_FastOpLocalSubImmStore:
      locals[inst.b] = locals[inst.a] - inst.imm;
      ip += 4;
      DISPATCH();
    case FastOpPushLocalAddImmSext:
    lbl_FastOpPushLocalAddImmSext:
      *sp++ = sext32(locals[inst.a] + inst.imm);
      ip += 4;
      DISPATCH();
    case FastOpPushLocalSubImmSext:
    lbl_FastOpPushLocalSubImmSext:
      *sp++ = sext32(locals[inst.a] - inst.imm);
      ip += 4;
      DISPATCH();
    case FastOpPushLocalMulImmSext:
    lbl_FastOpPushLocalMulImmSext:
      *sp++ = sext32(locals[inst.a] * inst.imm);
      ip += 4;
      DISPATCH();
    case FastOpPushLocalAddLocalSext:
    lbl_FastOpPushLocalAddLocalSext:
      *sp++ = sext32(locals[inst.a] + locals[inst.b]);
      ip += 4;
      DISPATCH();
    case FastOpPushLocalSubLocalSext:
    lbl_FastOpPushLocalSubLocalSext:
      *sp++ = sext32(locals[inst.a] - locals[inst.b]);
      ip += 4;
      DISPATCH();
    case FastOpPushLocalMulLocalSext:
    lbl_FastOpPushLocalMulLocalSext:
      *sp++ = sext32(locals[inst.a] * locals[inst.b]);
      ip += 4;
      DISPATCH();
    case FastOpLocalAddImmStoreSext:
    lbl_FastOpLocalAddImmStoreSext:
      locals[inst.b] = sext32(locals[inst.a] + inst.imm);
      ip += 5;
      DISPATCH();
    case FastOpLocalSubImmStoreSext:
    lbl_FastOpLocalSubImmStoreSext:
      locals[inst.b] = sext32(locals[inst.a] - inst.imm);
      ip += 5;
      DISPATCH();
    case FastOpLocalStringByteStore:
    lbl_FastOpLocalStringByteStore:
    case FastOpPushLocalStringByte:
    lbl_FastOpPushLocalStringByte: {
      const std::string *text = nullptr;
      if (!resolveString(inst.imm, text)) {
        return false;
      }
      const uint64_t position = locals[inst.a];
      if (position >= text->size()) {
        FAULT("string index out of bounds in IR");
      }
      const uint64_t byte = static_cast<uint8_t>((*text)[static_cast<size_t>(position)]);
      if (inst.op == FastOpLocalStringByteStore) {
        locals[inst.b] = byte;
        ip += 3;
      } else {
        *sp++ = byte;
        ip += 2;
      }
      DISPATCH();
    }
#define FAST_CASE_JMP_CMP_LOCAL_IMM(N, O)                                                          \
  case FastOpJmpCmpLocalImm##N:                                                                    \
    lbl_FastOpJmpCmpLocalImm##N                                                                    \
        : COND_JUMP(static_cast<int64_t>(locals[inst.a]) O static_cast<int64_t>(inst.imm),         \
                    4,                                                                             \
                    current->code.data() + inst.b);
#define FAST_CASE_JMP_CMP_LOCAL_LOCAL(N, O)                                                        \
  case FastOpJmpCmpLocalLocal##N:                                                                  \
    lbl_FastOpJmpCmpLocalLocal##N                                                                  \
        : COND_JUMP(static_cast<int64_t>(locals[inst.a]) O static_cast<int64_t>(locals[inst.b]),   \
                    4,                                                                             \
                    current->code.data() + inst.imm);
#define FAST_CASE_JMP_CMP(N, O)                                                                    \
  case FastOpJmpCmp##N:                                                                            \
    lbl_FastOpJmpCmp##N : {                                                                        \
    const bool taken = static_cast<int64_t>(sp[-2]) O static_cast<int64_t>(sp[-1]);                \
    sp -= 2;                                                                                       \
    COND_JUMP(taken, 2, current->code.data() + inst.b);                                            \
    }
#define FAST_CASE_STORE_JMP_CMP(N, O)                                                              \
  case FastOpStoreJmpCmpLocalImm##N:                                                               \
    lbl_FastOpStoreJmpCmpLocalImm##N : {                                                           \
    const uint64_t value = *--sp;                                                                  \
    locals[inst.a] = value;                                                                        \
    COND_JUMP(static_cast<int64_t>(value) O static_cast<int64_t>(inst.imm),                        \
              5,                                                                                   \
              current->code.data() + inst.b);                                                      \
    }
    FAST_CMPS(FAST_CASE_STORE_JMP_CMP)
#undef FAST_CASE_STORE_JMP_CMP
      FAST_CMPS(FAST_CASE_JMP_CMP_LOCAL_IMM)
      FAST_CMPS(FAST_CASE_JMP_CMP_LOCAL_LOCAL)
      FAST_CMPS(FAST_CASE_JMP_CMP)
#undef FAST_CASE_JMP_CMP_LOCAL_IMM
#undef FAST_CASE_JMP_CMP_LOCAL_LOCAL
#undef FAST_CASE_JMP_CMP

    case OP(AddI32):
    lbl_AddI32:
    case OP(AddI64):
    lbl_AddI64:
      sp[-2] += sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(SubI32):
    lbl_SubI32:
    case OP(SubI64):
    lbl_SubI64:
      sp[-2] -= sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(MulI32):
    lbl_MulI32:
    case OP(MulI64):
    lbl_MulI64:
      sp[-2] *= sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(NegI32):
    lbl_NegI32:
    case OP(NegI64):
    lbl_NegI64:
      sp[-1] = uint64_t{0} - sp[-1];
      ++ip;
      DISPATCH();
    case OP(SextI32):
    lbl_SextI32:
      sp[-1] = sext32(sp[-1]);
      ++ip;
      DISPATCH();
      // Three-address forms.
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
#undef FAST_CASE_SSA_JMP_CMP

    case FastOpSwitchLocal:
    lbl_FastOpSwitchLocal: {
      const FastSwitch &chain = current->switches[static_cast<size_t>(inst.imm)];
      const uint64_t offset = locals[inst.a] - chain.low;
      JUMP_TO(current->code.data() + (offset < chain.targets.size()
                                          ? chain.targets[static_cast<size_t>(offset)]
                                          : chain.otherwise));
    }

    case FastOpAddSext:
    lbl_FastOpAddSext:
      sp[-2] = sext32(sp[-2] + sp[-1]);
      --sp;
      ip += 2;
      DISPATCH();
    case FastOpSubSext:
    lbl_FastOpSubSext:
      sp[-2] = sext32(sp[-2] - sp[-1]);
      --sp;
      ip += 2;
      DISPATCH();
    case FastOpMulSext:
    lbl_FastOpMulSext:
      sp[-2] = sext32(sp[-2] * sp[-1]);
      --sp;
      ip += 2;
      DISPATCH();
    case OP(CmpEqI32):
    lbl_CmpEqI32:
    case OP(CmpEqI64):
    lbl_CmpEqI64:
      sp[-2] = sp[-2] == sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpNeI32):
    lbl_CmpNeI32:
    case OP(CmpNeI64):
    lbl_CmpNeI64:
      sp[-2] = sp[-2] != sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpLtI32):
    lbl_CmpLtI32:
    case OP(CmpLtI64):
    lbl_CmpLtI64:
      sp[-2] = static_cast<int64_t>(sp[-2]) < static_cast<int64_t>(sp[-1]);
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpLeI32):
    lbl_CmpLeI32:
    case OP(CmpLeI64):
    lbl_CmpLeI64:
      sp[-2] = static_cast<int64_t>(sp[-2]) <= static_cast<int64_t>(sp[-1]);
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpGtI32):
    lbl_CmpGtI32:
    case OP(CmpGtI64):
    lbl_CmpGtI64:
      sp[-2] = static_cast<int64_t>(sp[-2]) > static_cast<int64_t>(sp[-1]);
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpGeI32):
    lbl_CmpGeI32:
    case OP(CmpGeI64):
    lbl_CmpGeI64:
      sp[-2] = static_cast<int64_t>(sp[-2]) >= static_cast<int64_t>(sp[-1]);
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpLtU64):
    lbl_CmpLtU64:
      sp[-2] = sp[-2] < sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpLeU64):
    lbl_CmpLeU64:
      sp[-2] = sp[-2] <= sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpGtU64):
    lbl_CmpGtU64:
      sp[-2] = sp[-2] > sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    case OP(CmpGeU64):
    lbl_CmpGeU64:
      sp[-2] = sp[-2] >= sp[-1];
      --sp;
      ++ip;
      DISPATCH();

    // Indirect accesses: a local address indexes the locals arena (any live frame), a heap address
    // (bit 63 set) goes through the host. Faults build their messages out of line.
    case OP(LoadIndirect):
    lbl_LoadIndirect: {
      uint64_t *slot = nullptr;
      if (!indirectSlot(sp[-1], slot)) [[unlikely]] {
        return false;
      }
      sp[-1] = *slot;
      ++ip;
      DISPATCH();
    }
    case OP(StoreIndirect):
    lbl_StoreIndirect: {
      uint64_t *slot = nullptr;
      if (!indirectSlot(sp[-2], slot)) [[unlikely]] {
        return false;
      }
      *slot = sp[-1];
      sp[-2] = sp[-1];
      --sp;
      ++ip;
      DISPATCH();
    }

    // Byte accesses: a byte-region address goes to the heap, which checks it with one granule-state load
    // (VmHeapCore::byteAt); any other address names a slot (a u8 local or slot field) and its low byte, as on the
    // step kernel.
    case OP(LoadU8):
    lbl_LoadU8:
      {
        const uint64_t address = sp[-1];
        if (VmHeapCore::isByteAddress(address)) {
          uint8_t byte = 0;
          if (!host.loadHeapByte(address, noLocals, byte, error)) [[unlikely]] {
            return false;
          }
          sp[-1] = byte;
        } else {
          uint64_t *slot = nullptr;
          if (!indirectSlot(address, slot)) [[unlikely]] {
            return false;
          }
          sp[-1] = *slot & 0xFFu;
        }
        ++ip;
        DISPATCH();
      }
    case OP(StoreU8):
    lbl_StoreU8:
      {
        const uint64_t address = sp[-2];
        const uint8_t byte = static_cast<uint8_t>(sp[-1] & 0xFFu);
        if (VmHeapCore::isByteAddress(address)) {
          if (!host.storeHeapByte(address, noLocals, byte, error)) [[unlikely]] {
            return false;
          }
        } else {
          uint64_t *slot = nullptr;
          if (!indirectSlot(address, slot)) [[unlikely]] {
            return false;
          }
          *slot = byte;
        }
        sp[-2] = byte;
        --sp;
        ++ip;
        DISPATCH();
      }
    case OP(HeapAllocBytes):
    lbl_HeapAllocBytes:
      {
        uint64_t address = 0;
        if (!host.allocateHeapBytes(sp[-1], address, error)) {
          return false;
        }
        sp[-1] = address;
        ++ip;
        DISPATCH();
      }

    case OP(HeapAlloc):
    lbl_HeapAlloc: {
      uint64_t address = 0;
      if (!host.allocateHeapSlots(sp[-1], address, error)) {
        return false;
      }
      sp[-1] = address;
      ++ip;
      DISPATCH();
    }
    case OP(HeapFree):
    lbl_HeapFree:
      if (!host.freeHeapSlots(sp[-1], error)) {
        return false;
      }
      --sp;
      ++ip;
      DISPATCH();
    case OP(HeapRealloc):
    lbl_HeapRealloc: {
      uint64_t newAddress = 0;
      if (!host.reallocHeapSlots(sp[-2], sp[-1], newAddress, error)) {
        return false;
      }
      --sp;
      sp[-1] = newAddress;
      ++ip;
      DISPATCH();
    }

    case OP(LoadStringByte):
    lbl_LoadStringByte:
    case OP(LoadStringByteDynamic):
    lbl_LoadStringByteDynamic: {
      const bool dynamic = inst.op == OP(LoadStringByteDynamic);
      const uint64_t position = sp[-1];
      const uint64_t stringIndex = dynamic ? sp[-2] : inst.imm;
      const std::string *text = nullptr;
      if (!resolveString(stringIndex, text)) {
        return false;
      }
      if (position >= text->size()) {
        FAULT("string index out of bounds in IR");
      }
      if (dynamic) {
        --sp;
      }
      sp[-1] = static_cast<uint64_t>(static_cast<uint8_t>((*text)[static_cast<size_t>(position)]));
      ++ip;
      DISPATCH();
    }
    case OP(LoadStringLength):
    lbl_LoadStringLength: {
      const std::string *text = nullptr;
      if (!resolveString(sp[-1], text)) {
        return false;
      }
      sp[-1] = static_cast<uint64_t>(text->size());
      ++ip;
      DISPATCH();
    }

    case OP(Call):
    lbl_Call:
    case OP(CallVoid):
    lbl_CallVoid:
      STOP_IF_REQUESTED();
      callee = &functions[static_cast<size_t>(inst.imm)]; // prepareModule only accepts existing targets
      calleeReturnsValue = inst.op == OP(Call);
      goto enter_call;
    // The address is the deepest of the call's `imm + 1` slots; removing it leaves the slots of a `Call`.
    case OP(CallIndirect):
    lbl_CallIndirect:
    case OP(CallIndirectVoid):
    lbl_CallIndirectVoid: {
      STOP_IF_REQUESTED();
      uint64_t *const addressSlot = sp - inst.imm - 1;
      callee = findIndirectCallTarget(functions, *addressSlot, static_cast<size_t>(inst.imm), error);
      if (callee == nullptr) [[unlikely]] {
        return false;
      }
      std::copy(addressSlot + 1, sp, addressSlot);
      --sp;
      calleeReturnsValue = inst.op == OP(CallIndirect);
    }
    enter_call:
      if (frames.size() + 1 >= maxCallDepth) {
        FAULT("VM call stack overflow");
      }
      enterFastCallFrame(frames, localsArena, localsBase, locals, current, ip, *callee, calleeReturnsValue);
      ensureStack(callee->stackHeadroom);
      DISPATCH();
    // Each return form takes its value off the stack (an i32 sign-extended, an f32 as its low
    // 32 bits) and shares the frame pop.
    case OP(ReturnVoid):
    lbl_ReturnVoid:
      returnValue = 0;
      goto return_to_caller;
    // A trap ends the program with its exit code from any frame, as on the step kernel.
    case OP(Trap):
    lbl_Trap:
      result = inst.imm;
      outcome = VmFastRunOutcome::Trapped;
      return true;
    case OP(ReturnI32):
    lbl_ReturnI32:
      returnValue = sext32(*--sp);
      goto return_to_caller;
    case OP(ReturnF32):
    lbl_ReturnF32:
      returnValue = static_cast<uint64_t>(static_cast<uint32_t>(*--sp));
      goto return_to_caller;
    case OP(ReturnI64):
    lbl_ReturnI64:
    case OP(ReturnF64):
    lbl_ReturnF64:
      returnValue = *--sp;
    return_to_caller: {
      if (frames.empty()) {
        result = returnValue;
        return true;
      }
      const FastFrame &frame = frames.back();
      current = frame.function;
      ip = frame.returnIp;
      localsBase = frame.localsBase;
      locals = localsArena.data() + localsBase;
      if (frame.returnsValue) {
        *sp++ = returnValue;
      }
      frames.pop_back();
      DISPATCH();
    }

#define FAST_CASE_FLOAT_BINARY(N)                                                                  \
  case OP(N):                                                                                      \
    lbl_##N : {                                                                                    \
      uint64_t value = 0;                                                                          \
      (void)evalPureOpcode(IrOpcode::N, sp[-2], sp[-1], value);                                    \
      --sp;                                                                                        \
      sp[-1] = value;                                                                              \
      ++ip;                                                                                        \
      DISPATCH();                                                                                  \
    }
#define FAST_CASE_FLOAT_UNARY(N)                                                                   \
  case OP(N):                                                                                      \
    lbl_##N : {                                                                                    \
      uint64_t value = 0;                                                                          \
      (void)evalPureOpcode(IrOpcode::N, sp[-1], sp[-1], value);                                    \
      sp[-1] = value;                                                                              \
      ++ip;                                                                                        \
      DISPATCH();                                                                                  \
    }
// Fused multiply-add: three operands in, one result (IrPureSemantics.h, evalFmaOpcode).
#define FAST_CASE_FMA(N)                                                                           \
  case OP(N):                                                                                      \
    lbl_##N : {                                                                                    \
      sp[-3] = evalFmaOpcode(IrOpcode::N, sp[-3], sp[-2], sp[-1]);                                 \
      sp -= 2;                                                                                     \
      ++ip;                                                                                        \
      DISPATCH();                                                                                  \
    }
#define FAST_CASE_LOCAL_F64(NAME, OPCODE, RHS)                                                     \
  case NAME:                                                                                       \
    lbl_##NAME : {                                                                                 \
      uint64_t value = 0;                                                                          \
      (void)evalPureOpcode(IrOpcode::OPCODE, locals[inst.a], RHS, value);                          \
      *sp++ = value;                                                                               \
      ip += 3;                                                                                     \
      DISPATCH();                                                                                  \
    }
      FAST_CASE_LOCAL_F64(FastOpPushLocalAddLocalF64, AddF64, locals[inst.b])
      FAST_CASE_LOCAL_F64(FastOpPushLocalSubLocalF64, SubF64, locals[inst.b])
      FAST_CASE_LOCAL_F64(FastOpPushLocalMulLocalF64, MulF64, locals[inst.b])
      FAST_CASE_LOCAL_F64(FastOpPushLocalDivLocalF64, DivF64, locals[inst.b])
      FAST_CASE_LOCAL_F64(FastOpPushLocalAddImmF64, AddF64, inst.imm)
      FAST_CASE_LOCAL_F64(FastOpPushLocalSubImmF64, SubF64, inst.imm)
      FAST_CASE_LOCAL_F64(FastOpPushLocalMulImmF64, MulF64, inst.imm)
      FAST_CASE_LOCAL_F64(FastOpPushLocalDivImmF64, DivF64, inst.imm)
#undef FAST_CASE_LOCAL_F64
      // Float operations never fault (division by zero gives an infinity or NaN).
      FAST_FLOAT_BINARY(FAST_CASE_FLOAT_BINARY)
      FAST_FLOAT_UNARY(FAST_CASE_FLOAT_UNARY)
      FAST_CASE_FMA(FmaF32)
      FAST_CASE_FMA(FmaF64)
#undef FAST_CASE_FLOAT_BINARY
#undef FAST_CASE_FLOAT_UNARY
#undef FAST_CASE_FMA

    // The scheduler's opcodes (prepareModule accepts them only for a run with tasks): the call stack is handed back
    // with `ip` at the opcode, and the scheduler runs it, moves `ip` past it and resumes the task or another one.
    case OP(TaskSpawn):
    case OP(TaskWait):
    case OP(AtomicLoad):
    case OP(AtomicStore):
    case OP(AtomicAdd):
    case OP(AtomicExchange):
    case OP(AtomicCompareExchange):
    case OP(MutexLock):
    case OP(MutexUnlock):
    case OP(ConditionWait):
    case OP(ConditionNotify):
    lbl_switch_point:
      {
        if (!forTasks) {
          FAULT("unknown IR opcode");
        }
        stack.resize(static_cast<size_t>(sp - stack.data()));
        task.stack = std::move(stack);
        task.localsArena = std::move(localsArena);
        task.frames = std::move(frames);
        task.current = current;
        task.localsBase = localsBase;
        task.ip = ip;
        outcome = VmFastRunOutcome::SwitchPoint;
        return true;
      }

    case FastOpMissingReturn:
    lbl_FastOpMissingReturn:
      FAULT(frames.empty() ? std::string("missing return in IR")
                           : "missing return in IR function " + current->function->name);

    default:
      break;
    }
  lbl_generic:

    // Arithmetic, comparisons and conversions not inlined above share the
    // semantics of constant folding and the C++ emitters.
    if (const size_t arity = IrPureOpcodeArityTable[inst.op < 256 ? inst.op : 0]; arity != 0) {
      const uint64_t rhs = sp[-1];
      const uint64_t lhs = arity == 2 ? sp[-2] : rhs;
      uint64_t value = 0;
      if (evalPureOpcode(static_cast<IrOpcode>(inst.op), lhs, rhs, value) != IrPureEval::Ok) {
        FAULT("division by zero in IR");
      }
      if (arity == 2) {
        --sp;
      }
      sp[-1] = value;
      ++ip;
      continue;
    }

    // Print, file and host-call opcodes run through the host handlers, which
    // pop and push on a vector: hand them a scratch stack holding exactly the
    // operands they consume.
    {
      const IrOpcode op = static_cast<IrOpcode>(inst.op);
      scratch.assign(sp - inst.pops, sp);
      sp -= inst.pops;
      bool ok = false;
      if (isVmKernelPrintOpcode(op)) {
        ok = host.handlePrintInstruction(module, *inst.source, scratch, error);
      } else if (isVmKernelFileOpcode(op)) {
        // FileReadByte stores into a local through the handler's locals vector.
        frameLocalsCopy.assign(locals, locals + current->localCount);
        ok = host.handleFileInstruction(module, *inst.source, scratch, frameLocalsCopy, error);
        if (ok) {
          std::copy(frameLocalsCopy.begin(), frameLocalsCopy.end(), locals);
        }
      } else if (op == IrOpcode::CallHost) {
        ok = host.handleHostCall(module, *inst.source, scratch, error);
      } else {
        error = "unknown IR opcode";
      }
      if (!ok) {
        return false;
      }
      ensureStack(scratch.size() + 1);
      for (const uint64_t value : scratch) {
        *sp++ = value;
      }
      ++ip;
    }
  }
#undef FAULT
#undef DISPATCH
#undef STOP_IF_REQUESTED
#undef JUMP_TO
#undef COND_JUMP
#undef inst
}

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#undef OP

VM_FAST_LOOP_ATTRIBUTES bool runVmFastTask(const IrModule &module,
                                           VmKernelHost &host,
                                           const std::vector<FastFunction> &functions,
                                           VmFastTask &task,
                                           bool forTasks,
                                           uint64_t &result,
                                           VmFastRunOutcome &outcome,
                                           std::string &error) {
  return task.stop != nullptr
             ? runVmFastTaskImpl<true>(
                   module, host, functions, task, forTasks, result, outcome, error)
             : runVmFastTaskImpl<false>(
                   module, host, functions, task, forTasks, result, outcome, error);
}

bool executeVmFastKernel(const IrModule &module,
                         VmKernelHost &host,
                         uint64_t &result,
                         std::string &error,
                         bool &executed) {
  executed = false;
  std::vector<FastFunction> functions;
  // The loop addresses locals with the constant slot size, so a shift and a mask replace the
  // division a runtime size would need.
  if (host.slotBytes() != IrSlotBytes || !prepareModule(module, functions)) {
    return false;
  }
  executed = true;
  VmFastTask task;
  initVmFastTask(functions, static_cast<size_t>(module.entryIndex), {}, task);
  task.localsArena.resize(256, 0);
  VmFastRunOutcome outcome = VmFastRunOutcome::Finished;
  return runVmFastTask(module, host, functions, task, false, result, outcome, error);
}

} // namespace vm_detail

namespace testing {

bool vmFastKernelAccepts(const IrModule &module) {
  std::vector<vm_detail::FastFunction> functions;
  return vm_detail::prepareModule(module, functions);
}

} // namespace testing
} // namespace primec
