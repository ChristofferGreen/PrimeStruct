#pragma once

#include <atomic>
#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/IrSimd.h"

namespace primec::vm_detail {

// The pre-decoded form the fast VM loop (VmFastKernel.cpp) runs: IR instructions with their stack
// effects, and fused instructions that replace short sequences (VmFastKernelPrepare.cpp).

// The six integer comparisons the fused compare-and-branch forms cover.
#define FAST_CMPS(X) X(Eq, ==) X(Ne, !=) X(Lt, <) X(Le, <=) X(Gt, >) X(Ge, >=)

// Float arithmetic, comparisons and conversions: each gets a threaded handler that evaluates it
// with the shared pure semantics (IrPureSemantics.h), the opcode a constant so the switch folds.
// FAST_STORE_FORMS are the three-address forms (results stored straight into a local).
// clang-format off
#define FAST_STORE_FORMS(X) \
  X(FastOpLocalAddLocalStore) \
  X(FastOpLocalSubLocalStore) \
  X(FastOpLocalMulLocalStore) \
  X(FastOpLocalAddLocalSextStore) \
  X(FastOpLocalSubLocalSextStore) \
  X(FastOpLocalMulLocalSextStore) \
  X(FastOpAddStore) \
  X(FastOpSubStore) \
  X(FastOpMulStore) \
  X(FastOpAddSextStore) \
  X(FastOpSubSextStore) \
  X(FastOpMulSextStore) \
  X(FastOpLocalAddLocalStoreF64) \
  X(FastOpLocalSubLocalStoreF64) \
  X(FastOpLocalMulLocalStoreF64) \
  X(FastOpLocalDivLocalStoreF64) \
  X(FastOpLocalAddImmStoreF64) \
  X(FastOpLocalSubImmStoreF64) \
  X(FastOpLocalMulImmStoreF64) \
  X(FastOpLocalDivImmStoreF64) \
  X(FastOpAddStoreF64) \
  X(FastOpSubStoreF64) \
  X(FastOpMulStoreF64) \
  X(FastOpDivStoreF64) \
  X(FastOpLocalNegStoreF64)
// clang-format on

// clang-format off
#define FAST_FLOAT_BINARY(X) \
  X(AddF32) \
  X(SubF32) \
  X(MulF32) \
  X(DivF32) \
  X(AddF64) \
  X(SubF64) \
  X(MulF64) \
  X(DivF64) \
  X(CmpEqF32) \
  X(CmpNeF32) \
  X(CmpLtF32) \
  X(CmpLeF32) \
  X(CmpGtF32) \
  X(CmpGeF32) \
  X(CmpEqF64) \
  X(CmpNeF64) \
  X(CmpLtF64) \
  X(CmpLeF64) \
  X(CmpGtF64) \
  X(CmpGeF64)
#define FAST_FLOAT_UNARY(X) \
  X(NegF32) \
  X(NegF64) \
  X(ConvertI32ToF32) \
  X(ConvertI32ToF64) \
  X(ConvertI64ToF32) \
  X(ConvertI64ToF64) \
  X(ConvertU64ToF32) \
  X(ConvertU64ToF64) \
  X(ConvertF32ToI32) \
  X(ConvertF32ToI64) \
  X(ConvertF32ToU64) \
  X(ConvertF64ToI32) \
  X(ConvertF64ToI64) \
  X(ConvertF64ToU64) \
  X(ConvertF32ToF64) \
  X(ConvertF64ToF32)
// clang-format on

#define FAST_ENUM_JMP_CMP_LOCAL_IMM(N, O) FastOpJmpCmpLocalImm##N,
#define FAST_ENUM_JMP_CMP_LOCAL_LOCAL(N, O) FastOpJmpCmpLocalLocal##N,
#define FAST_ENUM_JMP_CMP(N, O) FastOpJmpCmp##N,
#define FAST_ENUM_STORE_JMP_CMP(N, O) FastOpStoreJmpCmpLocalImm##N,
#define FAST_ENUM_SSA_JMP_CMP_LOCAL_IMM(N, O) FastOpSsaJmpCmpImm##N,
#define FAST_ENUM_SSA_JMP_CMP_LOCAL_LOCAL(N, O) FastOpSsaJmpCmp##N,

// Internal opcodes live above the IrOpcode range. Most are fused sequences of
// IR instructions that stay inside one basic block (see fuseInstructions); a
// fused instruction sits in the slot of the first original instruction and
// advances `ip` past the slots it replaced, which stay in the array untouched
// so every jump target keeps its index.
enum FastOp : uint16_t {
  FastOpMissingReturn = 0x100,
  FastOpStoreLocalDupPop,      // Dup; StoreLocal a; Pop
  FastOpStoreLocalImm,         // Push c; StoreLocal a
  FastOpCopyLocal,             // LoadLocal a; StoreLocal b
  FastOpJmpLocalZero,          // LoadLocal a; JumpIfZero b
  FastOpPushLocalAddImm,       // LoadLocal a; Push c; Add
  FastOpPushLocalSubImm,       // LoadLocal a; Push c; Sub
  FastOpPushLocalMulImm,       // LoadLocal a; Push c; Mul
  FastOpPushLocalAddLocal,     // LoadLocal a; LoadLocal b; Add
  FastOpPushLocalSubLocal,     // LoadLocal a; LoadLocal b; Sub
  FastOpPushLocalMulLocal,     // LoadLocal a; LoadLocal b; Mul
  FastOpLocalAddImmStore,      // LoadLocal a; Push c; Add; StoreLocal b
  FastOpLocalSubImmStore,      // LoadLocal a; Push c; Sub; StoreLocal b
  FastOpPushLocalAddImmSext,   // LoadLocal a; Push c; Add; SextI32
  FastOpPushLocalSubImmSext,   // LoadLocal a; Push c; Sub; SextI32
  FastOpPushLocalMulImmSext,   // LoadLocal a; Push c; Mul; SextI32
  FastOpPushLocalAddLocalSext, // LoadLocal a; LoadLocal b; Add; SextI32
  FastOpPushLocalSubLocalSext, // LoadLocal a; LoadLocal b; Sub; SextI32
  FastOpPushLocalMulLocalSext, // LoadLocal a; LoadLocal b; Mul; SextI32
  FastOpLocalAddImmStoreSext,  // LoadLocal a; Push c; Add; SextI32; StoreLocal b
  FastOpLocalSubImmStoreSext,  // LoadLocal a; Push c; Sub; SextI32; StoreLocal b
  FastOpLocalStringByteStore,  // LoadLocal a; LoadStringByte #imm; StoreLocal b
  FastOpPushLocalStringByte,   // LoadLocal a; LoadStringByte #imm
  FastOpPushLocalAddLocalF64,  // LoadLocal a; LoadLocal b; AddF64
  FastOpPushLocalSubLocalF64,  // LoadLocal a; LoadLocal b; SubF64
  FastOpPushLocalMulLocalF64,  // LoadLocal a; LoadLocal b; MulF64
  FastOpPushLocalDivLocalF64,  // LoadLocal a; LoadLocal b; DivF64
  FastOpPushLocalAddImmF64,    // LoadLocal a; PushF64 c; AddF64
  FastOpPushLocalSubImmF64,    // LoadLocal a; PushF64 c; SubF64
  FastOpPushLocalMulImmF64,    // LoadLocal a; PushF64 c; MulF64
  FastOpPushLocalDivImmF64,    // LoadLocal a; PushF64 c; DivF64
  FastOpAddSext,               // AddI32; SextI32
  FastOpSubSext,               // SubI32; SextI32
  FastOpMulSext,               // MulI32; SextI32
  // Three-address forms: the result goes straight into a local instead of through a separate
  // StoreLocal dispatch.
  FastOpLocalAddLocalStore,     // LoadLocal a; LoadLocal b; Add; StoreLocal imm
  FastOpLocalSubLocalStore,     // LoadLocal a; LoadLocal b; Sub; StoreLocal imm
  FastOpLocalMulLocalStore,     // LoadLocal a; LoadLocal b; Mul; StoreLocal imm
  FastOpLocalAddLocalSextStore, // LoadLocal a; LoadLocal b; Add; SextI32; StoreLocal imm
  FastOpLocalSubLocalSextStore, // LoadLocal a; LoadLocal b; Sub; SextI32; StoreLocal imm
  FastOpLocalMulLocalSextStore, // LoadLocal a; LoadLocal b; Mul; SextI32; StoreLocal imm
  FastOpAddStore,               // Add; StoreLocal a
  FastOpSubStore,               // Sub; StoreLocal a
  FastOpMulStore,               // Mul; StoreLocal a
  FastOpAddSextStore,           // AddI32; SextI32; StoreLocal a
  FastOpSubSextStore,           // SubI32; SextI32; StoreLocal a
  FastOpMulSextStore,           // MulI32; SextI32; StoreLocal a
  FastOpLocalAddLocalStoreF64,  // LoadLocal a; LoadLocal b; AddF64; StoreLocal imm
  FastOpLocalSubLocalStoreF64,  // LoadLocal a; LoadLocal b; SubF64; StoreLocal imm
  FastOpLocalMulLocalStoreF64,  // LoadLocal a; LoadLocal b; MulF64; StoreLocal imm
  FastOpLocalDivLocalStoreF64,  // LoadLocal a; LoadLocal b; DivF64; StoreLocal imm
  FastOpLocalAddImmStoreF64,    // LoadLocal a; PushF64 imm; AddF64; StoreLocal b
  FastOpLocalSubImmStoreF64,    // LoadLocal a; PushF64 imm; SubF64; StoreLocal b
  FastOpLocalMulImmStoreF64,    // LoadLocal a; PushF64 imm; MulF64; StoreLocal b
  FastOpLocalDivImmStoreF64,    // LoadLocal a; PushF64 imm; DivF64; StoreLocal b
  FastOpAddStoreF64,            // AddF64; StoreLocal a
  FastOpSubStoreF64,            // SubF64; StoreLocal a
  FastOpMulStoreF64,            // MulF64; StoreLocal a
  FastOpDivStoreF64,            // DivF64; StoreLocal a
  FastOpLocalNegStoreF64,       // LoadLocal a; NegF64; StoreLocal b
  // A chain of `LoadLocal a; Push c; CmpEq; JumpIfZero` tests of one local, each jumping to the
  // next when it fails: one table lookup on the local's value (switches[imm]).
  FastOpSwitchLocal,
  FAST_CMPS(FAST_ENUM_JMP_CMP_LOCAL_IMM)   // LoadLocal a; Push c; Cmp; JumpIfZero b
  FAST_CMPS(FAST_ENUM_JMP_CMP_LOCAL_LOCAL) // LoadLocal a; LoadLocal b; Cmp; JumpIfZero imm
  FAST_CMPS(FAST_ENUM_JMP_CMP)             // Cmp; JumpIfZero b
  // StoreLocal a; LoadLocal a; Push c; Cmp; JumpIfZero b: a value stored and tested at once (a
  // function's parameter store followed by its first test, `x = ...; if (x < c)`).
  FAST_CMPS(FAST_ENUM_STORE_JMP_CMP)
  // Dense (stride-1 `++ip`) register-to-register opcodes emitted directly from SsaModule
  // (VmFastKernelFromSsa.cpp), avoiding SsaToPsir stack-spills and dummy padding slots.
  FastOpSsaCopy,                             // locals[b] = locals[a]
  FastOpSsaImm,                              // locals[a] = imm
  FastOpSsaJmpZero,                          // if (locals[a] == 0) goto b
  FastOpSsaAdd,                              // locals[imm] = locals[a] + locals[b]
  FastOpSsaSub,                              // locals[imm] = locals[a] - locals[b]
  FastOpSsaMul,                              // locals[imm] = locals[a] * locals[b]
  FastOpSsaAddSext,                          // locals[imm] = sext32(locals[a] + locals[b])
  FastOpSsaSubSext,                          // locals[imm] = sext32(locals[a] - locals[b])
  FastOpSsaMulSext,                          // locals[imm] = sext32(locals[a] * locals[b])
  FastOpSsaAddImm,                           // locals[b] = locals[a] + imm
  FastOpSsaSubImm,                           // locals[b] = locals[a] - imm
  FastOpSsaMulImm,                           // locals[b] = locals[a] * imm
  FastOpSsaAddImmSext,                       // locals[b] = sext32(locals[a] + imm)
  FastOpSsaSubImmSext,                       // locals[b] = sext32(locals[a] - imm)
  FastOpSsaMulImmSext,                       // locals[b] = sext32(locals[a] * imm)
  FastOpSsaAddF64,                           // locals[imm] = pureF64(AddF64, locals[a], locals[b])
  FastOpSsaSubF64,                           // locals[imm] = pureF64(SubF64, locals[a], locals[b])
  FastOpSsaMulF64,                           // locals[imm] = pureF64(MulF64, locals[a], locals[b])
  FastOpSsaDivF64,                           // locals[imm] = pureF64(DivF64, locals[a], locals[b])
  FastOpSsaAddImmF64,                        // locals[b] = pureF64(AddF64, locals[a], imm)
  FastOpSsaSubImmF64,                        // locals[b] = pureF64(SubF64, locals[a], imm)
  FastOpSsaMulImmF64,                        // locals[b] = pureF64(MulF64, locals[a], imm)
  FastOpSsaDivImmF64,                        // locals[b] = pureF64(DivF64, locals[a], imm)
  FastOpSsaNegF64,                           // locals[b] = pureF64(NegF64, locals[a], locals[a])
  FastOpSsaRetI32,                           // return sext32(locals[a])
  FastOpSsaRetI64,                           // return locals[a] (also F64)
  FastOpSsaRetF32,                           // return uint32_t(locals[a])
  FastOpSsaLoadIndirect,                     // locals[b] = *indirectSlot(locals[a])
  FastOpSsaStoreIndirect,                    // *indirectSlot(locals[a]) = locals[b] (no result)
  FastOpSsaCall1,                            // push locals[a]; call functions[imm] returning value
  FastOpSsaLoadStringByte,                   // locals[b] = str[imm][locals[a]]
  FAST_CMPS(FAST_ENUM_SSA_JMP_CMP_LOCAL_IMM) // if (!(locals[a] op imm)) goto b
  FAST_CMPS(FAST_ENUM_SSA_JMP_CMP_LOCAL_LOCAL) // if (!(locals[a] op locals[b])) goto imm
  FastOpSsaSimd,                               // execute SIMD op described by simdDescs[imm]
  FastOpSsaSimdCopy,                           // simdLocals[b] = simdLocals[a]
  FastOpEnd,
};

#undef FAST_ENUM_JMP_CMP_LOCAL_IMM
#undef FAST_ENUM_JMP_CMP_LOCAL_LOCAL
#undef FAST_ENUM_JMP_CMP
#undef FAST_ENUM_STORE_JMP_CMP
#undef FAST_ENUM_SSA_JMP_CMP_LOCAL_IMM
#undef FAST_ENUM_SSA_JMP_CMP_LOCAL_LOCAL

struct FastInst {
  uint16_t op = 0;
  // Operands the instruction pops and results it pushes, from the shared stack
  // effect table. Used by the opcodes that go through the host handlers.
  uint16_t pops = 0;
  uint16_t pushes = 0;
  // Local indices and jump targets of the fused forms.
  uint32_t a = 0;
  uint32_t b = 0;
  uint64_t imm = 0;
  const IrInstruction *source = nullptr;
};

// The targets of a compare chain (FastOpSwitchLocal): the instruction index for each value in
// [low, low + targets.size()), and `otherwise` for every other value.
struct FastSwitch {
  uint64_t low = 0;
  std::vector<uint32_t> targets;
  uint32_t otherwise = 0;
};

// Descriptor for one 128-bit SIMD instruction in FastFunction::simdDescs.
struct FastSimdDesc {
  IrOpcode op = IrOpcode::SimdSplat;
  uint64_t encodedImm = 0;
  uint32_t dst = 0;
  uint32_t src0 = 0;
  uint32_t src1 = 0;
  uint32_t src2 = 0;
};

struct FastFunction {
  const IrFunction *function = nullptr;
  // The function's instructions followed by a sentinel that faults with the
  // step kernel's "missing return" message, so falling off the end (or jumping
  // to it) needs no bounds check in the loop.
  std::vector<FastInst> code;
  size_t localCount = 0;
  // Separate 128-bit SIMD register count (0 for non-SIMD functions).
  size_t simdLocalCount = 0;
  // Operand-stack slots the function needs above its arguments.
  size_t stackHeadroom = 0;
  std::vector<FastSwitch> switches;
  std::vector<FastSimdDesc> simdDescs;
  // Synthesized source instructions kept alive for host handlers when prepared directly from SSA
  // (deque preserves pointer stability across push_back).
  std::deque<IrInstruction> ownedSourceInstructions;
};

// The slot value SextI32 produces: the low 32 bits sign-extended.
inline uint64_t sext32(uint64_t value) {
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(value)));
}

struct FastFrame {
  const FastFunction *function = nullptr;
  const FastInst *returnIp = nullptr;
  size_t localsBase = 0;
  bool returnsValue = false;
  size_t simdLocalsBase = 0;
};

// Enters `callee`: records the caller in `frames`, places the callee's locals above the caller's in the arena
// (growing it, which moves `locals`) and zeroes them. The callee starts at the first instruction.
inline void enterFastCallFrame(std::vector<FastFrame> &frames,
                               std::vector<uint64_t> &localsArena,
                               size_t &localsBase,
                               uint64_t *&locals,
                               const FastFunction *&current,
                               const FastInst *&ip,
                               const FastFunction &callee,
                               bool returnsValue) {
  const size_t callerTop = localsBase + current->localCount;
  frames.push_back({current, ip + 1, localsBase, returnsValue});
  localsBase = callerTop;
  // The arena always has room for four slots past the callee's locals' start.
  if (localsBase + std::max<size_t>(callee.localCount, 4) > localsArena.size()) {
    localsArena.resize(
        std::max(localsArena.size() * 2, localsBase + std::max<size_t>(callee.localCount, 4)), 0);
  }
  locals = localsArena.data() + localsBase;
  // Locals start at zero. Most functions have a handful, which a memset call would cost more to clear than
  // the stores do: the first four are cleared unconditionally (slots past the callee's locals belong to no
  // live frame), so the compiler cannot fold the stores into a variable-length memset.
  locals[0] = 0;
  locals[1] = 0;
  locals[2] = 0;
  locals[3] = 0;
  if (callee.localCount > 4) [[unlikely]] {
    std::fill_n(locals + 4, callee.localCount - 4, uint64_t{0});
  }
  current = &callee;
  ip = callee.code.data();
}

// Prepares every function; false when any of them (or the entry) is not eligible for the fast
// loop. With `forTasks` the task, atomic, mutex and condition opcodes are accepted too (the loop
// hands them to the task scheduler, VmFastKernelTask below) and the entry may take parameters.
bool prepareModule(const IrModule &module,
                   std::vector<FastFunction> &functions,
                   bool forTasks = false);

// The function a `CallIndirect` of `parameterCount` parameters reaches through `address` (the function's
// index + 1), or null with the fault of the step kernel in `error`: a null address, an address past the
// functions, or a function with another parameter count.
const FastFunction *findIndirectCallTarget(const std::vector<FastFunction> &functions,
                                           uint64_t address,
                                           size_t parameterCount,
                                           std::string &error);

// One call stack of a run with tasks (docs/spec/vm-design.md, Tasks): its operand stack, its locals
// arena and its frames, kept between the points where the loop hands control to the scheduler.
// While it is suspended `stack` holds exactly the live operands, and `ip` is the instruction the
// scheduler is to run (a task, atomic, mutex or condition opcode) or the task's first instruction.
struct VmFastTask {
  std::vector<uint64_t> stack;
  std::vector<uint64_t> localsArena;
  std::vector<Simd128> simdLocalsArena;
  std::vector<FastFrame> frames;
  const FastFunction *current = nullptr;
  size_t localsBase = 0;
  size_t simdLocalsBase = 0;
  const FastInst *ip = nullptr;
  // A threads-mode task (VmThreadedTasks) names the run's stop flag and, when the embedder gave one, its cancel flag.
  // With a stop flag the loop polls it at every call and every jump that goes back, and ends with `Stopped` when
  // either flag is set. A task without one (the default) polls nothing.
  const std::atomic<bool> *stop = nullptr;
  const std::atomic<bool> *cancel = nullptr;
};

enum class VmFastRunOutcome : uint8_t {
  // The root function returned; `result` is its value.
  Finished,
  // A trap ended the program; `result` is its exit code.
  Trapped,
  // `task.ip` names an opcode the scheduler runs; the loop resumes after it.
  SwitchPoint,
  // The loop found the stop or cancel flag set (threads mode); the call stack is dropped.
  Stopped,
};

// Starts a task: `functionIndex` with `arguments` as its operand stack.
void initVmFastTask(const std::vector<FastFunction> &functions,
                    size_t functionIndex,
                    std::vector<uint64_t> arguments,
                    VmFastTask &task);

} // namespace primec::vm_detail
