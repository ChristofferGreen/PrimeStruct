#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace primec {

constexpr uint32_t IrSchemaMagic = 0x50534952u; // "PSIR"
constexpr uint32_t IrSchemaVersion = 49u;
// v34 only appends TaskSpawn and TaskWait, v35 only the Atomic* opcodes, v36 only MutexLock and MutexUnlock and v37
// only ConditionWait and ConditionNotify, so a v33 to v36 module loads unchanged (it cannot hold the opcodes added
// after it). v38 appends a section after the host imports (the functions that are imports of a library) and
// allows the entry index -1 (a library has no entry point); a v33 to v37 module has no such section and loads with
// every function defined and an entry index in range. Migration: a loader reads a module of any supported version; a
// writer always writes v38, so a loaded older module is rewritten as v38 with an empty import section.
// v39 marks the string literal pushes: the opcode bytes 0xFE and 0xFF stand for a PushI32 and a PushI64 whose immediate
// is an index into the string table (IrInstruction::isStringLiteral), and a byte after the import section says whether the
// module marks every such push (IrModule::stringPushesMarked). A v33 to v38 module has no marks: it loads with the
// byte false when it has strings, and the IR link (primec/ir/IrLinker.h) refuses it as a library with a message that
// asks for a rebuild, because the strings it would have to move are not known. Migration: a loader reads any
// supported version; a writer always writes v39, so a loaded older module keeps its false byte and runs unchanged.
// v40 only appends FmaF32 and FmaF64, so a v33 to v39 module loads unchanged (it cannot hold them) and a writer always
// writes v40. The format of a module is otherwise the same as v39.
// v41 writes the instruction source map with each distinct source unit once: the entry count, and when it is not zero
// a table of the unit strings, then every entry as the debug id (the zigzag difference to the entry before, a LEB128
// number), the line and the column (LEB128 numbers), the provenance byte and the index of its unit (a LEB128 number).
// An empty map is the same four bytes as before. Nothing else changes, and the in-memory IrModule is the same.
// Migration: a loader reads the per-entry unit strings of v33 to v40 and the table of v41; a writer always writes v41,
// so a loaded older module is rewritten with the table and runs unchanged.
// v42 only appends FunctionAddress, CallIndirect and CallIndirectVoid, so a v33 to v41 module loads unchanged (it cannot
// hold them) and a writer always writes v42. The format of a module is otherwise the same as v41.
// v43 only appends the bitwise opcodes (AndI32 to ShrU64), so a v33 to v42 module loads unchanged (it cannot hold
// them) and a writer always writes v43. The format of a module is otherwise the same as v42.
// v44 appends CallForeign and a section after the string mark byte: the foreign imports (IrModule::foreignImports), a
// count and per import its abi, symbol, library and header strings, its parameter kinds and its result kind. A v33 to
// v43 module loads with no foreign imports and cannot hold CallForeign. Migration: a loader reads any supported
// version; a writer always writes v44, so a loaded older module is rewritten with an empty foreign import section.
// v45 appends a string per foreign import parameter (IrForeignImport::parameterPointees) after the parameter kinds; a
// v44 module loads with every pointee empty. The format is otherwise the same as v44.
// v46 only appends LoadWidth and StoreWidth, so a v33 to v45 module loads unchanged (it cannot hold them) and a writer
// always writes v46. Migration: none; the format of a module is otherwise the same as v45.
// v47 only appends AddressOfLocalBytes, so a v33 to v46 module loads unchanged and a writer always writes v47.
// Migration: none; the format of a module is otherwise the same as v46.
// v48 appends a threading byte to each foreign import (IrForeignImport::threading) after its result kind; a v44 to v47
// module loads with every import serialized (the default). Migration: a writer always writes v48.
// v49 only appends the 11 compact 128-bit SIMD opcodes (SimdSplat to SimdSelect), so a v33 to v48 module loads
// unchanged (it cannot hold them) and a writer always writes v49. Migration: none; the format of a module is otherwise
// the same as v48.
// The opcode bytes of a marked PushI32 and PushI64 in a serialized module (v39); no opcode may take these values, and
// lowering uses them for the same pushes until it resolves them into IrInstruction::isStringLiteral.
constexpr uint8_t IrStringPushI32Code = 0xFEu;
constexpr uint8_t IrStringPushI64Code = 0xFFu;
constexpr uint32_t IrSchemaMinimumSupportedVersion = 33u;
constexpr uint32_t IrSchemaMaximumSupportedVersion = IrSchemaVersion;

enum class IrOpcode : uint8_t {
  PushI32 = 1,
  PushI64,
  LoadLocal,
  StoreLocal,
  AddressOfLocal,
  LoadIndirect,
  StoreIndirect,
  Dup,
  Pop,
  AddI32,
  SubI32,
  MulI32,
  DivI32,
  NegI32,
  AddI64,
  SubI64,
  MulI64,
  DivI64,
  DivU64,
  NegI64,
  CmpEqI32,
  CmpNeI32,
  CmpLtI32,
  CmpLeI32,
  CmpGtI32,
  CmpGeI32,
  CmpEqI64,
  CmpNeI64,
  CmpLtI64,
  CmpLeI64,
  CmpGtI64,
  CmpGeI64,
  CmpLtU64,
  CmpLeU64,
  CmpGtU64,
  CmpGeU64,
  JumpIfZero,
  Jump,
  ReturnVoid,
  ReturnI32,
  ReturnI64,
  PrintI32,
  PrintI64,
  PrintU64,
  PrintString,
  PushArgc,
  PrintArgv,
  PrintArgvUnsafe,
  LoadStringByte,
  LoadStringLength,
  FileOpenRead,
  FileOpenWrite,
  FileOpenAppend,
  FileOpenReadDynamic,
  FileOpenWriteDynamic,
  FileOpenAppendDynamic,
  FileReadByte,
  FileClose,
  FileFlush,
  FileWriteI32,
  FileWriteI64,
  FileWriteU64,
  FileWriteString,
  FileWriteByte,
  FileWriteNewline,
  PushF32,
  PushF64,
  AddF32,
  SubF32,
  MulF32,
  DivF32,
  NegF32,
  AddF64,
  SubF64,
  MulF64,
  DivF64,
  NegF64,
  CmpEqF32,
  CmpNeF32,
  CmpLtF32,
  CmpLeF32,
  CmpGtF32,
  CmpGeF32,
  CmpEqF64,
  CmpNeF64,
  CmpLtF64,
  CmpLeF64,
  CmpGtF64,
  CmpGeF64,
  ConvertI32ToF32,
  ConvertI32ToF64,
  ConvertI64ToF32,
  ConvertI64ToF64,
  ConvertU64ToF32,
  ConvertU64ToF64,
  ConvertF32ToI32,
  ConvertF32ToI64,
  ConvertF32ToU64,
  ConvertF64ToI32,
  ConvertF64ToI64,
  ConvertF64ToU64,
  ConvertF32ToF64,
  ConvertF64ToF32,
  ReturnF32,
  ReturnF64,
  PrintStringDynamic,
  Call,
  CallVoid,
  HeapAlloc,
  HeapFree,
  HeapRealloc,
  FileWriteStringDynamic,
  // Calls host import `imm` (an index into IrModule::hostImports). Pops the
  // import's parameters, pushes its result unless it returns void. VM only.
  CallHost,
  // Pops a byte position, then a string index (module table or dynamic VM
  // string), and pushes the byte at that position. VM only.
  LoadStringByteDynamic,
  // Pops one value and pushes its low 32 bits sign-extended to 64. Lowering
  // emits it after user-level i32 add/sub/mul/div/negate so that i32 values wrap
  // at 32 bits on every backend; the I32 arithmetic opcodes themselves compute on
  // the full 64-bit slot because lowering also uses them for address math.
  SextI32,
  // Byte memory (docs/spec/vm-design.md, Byte regions). Pops a byte count and pushes the
  // address of a zeroed byte region of that size (0 for a count of 0); `address + i` names
  // byte i. HeapFree and HeapRealloc accept byte regions (a realloc counts bytes).
  HeapAllocBytes,
  // Pops a byte address and pushes the byte there, zero-extended to 64 bits.
  LoadU8,
  // Pops a value, then a byte address, stores the low 8 bits of the value there and
  // pushes the stored byte, zero-extended (like StoreIndirect, which pushes its value).
  StoreU8,
  // Pops one value and pushes its low 8 bits zero-extended: the wrap step after u8
  // arithmetic, the way SextI32 is for i32.
  ZextU8,
  // Ends the whole program with exit code imm, from any frame (docs/spec/vm-design.md, Real calls): a runtime error
  // (a failed bounds check, `panic`) inside a function the lowering calls instead of inlining, where a return would
  // only leave that function. The VM, serialized bytecode and the optimized C++ emitter run it. Added in PSIR v33.
  Trap,
  // Starts a task running function imm (docs/spec/vm-design.md, Tasks): pops the function's parameters, in order,
  // into the task's own call stack and pushes the task handle. The VM runs tasks under its scheduler and the
  // optimized C++ emitter runs each on a thread; the vm and optcpp targets and serialized bytecode accept it (every
  // other backend runs a spawned call inline). Added in PSIR v34.
  TaskSpawn,
  // Pops a task handle (the value of a TaskSpawn), waits until that task has ended, and pushes its result (0 for a
  // task whose function returns nothing). The handle is consumed: waiting it again faults. Added in PSIR v34.
  TaskWait,
  // Atomic operations on one heap slot (docs/spec/vm-design.md, Atomics). imm is the width of the integer, 32 or 64;
  // a 32-bit operation works on the low 32 bits and keeps the slot sign-extended, like every i32 value. Each one is
  // sequentially consistent. The operands are pushed address first. The VM (a switch point under a schedule seed),
  // serialized bytecode and the optimized C++ emitter run them; every other backend rejects a module that has one.
  // Added in PSIR v35.
  // Pops an address and pushes the value there.
  AtomicLoad,
  // Pops a value, then an address, and stores the value there. Pushes nothing.
  AtomicStore,
  // Pops a delta, then an address, adds the delta to the value there (wrapping) and pushes the value before.
  AtomicAdd,
  // Pops a value, then an address, stores the value there and pushes the value before.
  AtomicExchange,
  // Pops a desired value, an expected value, then an address. Stores the desired value if the slot holds the expected
  // one and pushes 1; pushes 0 and stores nothing otherwise.
  AtomicCompareExchange,
  // The lock of a `/std/sync` Mutex is one heap slot (docs/spec/vm-design.md, Mutexes): 0 while free, the holder
  // otherwise. The VM (a switch point under a schedule seed; a task that finds the lock held waits and counts for
  // deadlock detection), serialized bytecode and the optimized C++ emitter run them; every other backend rejects a
  // module that has one. Added in PSIR v36.
  // Pops an address and takes the lock there, waiting while another task holds it. Faults when the running task
  // already holds it.
  MutexLock,
  // Pops an address and frees the lock there, which the running task must hold.
  MutexUnlock,
  // A condition is one heap slot that tasks wait on while they hold a lock (docs/spec/vm-design.md, Conditions); a
  // `/std/sync` Channel has two. They run where the mutex opcodes do, and every other backend rejects a module that
  // has one. Added in PSIR v37.
  // Pops a lock address, then a condition address. Frees the lock, which the running task must hold, and waits for
  // the next ConditionNotify on the condition; the task takes the lock again with a MutexLock of its own. A waiting
  // task counts for deadlock detection.
  ConditionWait,
  // Pops a condition address and wakes every task that waits on it.
  ConditionNotify,
  // Fused multiply-add (docs/spec/vm-design.md, Fused multiply-add; added in PSIR v40): pops c, then b, then a and
  // pushes a * b + c rounded once, as C's fmaf and fma do. The product is not rounded before the addition, so the
  // result can differ from MulF32 then AddF32 (and MulF64 then AddF64), which round twice. Every backend gives the
  // bits of std::fma; a backend with a fused instruction uses it.
  FmaF32,
  FmaF64,
  // Function addresses (docs/spec/vm-design.md, Function addresses; added in PSIR v42). Pushes the address of function
  // imm, which is imm + 1, so that 0 is no function. imm is an index into IrModule::functions: the IR link renumbers
  // it and a function that is only named by one stays in the module. A closure routine a `Function` value holds is
  // reached through its address.
  FunctionAddress,
  // Calls the function an address names. imm is the callee's parameter count p; the stack holds the address and, above
  // it, the p parameters, in the order a Call leaves them. The opcode removes the address, calls the function with the
  // parameters and, for CallIndirect, pushes its result; CallIndirectVoid pushes nothing. An address that is 0, names
  // no function, or names one that takes another number of parameters than p is a runtime fault.
  CallIndirect,
  CallIndirectVoid,
  // Bitwise operations (docs/spec/vm-design.md, Bitwise operations; added in PSIR v43). Each pops the right operand,
  // then the left one, and pushes the result. And, Or and Xor work on the full slot, like the I32 arithmetic opcodes,
  // so canonical (sign-extended) i32 operands give a canonical result. A shift takes its count modulo the width: the
  // I32 shifts use the low 5 bits of the count and work on the low 32 bits, pushing a sign-extended result; the 64-bit
  // shifts use the low 6 bits. ShrI32 and ShrI64 shift in copies of the sign bit, ShrU64 shifts in zeros.
  AndI32,
  OrI32,
  XorI32,
  ShlI32,
  ShrI32,
  AndI64,
  OrI64,
  XorI64,
  ShlI64,
  ShrI64,
  ShrU64,
  // Calls foreign import `imm` (an index into IrModule::foreignImports), a C function the link step supplies. Pops the
  // import's parameters (the last one on top), pushes its result unless it returns void. Added in PSIR v44. The
  // optimized C++ emitters and the arm64 native backend (AAPCS64) run it; every other backend rejects a module that has one.
  CallForeign,
  // LoadWidth pops an address and pushes the value of the memory kind `imm` (an IrForeignValueKind other than Void)
  // read from it at its real width, widened into a slot the way a foreign call result is: a signed integer by its
  // sign, an unsigned one by zeros, a float as its bits, a bool as 0 or 1. StoreWidth pops a value and an address
  // (the value on top, like StoreIndirect), writes the value cut to that width and pushes the value it was given back. The
  // address is a machine address (a C struct in C layout), unaligned or invalid ones are the program's `unsafe`
  // responsibility. Added in PSIR v46. The optimized C++ emitters and arm64 native run them; every other backend rejects a
  // module that has one.
  LoadWidth,
  StoreWidth,
  // AddressOfLocalBytes pushes the machine address of the first byte of local `imm` (a host address, unlike
  // AddressOfLocal's virtual slot address), so LoadWidth and StoreWidth reach a C struct laid out in the frame. The
  // locals are consecutive 8-byte cells (arm64 native keeps its locals IrSlotBytes apart, so the bytes fit), and the function must name every local the bytes span with LoadLocal or
  // StoreLocal (the lowering zero-initialises each), which is what sizes the frame. Added in PSIR v47. The optimized
  // C++ emitters and arm64 native run it; every other backend rejects a module that has one.
  AddressOfLocalBytes,
  // Portable 128-bit SIMD opcodes (primec/ir/IrSimd.h; added in PSIR v49). All immediates are packed into uint64_t:
  // lane type, sub-op, lane index, alignment exponent, or 16x4-bit byte shuffle mask. Backend lowering and execution
  // follow in separate leaves.
  SimdSplat,
  SimdExtractLane,
  SimdReplaceLane,
  SimdLoad,
  SimdStore,
  SimdUnary,
  SimdBinary,
  SimdTernary,
  SimdCmp,
  SimdShuffle,
  SimdSelect,
};

enum class IrStructFieldCategory : uint8_t {
  Default = 0,
  Pod,
  Handle,
  GpuLane,
};

enum class IrStructPaddingKind : uint8_t {
  None = 0,
  Align,
};

enum class IrStructVisibility : uint8_t {
  Private = 0,
  Public = 2,
};

enum class IrSchedulingScope : uint32_t {
  Default = 0,
};

constexpr uint64_t EffectIoOut = 1ull << 0;
constexpr uint64_t EffectIoErr = 1ull << 1;
constexpr uint64_t EffectHeapAlloc = 1ull << 2;
constexpr uint64_t EffectPathSpaceNotify = 1ull << 3;
constexpr uint64_t EffectPathSpaceInsert = 1ull << 4;
constexpr uint64_t EffectPathSpaceTake = 1ull << 5;
constexpr uint64_t EffectFileWrite = 1ull << 6;
constexpr uint64_t EffectGpuDispatch = 1ull << 7;
constexpr uint64_t EffectPathSpaceBind = 1ull << 8;
constexpr uint64_t EffectPathSpaceSchedule = 1ull << 9;
constexpr uint64_t EffectFileRead = 1ull << 10;
constexpr uint64_t EffectTask = 1ull << 11;
constexpr uint64_t EffectNetIo = 1ull << 12;
constexpr uint64_t EffectAtomic = 1ull << 13;
constexpr uint64_t EffectLock = 1ull << 14;
constexpr uint64_t EffectChannel = 1ull << 15;
// A build script runs its graph in stages (`Graph.run` of /std/build, docs/architecture/BuildSystemPlan.md section 3).
constexpr uint64_t EffectBuildRun = 1ull << 16;
// A call into foreign code (an `[extern]` function, docs/architecture/FfiPlan.md). Not part of any default effect set.
constexpr uint64_t EffectFfi = 1ull << 17;
constexpr uint32_t FileReadEofCode = 65536u;

struct IrStructField {
  std::string name;
  std::string envelope;
  uint32_t offsetBytes = 0;
  uint32_t sizeBytes = 0;
  uint32_t alignmentBytes = 1;
  IrStructPaddingKind paddingKind = IrStructPaddingKind::None;
  IrStructFieldCategory category = IrStructFieldCategory::Default;
  IrStructVisibility visibility = IrStructVisibility::Public;
  bool isStatic = false;
};

// The C layout a `[struct layout(c)]` in a `[namespace extern(header="...")]` must have: the C++ emitters include the
// header and `static_assert` the size, alignment and offsets, so a drifted header is a compile error.
struct IrForeignStructCheck {
  std::string header;
  // The C name of the struct (the PrimeStruct struct's own name).
  std::string cName;
  uint32_t sizeBytes = 0;
  uint32_t alignmentBytes = 1;
  // Field name and offset in bytes, in field order.
  std::vector<std::pair<std::string, uint32_t>> fields;
};

struct IrStructLayout {
  std::string name;
  uint32_t totalSizeBytes = 0;
  uint32_t alignmentBytes = 1;
  std::vector<IrStructField> fields;
};

struct IrExecutionMetadata {
  uint64_t effectMask = 0;
  uint64_t capabilityMask = 0;
  IrSchedulingScope schedulingScope = IrSchedulingScope::Default;
  uint32_t instrumentationFlags = 0;
};

constexpr uint32_t InstrumentationTailExecution = 1u << 0;

constexpr uint64_t PrintFlagNewline = 1ull << 0;
constexpr uint64_t PrintFlagStderr = 1ull << 1;
constexpr uint64_t PrintFlagMask = PrintFlagNewline | PrintFlagStderr;
constexpr uint64_t PrintStringIndexShift = 2;
constexpr uint64_t IrSlotBytes = 16;
constexpr int32_t IrSlotBytesI32 = static_cast<int32_t>(IrSlotBytes);

inline uint64_t encodePrintFlags(bool newline, bool stderrOut) {
  return (newline ? PrintFlagNewline : 0) | (stderrOut ? PrintFlagStderr : 0);
}

inline uint64_t encodePrintStringImm(uint64_t stringIndex, uint64_t flags) {
  return (stringIndex << PrintStringIndexShift) | (flags & PrintFlagMask);
}

inline uint64_t decodePrintFlags(uint64_t imm) {
  return imm & PrintFlagMask;
}

inline uint64_t decodePrintStringIndex(uint64_t imm) {
  return imm >> PrintStringIndexShift;
}

struct IrInstruction {
  IrOpcode op = IrOpcode::PushI32;
  uint64_t imm = 0;
  uint32_t debugId = 0;
  // A PushI32 or PushI64 whose immediate is an index into the module's string table (a string literal). Lowering sets
  // it where it emits the push; the IR link shifts exactly these pushes (and the string operands of the opcodes of
  // class String and PrintString in IrOperandTable.h) when it appends a library's strings. Every other consumer
  // ignores it, and a pass that builds a new instruction does not copy it. Added in PSIR v39.
  bool isStringLiteral = false;
};

static_assert(sizeof(IrInstruction) == 24,
              "the string literal mark must fit the padding of an instruction");

struct IrLocalDebugSlot {
  uint32_t slotIndex = 0;
  std::string name;
  std::string typeName;
};

enum class IrSourceMapProvenance : uint8_t {
  Unknown = 0,
  CanonicalAst = 1,
  SyntheticIr = 2,
};

struct IrInstructionSourceMapEntry {
  uint32_t debugId = 0;
  uint32_t line = 0;
  uint32_t column = 0;
  IrSourceMapProvenance provenance = IrSourceMapProvenance::CanonicalAst;
  std::string sourceUnit{};
};

// Value types carried by optional in-memory function signature and local-slot
// metadata (IrFunction::returnType, parameterTypes, localTypes). Kept in sync
// with SsaType so SSA conversion can consume freshly lowered metadata directly.
enum class IrValueType : uint8_t {
  Void = 0,
  I32,
  I64,
  U64,
  U8,
  F32,
  F64,
  Bool,
  Ptr,
  F32x4,
  I32x4,
  I16x8,
  U8x16,
};

enum class IrShaderStage : uint8_t {
  None = 0,
  Vertex = 1,
  Fragment = 2,
};

// In-memory metadata for `[shader(vertex)]` / `[shader(fragment)]` functions
// (not serialized in `.psir` binaries).
struct IrShaderInfo {
  IrShaderStage stage = IrShaderStage::None;
  std::string vertexStructPath;
  std::string uniformStructPath;
  std::string varyingStructPath;
  std::string outputStructPath;
  bool hasTextureArg = false;
  uint32_t vertexBytes = 0;
  uint32_t uniformBytes = 0;
  uint32_t varyingFloats = 0;
};

enum class IrComputeParamKind : uint8_t {
  None = 0,
  Buffer = 1,
  Scalar = 2,
};

struct IrComputeParamInfo {
  IrComputeParamKind kind = IrComputeParamKind::None;
  IrValueType elemType = IrValueType::Void;
};

// In-memory metadata for `[compute workgroup_size(wx, wy, wz)]` functions
// (not serialized in `.psir` binaries).
struct IrComputeInfo {
  bool isCompute = false;
  uint32_t workgroupX = 1;
  uint32_t workgroupY = 1;
  uint32_t workgroupZ = 1;
  std::vector<IrComputeParamInfo> params;
};

// In-memory metadata on a generated dispatch wrapper function pointing at the
// lowered `[compute]` kernel function in the same module.
struct IrComputeDispatchInfo {
  bool isDispatchWrapper = false;
  std::string kernelFunctionName;
};

struct IrFunction {
  std::string name;
  IrExecutionMetadata metadata;
  // Number of arguments the caller leaves on the operand stack for this
  // function: they are the callee's initial stack (the callee stores them into
  // locals itself). Static-analysis passes (the shared CFG, the native emitter's
  // stack-depth checker, the wasm emitter's function-type signature) need this
  // to reason about a callee without executing it. Lowering emits real
  // Call/CallVoid targets for definitions it does not inline.
  uint32_t parameterCount = 0;
  std::vector<IrLocalDebugSlot> localDebugSlots;
  std::vector<IrInstruction> instructions;
  // An import is a declaration of a function that a library defines (docs/architecture/ModulesAndLibrariesPlan.md, section 9): it
  // has a name and a parameter count, no instructions, and `importLibrary` names the library. Linking
  // (primec/ir/IrLinker.h) replaces it with the definition; a module that still has one is not runnable.
  bool isImport = false;
  std::string importLibrary;
  // Optional in-memory typed signature and local-slot types populated by the
  // IR lowerer (not serialized). When `hasTypedSignature` is true, SSA
  // conversion consumes `returnType`, `parameterTypes`, and `localTypes`
  // directly instead of running multi-round inference.
  bool hasTypedSignature = false;
  IrValueType returnType = IrValueType::Void;
  std::vector<IrValueType> parameterTypes;
  // Dense table indexed by local slot number; `Void` means unknown/untyped.
  std::vector<IrValueType> localTypes;
  // Optional in-memory shader descriptor info (not serialized).
  IrShaderInfo shaderInfo;
  // Optional in-memory compute kernel / dispatch metadata (not serialized).
  IrComputeInfo computeInfo;
  IrComputeDispatchInfo computeDispatchInfo;
};

// Primitive value kinds that can cross the host boundary of a CallHost.
enum class IrHostValueKind : uint8_t {
  Void = 0,
  I32,
  I64,
  U64,
  F32,
  F64,
  Bool,
  // Parameters only: the VM passes the host a pointer to the module's string.
  String,
  // Appended last so serialized kind values stay stable. Slots hold the byte
  // zero-extended.
  U8,
  // Owned text. Parameter: the VM hands the host a pointer to the NUL-terminated bytes of a string-heap
  // block (or of a module-table string, which is accepted in the same position). Result: the host returns
  // text, the VM copies it into a fresh string-heap block and pushes the block address (0 for empty text).
  Text,
  // Parameters only: a `Pointer<u8>` into a byte region, always followed by its `u64` length. Compiled C++ hands
  // the host a `uint8_t *` checked to cover the whole length (null for address 0 with length 0); the VM keeps the
  // address.
  BytePointer,
};

constexpr uint8_t IrHostValueKindMax = static_cast<uint8_t>(IrHostValueKind::BytePointer);

// The values that cross a foreign (C ABI) call. Narrow integers travel in a slot like every integer and are cut to
// their width at the call; Pointer is an address (RawPointer<T>).
enum class IrForeignValueKind : uint8_t {
  Void = 0,
  I8,
  I16,
  I32,
  I64,
  U8,
  U16,
  U32,
  U64,
  F32,
  F64,
  Bool,
  Pointer,
};

constexpr uint8_t IrForeignValueKindMax = static_cast<uint8_t>(IrForeignValueKind::Pointer);

constexpr const char *irForeignValueKindName(IrForeignValueKind kind) {
  switch (kind) {
  case IrForeignValueKind::Void:
    return "void";
  case IrForeignValueKind::I8:
    return "i8";
  case IrForeignValueKind::I16:
    return "i16";
  case IrForeignValueKind::I32:
    return "i32";
  case IrForeignValueKind::I64:
    return "i64";
  case IrForeignValueKind::U8:
    return "u8";
  case IrForeignValueKind::U16:
    return "u16";
  case IrForeignValueKind::U32:
    return "u32";
  case IrForeignValueKind::U64:
    return "u64";
  case IrForeignValueKind::F32:
    return "f32";
  case IrForeignValueKind::F64:
    return "f64";
  case IrForeignValueKind::Bool:
    return "bool";
  case IrForeignValueKind::Pointer:
    return "pointer";
  }
  return "?";
}

// A function the program calls that C or C++ code defines (`[extern(...)]`). `abi` is "c" or "cpp"; `lib` and
// `header` are the optional library and header of its namespace.
// How a foreign function takes part in a VM run with task threads (docs/spec/transforms.md, `[thread_safe]` and
// `[main_thread_only]`). Serialized (the default) runs it behind the one foreign-call lock, ThreadSafe without a lock, and
// MainThreadOnly faults off the thread that started the run. Added in PSIR v48; other backends ignore it.
enum class IrForeignThreading : uint8_t { Serialized = 0, ThreadSafe, MainThreadOnly };

struct IrForeignImport {
  std::string abi;
  std::string symbol;
  std::string lib;
  std::string header;
  std::vector<IrForeignValueKind> parameters;
  // What a `Pointer` parameter points to, parallel to `parameters` (or empty): "" passes the address through (an
  // opaque handle, `c_void`); a scalar type name (`i32`, `f64`, ...), `RawPointer` or the path of a `layout(c)` struct
  // makes the C++ emitters copy that value out of its VM slots into C storage for the call and back afterwards.
  std::vector<std::string> parameterPointees;
  IrForeignValueKind returnKind = IrForeignValueKind::Void;
  IrForeignThreading threading = IrForeignThreading::Serialized;
};

struct IrHostImport {
  std::string name;
  std::vector<IrHostValueKind> parameters;
  IrHostValueKind returnKind = IrHostValueKind::Void;
};

// One definition the lowerer reached through a call site: a real call (a function the call site calls) or a body the
// call sites expand in place, and what the expansions cost.
struct IrInlineReportEntry {
  std::string path;
  // True when the definition is lowered once as a function and called.
  bool realCall = false;
  // Why a definition stays inline: a stable hyphenated code (`sum-parameter`, `on-error-handler`, `tiny-leaf`, ...) and
  // the sentence that explains it. Empty for a real call.
  std::string blockerCode;
  std::string blockerText;
  uint64_t callSites = 0;
  // Instructions the call sites emit for this definition, not counting the definitions expanded inside it: for a real
  // call, the argument binding and the call itself.
  uint64_t instructionsAdded = 0;
  // The same including the instructions of the definitions expanded inside the expansions.
  uint64_t instructionsWithCallees = 0;
};

struct IrModule {
  uint32_t schemaVersion = IrSchemaVersion;
  std::vector<IrFunction> functions;
  int32_t entryIndex = -1;
  std::vector<std::string> stringTable;
  std::vector<IrStructLayout> structLayouts;
  std::vector<IrInstructionSourceMapEntry> instructionSourceMap;
  // Host functions a VM embedder must bind before running (see CallHost).
  std::vector<IrHostImport> hostImports;
  // Foreign functions CallForeign calls (see IrForeignImport).
  std::vector<IrForeignImport> foreignImports;
  // True when every PushI32 and PushI64 that holds a string index has IrInstruction::isStringLiteral set. A module
  // lowered by this compiler is marked; a module loaded from a version before v39 has no marks, so it is false when
  // the module has strings. The IR link moves the strings of a library only when this is true.
  bool stringPushesMarked = true;
  // What lowering did with each definition a call site reached (`--dump-stage inline-report`). Written by the lowerer,
  // not serialized, and empty for a module that was loaded or linked.
  std::vector<IrInlineReportEntry> inlineReport;
  // The header checks of the `layout(c)` structs (see IrForeignStructCheck). Written by the lowerer and not serialized
  // (the foreign import record that carries them through a saved module comes with the foreign call lowering).
  std::vector<IrForeignStructCheck> foreignStructChecks;
};

} // namespace primec
