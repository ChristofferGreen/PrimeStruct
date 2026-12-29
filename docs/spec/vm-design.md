# VM Design

> Part of the [PrimeStruct specification index](../PrimeStruct.md). Classification: **implementation note**.

## VM Design
- **Instruction set:** stack-based ops covering control flow, stack manipulation, memory/pointer access, IO, and
  explicit conversions. No implicit conversions; opcodes mirror the canonical language surface.
- **PSIR opcode set (v20, VM/native):** `PushI32`, `PushI64`, `PushF32`, `PushF64`, `PushArgc`, `LoadLocal`,
  `StoreLocal`,
  `AddressOfLocal`, `LoadIndirect`, `StoreIndirect`, `Dup`, `Pop`, `AddI32`, `SubI32`, `MulI32`, `DivI32`, `NegI32`,
  `AddI64`, `SubI64`, `MulI64`, `DivI64`, `DivU64`, `NegI64`, `AddF32`, `SubF32`, `MulF32`, `DivF32`, `NegF32`,
  `AddF64`, `SubF64`, `MulF64`, `DivF64`, `NegF64`, `CmpEqI32`, `CmpNeI32`, `CmpLtI32`, `CmpLeI32`, `CmpGtI32`,
  `CmpGeI32`, `CmpEqI64`, `CmpNeI64`, `CmpLtI64`, `CmpLeI64`, `CmpGtI64`, `CmpGeI64`, `CmpLtU64`, `CmpLeU64`,
  `CmpGtU64`, `CmpGeU64`, `CmpEqF32`, `CmpNeF32`, `CmpLtF32`, `CmpLeF32`, `CmpGtF32`, `CmpGeF32`, `CmpEqF64`,
  `CmpNeF64`, `CmpLtF64`, `CmpLeF64`, `CmpGtF64`, `CmpGeF64`, `ConvertI32ToF32`, `ConvertI32ToF64`,
  `ConvertI64ToF32`, `ConvertI64ToF64`, `ConvertU64ToF32`, `ConvertU64ToF64`, `ConvertF32ToI32`, `ConvertF32ToI64`,
  `ConvertF32ToU64`, `ConvertF64ToI32`, `ConvertF64ToI64`, `ConvertF64ToU64`, `ConvertF32ToF64`, `ConvertF64ToF32`,
  `JumpIfZero`, `Jump`, `ReturnVoid`, `ReturnI32`, `ReturnI64`, `ReturnF32`, `ReturnF64`, `PrintI32`, `PrintI64`,
  `PrintU64`, `PrintString`, `PrintArgv`, `PrintArgvUnsafe`, `LoadStringByte`, `FileOpenRead`, `FileOpenWrite`,
  `FileOpenAppend`, `FileReadByte`, `FileClose`, `FileFlush`, `FileWriteI32`, `FileWriteI64`, `FileWriteU64`,
  `FileWriteString`, `FileWriteByte`, `FileWriteNewline`, `PrintStringDynamic`, `Call`, `CallVoid`, `HeapAlloc`,
  `HeapFree`, `HeapRealloc`.
- **Call-opcode status:** `Call` and `CallVoid` are serialized/validated and execute in both VM and native backends with
  frame/call-stack semantics. Lowering inlines small source-level definitions and emits call opcodes for the rest
  (recursive and larger functions), including recursion up to the VM's call-depth limit.
  The arguments written at a call are lowered before the inlined callee starts, so a call to the same definition
  or template instantiation inside one of them (`twice(twice(x))`, `some<String>(f(some<String>(g())))`) is not
  recursion; a definition inlined into its own body is still rejected (`does not support recursive calls`).
  Only a definition with a real-call shape recurses: its parameters are scalars, structs outside the collections, a
  builtin `vector<T>` taken by `mut`, read only, `copy` or `move`, or a `mut`, `Reference` or `Pointer` of those (a
  `Reference<vector<T>>` too). A vector parameter whose element the lowerer cannot copy or destroy keeps the definition inline,
  so its recursion is rejected with the parameter named.
  A lifecycle helper (`Create`, `Destroy`, `Copy`, `Move`) on the address ABI (the VM and the optimizing C++
  emitters) is a real call where a value is made, copied or destroyed, lowered once as a function whose receiver and
  `Reference<Self>` argument are addresses, unless it is a tiny leaf (a body of one or two short statements), which is
  expanded inline. On the other targets a lifecycle helper is expanded inline, except when its expansion reaches the
  same helper again (a `Function` box whose closure holds a `Function` of its own type): the second reach is a real
  call. Measured on apps/hsk1_tutor under `--emit=optcpp`: `String.Destroy` (24,000 call sites) and
  `String.Copy` (9,000) had added 2.0 million IR instructions inline and add 159,000 as calls; the C++ went from
  120 MB (5.17 million lines) to 70.5 MB (2.96 million lines).
- **GLSL note:** GLSL/SPIR-V emission routes through canonical IR (`glsl-ir`/`spirv-ir`) and `IrValidationTarget::Glsl`;
  these modes emit backend output directly without requiring PSIR serialization.
- **PSIR versioning:** current portable IR is PSIR v49 (v24 to v49 are listed in `compiler/ir/include/primec/ir/Ir.h`'s opcode
  comments and the finished TODO log). v49 appends the 11 compact 128-bit SIMD opcodes (`SimdSplat` to `SimdSelect`, see
  [Portable 128-bit SIMD](#portable-128-bit-simd)); a v33 to v48 module loads unchanged and a writer always writes v49. v48 appends a threading byte to each foreign import (`IrForeignThreading`: serialized, thread_safe or main_thread_only; an older module loads as serialized). v47 appends `AddressOfLocalBytes`, the machine address of a local's bytes (the
  base of C-layout structs in the frame); the optimized C++ emitters, arm64 native and the VM run it, every other backend names it
  unsupported, and a v33 to v46 module loads unchanged. v46 appends `LoadWidth` and `StoreWidth`, which read and write a value of the
  `IrForeignValueKind` in their operand at its real width through a machine address (a C struct in C layout); only the
  optimized C++ emitters run them, every other backend names them unsupported, and the format is otherwise the same as
  v45 (a v33 to v45 module loads unchanged). v45 appends a pointee string per foreign import parameter, so the C++ emitters know
  what a pointer argument points to; a v44 module loads with empty pointees. v44 appends `CallForeign` and a foreign import section (the C functions a
  program calls, `IrModule::foreignImports`); the optimized C++ emitters, arm64 native and (through a generated bridge library, docs/spec/transforms.md) the VM run it, every other backend names it
  unsupported, and a v33 to v43 module loads with no foreign imports. v43 appends the bitwise opcodes `AndI32` to `ShrU64` (see Bitwise operations);
  a v33 to v42 module still loads. v42 appends `FunctionAddress`, `CallIndirect` and `CallIndirectVoid` (see
  Function addresses). v40 appends `FmaF32` and `FmaF64` (see Fused multiply-add). Migration: the
  module layout is unchanged, so a v33 to v41 module still loads (it cannot hold the opcodes) and a writer always
  writes v42; the loader refuses an opcode newer than the module's version. v39 marks string literal pushes, as the
  string literal paragraph below describes. v38 (TODO-5922, the IR link) appends one section after the host imports: a
  count and, for each function that is an import (`IrFunction::isImport`: a name and a parameter count, no
  instructions, the name of the library that defines it), its index and library name; and an entry index of
  `0xFFFFFFFF` means no entry point (a library has none). Migration: a v33 to v37 module has no such section, so the
  loader reads it as a module with every function defined and an entry index in range, and a writer always writes
  v38, so a loaded older module is written back with an empty import section; the opcodes are unchanged. A module
  that still has an import fails validation (`IR function <name> is an import of library <lib> that was not
  linked`). v37 appends `ConditionWait` and `ConditionNotify` (see Conditions) and the
  effect mask bit of `channel`. Migration: the module layout is unchanged, so a v33 to v36 module still loads and
  is written back as v37; the loader refuses an opcode newer than the module's version, and a v37 module does not
  load in an older build. v36 appends `MutexLock` and `MutexUnlock` (see Mutexes) and the effect mask bit of
  `lock`. v35 appends the five atomic opcodes (see Atomics). v34 appends `TaskSpawn` and
  `TaskWait` (see Tasks) and is the first version
  that also loads the previous one: a v33 module has the same layout and cannot hold the task opcodes, which the
  loader refuses in it; v33 appends `Trap` and numbers local addresses across all live frames (see
  Frames & stack); v32 appends the `bytes` host value kind (`Pointer<u8>` host parameters); v31 retires run-time string indices (a host function can no longer return `string`; same module layout); v30 appends the `text` host value kind; v29 appends the `u8` host value kind; v28 adds `HeapAllocBytes`, `LoadU8`, `StoreU8` and `ZextU8`). Before that, PSIR v23 (adds a per-function `parameter_count` field on top of v22’s
  source-unit/file identity in source-map metadata, v21’s `HeapRealloc`, v20’s `FileReadByte` and
  `HeapFree`, v19’s per-instruction source-map metadata keyed by debug ID, v18’s instruction debug IDs, v17’s local
  debug slots, v16’s function-call opcodes `Call`/`CallVoid`, v15’s execution metadata, v14’s float return opcodes,
  v13’s float arithmetic/compare/convert opcodes, and v12’s struct field visibility/static metadata, `LoadStringByte`,
  `PrintArgvUnsafe`, `PrintArgv`, `PushArgc`, pointer helpers, `ReturnVoid`, and print opcode upgrades).
- **Frames & stack:** VM/native execution starts at the entry frame and pushes/pops frames for `Call`/`CallVoid`; each
  frame stores locals in 16-byte slots while the operand stack stores raw `u64` values interpreted by opcode (ints,
  floats as bits, and indices). A local address (`AddressOfLocal`) is `(base + index + 1) * 16`, where a frame's `base` is
  its caller's base plus the caller's local count (the entry frame's base is 0): the live frames' locals form one
  numbering that starts at the second slot, so address 0 (a null reference or pointer) names no local, so an address of a caller's local names the same slot in every callee, which reads and writes it through
  `LoadIndirect`/`StoreIndirect`. An address below the first slot (0) or beyond the live frames faults (`invalid indirect address in IR`). The simple
  C++ emitters and GLSL keep their own local numbering from 0 and do not fault on address 0. **Wasm** keeps the VM's
  numbering and faults over a shadow stack in its linear memory: a mutable `i32` global holds the number of live
  slots, a function that takes an address (every slot of its frame is then reachable) keeps all its IR locals in a
  frame of the shadow stack (8 bytes per slot, the raw bits of the VM's slot: an `i32` sign-extended, an `f32` zero-extended)
  instead of in wasm locals, reserves the frame at entry and gives it back at every return, and a function that takes no
  address uses no memory. A local address is `(base + index + 1) * 16` with `base` the live slots below the frame, as on
  the VM, so a callee reads and writes a caller's local through the address it was passed and `plus(location(v), 16i64)`
  names the next slot. A helper function of the module (`slotAddress`) checks every `LoadIndirect`/`StoreIndirect` address in
  the VM's order (an address that is not a multiple of 16 is `unaligned indirect address in IR: <address>`; address 0, an
  address beyond the live slots and a heap address are `invalid indirect address in IR: <address>`), writes `VM error: ...`
  and the address in decimal to stderr and calls `proc_exit(3)` on the WASI profile, and traps (`unreachable`) on the browser
  profile. The shadow stack starts with 131072 slots (16 pages after the module's static data and the heap regions). A
  frame that does not fit grows the memory with `memory.grow` (the helper `growShadowStack` takes half again as many slots
  as the stack has, or what the frame needs when the host refuses that), as the VM's locals arena grows. The stack grows
  where it is while it is the last region of the memory; once the heap has moved its regions to the end (below), the
  stack moves to a new region at the end instead (the live slots are copied; local addresses are numbered from the base,
  so none changes, and a function that keeps a frame recomputes its frame pointer after each call);
  a host that refuses the pages the frame needs gives the VM's `VM error: VM call stack overflow` and exit code 3 on the
  WASI profile and a wasm trap on the browser profile. A single frame of more than 2^28 slots (2 GiB) is refused at
  compile time. The call depth is not counted (a recursion past the VM's 4096 frames is the host's stack, TODO-6143), and
  the base of the stack is a mutable global of a module that has a heap. Frames are not zeroed: a slot is written before
  it is read.
  Indirect addresses must be 16-byte aligned. The step kernel resolves a local address against the current frame first
  and then the frames below it; the fast kernel and the optimized C++ emitter keep the same numbering (the fast kernel's
  locals arena is laid out that way, and generated C++ registers each addressable frame). The arm64 native backend
  uses machine addresses: a local's address is its place in its frame on the machine stack, and a caller's frame stays
  in place while its callees run, so it too names the same slot in every frame. The x86_64 native backend and the Linux
  JIT still resolve local addresses against the current frame (TODO-5752); the JIT refuses a function that takes a
  local address and calls.
- **Tasks (PSIR v34):** `TaskSpawn f` pops function `f`'s parameters, in order, and starts a task: a call stack of
  its own whose operand stack starts with them, which `f`'s first instructions store as its parameters. It pushes the
  task handle (tagged bits 48-62, a generation in bits 32-47, the task's slot in bits 0-31; never a heap or local
  address). `TaskWait` pops a handle, waits until that task has ended and pushes its result (0 when `f` returns
  nothing); the handle is consumed, so a second wait faults (`task handle already waited`), as does a value that is
  not a handle (`invalid task handle in IR`). Each call stack numbers its own locals from 0, so a local address does
  not cross to another task; all tasks share the heap. The VM runs every task on its one OS thread
  (`VmTaskScheduler` in `runtime/vm/src/VmTaskScheduler.cpp`) and switches only at a spawn, a wait and a task's end.
  The default schedule is eager: a spawn runs the new task until it ends or blocks, then its spawner continues, so a
  program prints exactly what it prints with each spawned call run inline; a blocked task yields to the
  lowest-numbered runnable task (tasks are numbered in spawn order, the main task is 0). `--vm-schedule-seed <n>`
  (`primec --emit=vm`, `primevm`) or `PRIMESTRUCT_VM_SCHEDULE_SEED` picks the next runnable task at every switch point
  with a splitmix64 generator seeded by `n`, so the same seed gives the same run; tests run several seeds and expect
  the same output to show a program is free of races. When no task can run the VM faults with `deadlock: every task
  is waiting` (exit code 3); the main task's return ends the program, and a `Trap` in any task ends it with its code.
  A host call is not a switch point: it never hands over to another task, with or without a seed. A program that polls a
  host function in a loop (a server accepting connections while workers serve them) therefore cannot let its workers
  run on the deterministic scheduler, because the poller keeps the one OS thread. Such a program runs with
  `--vm-threads` and `Reentrant` host functions (Tasks on threads, Host calls), so a blocking call blocks only its own
  task; a test that must stay on the deterministic scheduler blocks its poller's stop closure on a `Channel` the
  handlers fill (decided 2026-11-20).
  The vm and optimized C++ targets and serialized bytecode accept the task opcodes; validation also rejects a
  `TaskWait` whose operand is not a `TaskSpawn` result on every path (through locals and `Dup`). A module with task opcodes runs under that
  scheduler with every task on the flat loop (Execution kernels), the native JIT declines it, and a debug session runs them on the same
  scheduler one instruction at a time (below). Lowering for the vm target, serialized bytecode and the
  optimized C++ emitter turns
  `[Task<T>] t{[spawn] f(args)}` into the arguments, evaluated in the spawner, and `TaskSpawn f` stored in `t`, when
  every parameter of `f` is a plain scalar and its result a scalar or void (f becomes a real call even when it is a
  tiny leaf); every read of `t` (`wait(t)`, a name in a multi-wait tuple) is `LoadLocal t; TaskWait`.
  A parameter or result that is a `String`, another struct outside the collections, or a closure (a `Function`,
  borrowed or `copy`/`move`) crosses in one heap block per spawn (`LowerSetupStageState::TaskSpawnSite`), since a
  local address does not cross: the spawner binds each struct argument in a hidden local of its own scope (a copy
  of a named value, a temporary taken over), allocates the block (`HeapAlloc`: the result's slots, then each struct
  argument's slots, which alias the hidden local), and passes the block addresses as the task's parameters, the
  block's start last as the result address of the address ABI. While the task may run, the drop flag of a lent
  argument is off; an owned (`copy`, `move`) closure is destroyed by the task. With a struct result `t` is a struct
  local of the spawner's frame whose drop flag starts off, and a read of `t` is `TaskWait`, a copy of the result
  slots from the block into `t`, the drop flags of `t` and of the lent arguments turned on, and `HeapFree` of the
  block; `wait(t)` then reads that place, so a binding or call argument copies from it and `t` destroys its value
  when its scope ends. What the task allocated for the result (a `String`'s bytes) is freed by the spawner; on
  `optexe` that free is queued to the task's arena. A builtin `vector<T>` is a pointer to a 5-slot record of the frame
  that made it (the buffer is on the heap), and such a record cannot cross to another call stack: the spawner binds a
  vector argument in a hidden `mut` local of its scope (a copy of the name or place, or a fresh vector), copies the
  record into the block and passes the block address; the hidden local's drop flag is off while the task may read the
  vector (lent), and for a `copy` or `move` parameter for good, since the task's body destroys it. A vector result
  is returned the same way: the body copies the record of the returned local into the result block and clears the
  local's drop flag, and the wait moves the record into a frame record of the waiter, whose binding owns the vector
  (`wait(t)` is a fresh vector). A `copy` or `move` parameter of a scalar is the task's own slot
  (the spawner evaluates the argument), and one of a struct is the block's copy, which the task destroys. The stdlib `Vector` and `Map` are
  structs, so they cross like any struct: the spawner binds the argument in a hidden struct local (its `Copy` helper
  copies the buffer), copies the slots into the block, and the task owns the copy when the parameter is `copy` or
  `move` (a `copy mut` one is its own value, not a reference to a place of the spawner), and a result is moved to the
  waiter as for a struct. The builtin `map<K, V>` is the stdlib storage struct declared with `key_value_type` (two `Vector` fields whose
  `Copy` and `Destroy` helpers own the buffers), so a map parameter (borrowed, `copy` or `move`) and a map result cross
  the same way. A sum crosses like a struct too, with one owner decided: the hidden local the spawner binds is a
  deep copy of a named sum (`emitActiveSumPayloadCopyFromSumPtrs`), the sum `move(name)` hands over, or a fresh value;
  the spawner's flag for it is off while the task runs (a borrowed parameter, restored at the wait) or for good (a
  `copy` or `move` parameter, whose body destroys the active payload through a drop entry with the sum definition,
  `registerRealCallOwnedParameters`), and a sum result is moved to the waiter as for a struct (TODO-5847). Any other
  spawned call (a `mut` parameter, a `string`, a vector result that is not a `mut` local the task built, a sum
  argument that is not a name, `move` of a name or a fresh value, a callee with `on_error`, `require` or `try`, a
  method) runs inline, which is a legal schedule, and
  `--opt-report` says so: `lowering: spawn of /f runs inline: <reason>`.
  Every other backend runs every spawned call inline; a `Task<void>` spawn there is the call as a statement.
  **Wasm (single-threaded, TODO-6128):** the WASI profile accepts the `task` effect and runs every spawned call inline at its
  `spawn`, as the other backends do; `wait(t)` then reads a value that is already there, so a `TaskWait` never blocks.
  This is the VM's default schedule exactly as long as no task blocks, and that is the rule that decides which programs
  Wasm runs: the VM's schedule is eager (a task runs until it ends or blocks, then its spawner continues), so a program
  whose tasks never block gives on Wasm the output and exit code it gives on the VM, whatever the VM's schedule seed. A
  task blocks at exactly two places, a `MutexLock` of a lock another task holds and a `ConditionWait` (a `Channel` send
  into a full queue, a receive from an empty one, or any wait on a condition whose predicate is false); a program whose
  run reaches one needs a switch to another task, which one thread cannot make, so its answer depends on the
  interleaving and Wasm refuses it. The refusal is raised at the blocking site when the run reaches it (exit code 3 and
  a message that begins `wasm:` and names the single-threaded run and the opcode), never by running
  on silently, so the refusal never changes a result. `wasm-browser` has no effect bits at all and refuses every task
  program. Atomics are plain memory operations (Atomics), and locks, conditions and `Channel` run as described under
  Mutexes and Conditions.
- **Atomics (PSIR v35):** five opcodes work on one slot through its address, all sequentially consistent. The
  immediate is the width, 32 or 64 (anything else is invalid IR); the address is pushed first.

  | Opcode | Pops | Pushes |
  | --- | --- | --- |
  | `AtomicLoad` | address | the value |
  | `AtomicStore` | address, value | nothing |
  | `AtomicAdd` | address, delta | the value before the addition, which wraps |
  | `AtomicExchange` | address, value | the value before the store |
  | `AtomicCompareExchange` | address, expected, desired | 1 when the slot held `expected` and now holds `desired`, else 0 |

  The address is a slot, or an 8-byte aligned address of a byte region whose 8 bytes lie in one live region (the owner
  count inside a `SharedString`'s text block): the cell is those 8 bytes as a native-endian 64-bit integer. An
  unaligned byte address faults with `unaligned atomic address in IR` and one whose 8 bytes are not in a live region
  with `invalid atomic address in IR`, on the VM and in `optexe`. Every byte region starts at a multiple of 8 and
  occupies a multiple of 8 bytes of the heap (it is exactly as long as it was asked to be, and the rest is not
  addressable).

  A 32-bit operation works on the low half of the slot's value and leaves the slot sign-extended, like every `i32`. Under `--vm-threads`
  they are real sequentially consistent atomics across the task threads (Tasks on threads, below).
  The source of these opcodes is `/std/sync` (docs/spec/stdlib-reference.md, Shared state): its `[host]`
  definitions named `/std/sync/__psatomic_*` are not host imports; the lowerer turns a call of one into its opcode,
  so `hits.add(1i64)` on an `Atomic<i64>` is

  ```
  LoadLocal local 6
  LoadLocal local 8
  AtomicAdd i64
  ```

  with the cell's address in local 6. The VM's tasks share one thread, so it reads and writes the slot plainly,
  with the address checks of `LoadIndirect`; under a schedule seed each atomic operation is a switch point, so a
  load and a later store of one task can have another task's operation between them, and without a seed it is
  none. `optexe` uses `std::atomic_ref<uint64_t>` on the slot (the compiler's `__atomic_*` builtins where the
  library has no `atomic_ref`); that runtime is pasted into the program only when the module has an atomic opcode,
  so other programs are unchanged. The arm64 native emitter (TODO-5950) emits LSE instructions on the 8-byte cell:
  `ldar`, `stlr`, `swpal`, `ldaddal` and `casal`, all sequentially consistent; a 32-bit operation computes in 64 bits
  on sign-extended operands (an add through a `casal` loop) so the cell stays sign-extended, and the byte-region
  cell form (the owner count of a `SharedString`) is the same instruction on the aligned address (native has no
  region table, so an unaligned or dead cell is not checked). The WASI profile of Wasm (TODO-6321) runs them as plain
  memory operations, since a module has one thread: each is the load and the store of the 8 byte cell (the address checked
  as a slot by `slotAddress`, and, in a module with byte regions, as `atomicCell` does for a byte-region address: a
  multiple of 8 with its 8 bytes in one live region; the faults are exit code 3 with the indirect-address message, where the
  VM's text says `atomic`); a 32-bit width wraps and sign-extends the stored value, `AtomicAdd` wraps in the width, and
  `AtomicCompareExchange` compares the sign-extended 32-bit values. IR validation accepts the opcodes for the VM,
  serialized IR, the C++ emitters, arm64 native and the WASI profile and rejects them for the rest: `atomic operations are
  not supported by the wasm-browser backend` (`glsl`; native on a host that is not arm64 macOS). The effect mask bit of
  `atomic` is `1 << 13`; the WASI profile accepts it.
- **Mutexes (PSIR v36):** `MutexLock` and `MutexUnlock` each pop the address of one heap slot, the lock, and push
  nothing (immediate 0). The slot holds 0 while the lock is free. `MutexLock` takes a free lock, waits for a held
  one, and faults with `mutex locked again by the task that holds it` when the caller holds it; `MutexUnlock`
  frees it and faults with `mutex unlocked by a task that does not hold it` otherwise. Under
  `--vm-threads` the lock blocks the OS thread and a wait that can never finish is the deadlock fault (Tasks on
  threads, below). Their source is
  `Mutex<T>.locked` of `/std/sync` (docs/spec/stdlib-reference.md, Shared state), through the `[host]`
  definitions `/std/sync/__psmutex_lock` and `__psmutex_unlock`, which the lowerer turns into the opcodes as it
  does for atomics: `locked` is

  ```
  LoadLocal <cell>
  MutexLock
  ... the body, called with a reference to the value ...
  LoadLocal <cell>
  MutexUnlock
  ```

  where the unlock is the `Destroy` of a local that holds the lock, so it runs on every way out of the body.
  On the VM the slot holds the holder's task number plus one. Both opcodes are switch points under a schedule
  seed; a task that finds the lock held is blocked on it and runs again when it is freed, and blocked tasks count
  for `deadlock: every task is waiting`. The flat loop hands a task to the scheduler at each mutex opcode (Tasks). `optexe` stores the holder's thread state address in the slot: taking a free lock and freeing one that
  nobody waits for is one atomic operation on the slot, and a thread that finds the lock held sleeps on a
  condition variable of the program that an unlock signals (`OptCppMutexRuntime` in
  `compiler/backends/opt_cpp/src/IrToOptCppRuntime.h`, pasted only into a module with mutex opcodes, so other programs are
  unchanged). A thread that sleeps for a lock counts as waiting (Tasks on threads, below), so a wait that can
  never finish is the VM's `deadlock: every task is waiting` there too. arm64 native (TODO-5951) keeps the holder's thread token (the thread pointer, TPIDRRO_EL0 without its low
  bits) in the slot: taking a free lock is one `casal`, freeing one nobody sleeps for a store-release; a contended
  thread sleeps on a program-wide `pthread_cond_t` behind a `pthread_mutex_t` in the data segment, with the live,
  blocked and round counts of `optexe`'s `OptCppWaitRuntime`, so a wait that can never finish is `deadlock: every
  task is waiting` there too (`compiler/backends/native/src/NativeEmitterInternalsArm64Sync.h`; the entry function of a module
  with a lock or condition opcode writes the static initializers of the gate and the condition variable, and its
  tasks count themselves as live and signal when they end). The WASI profile of Wasm (TODO-6322) runs them on one thread,
  as the VM's step kernel does where one call stack runs: `MutexLock` of a free lock stores 1 in the slot, `MutexUnlock`
  of a lock that is not held is the VM's fault (`mutex unlocked by a task that does not hold it`), and `MutexLock` of a
  lock that is held is a blocking site (below), because with one thread nobody can free it. IR validation accepts the
  opcodes for the VM, serialized IR, the C++ emitters, arm64 native and the WASI profile and rejects them for the rest:
  `mutex operations are not supported by the wasm-browser backend` (`glsl`; native on a host that is not arm64 macOS). The
  effect mask bit of `lock` is `1 << 14`; the WASI profile accepts it.
- **Function addresses (PSIR v42):** `FunctionAddress f` pushes the address of function `f`, which is `f + 1`, so that
  0 names no function; its immediate is an index into `IrModule::functions`, so the IR link renumbers it and a function
  that only an address names stays in the module (the link and the reachability walks use the operand class
  `Function`). `CallIndirect p` and `CallIndirectVoid p` take the address as the deepest of `p + 1` stack slots with
  the callee's `p` parameters above it (the order a `Call` leaves them), remove the address and call the function it
  names; `CallIndirect` pushes the result and `CallIndirectVoid` nothing. An address that is 0, past the table or of a
  function with another parameter count than `p` is a runtime fault (`indirect call through a null function address`,
  `indirect call through an invalid function address`, `indirect call passes 2 parameters to /double, which takes
  1`). A `Function` value holds such an address and its environment (docs/spec/value-lifecycle.md, Function values).
  The VM's step kernel runs the opcodes (the call removes the address from under the parameters and enters the callee
  as a `Call` does; a debug session steps through it and a task runs it); the fast kernel runs them too (a dispatch label
  each; the call removes the address by shifting the parameters down one slot, then enters the callee as a `Call`
  does, with the step kernel's faults in the same order). The optimized C++ emitters (`optcpp`, `optexe`) emit
  `FunctionAddress` as the constant and `CallIndirect` as a call of a generated `ps_call_indirect_<p>` function, a
  switch over every function with `p` parameters, with the VM's three faults and exit code 3. The arm64 native emitter
  emits `FunctionAddress` as the constant `f + 1` and keeps every function whose address is taken (it is emitted and
  takes its parameters from the value stack, not in registers); `CallIndirect p` moves the address from under the `p`
  parameters into `x16`, shifts the parameters up over its slot and `bl`s a dispatch routine, emitted once after the
  functions, that subtracts 1, compares the index with the function count, loads a 32-bit offset and the function's
  parameter count from a table that follows it, compares the count with `p` (which the call site passes in `x17`) and
  `br`s there, so the callee returns to the call site; an address that is 0, past the table or of a function that was
  not emitted or takes another parameter count than `p` ends the program with exit code 3 (no message). Wasm (both profiles) emits `FunctionAddress` as the `i64` constant `f + 1` and keeps a table of
  `N` function references (one per IR function; an `elem` segment fills the slot of each function whose address the
  module takes with a thunk of type `(i64 x p) -> i64` that converts its slots to the function's parameter types and
  the result back, 0 for a void function). `CallIndirect p` converts the arguments to slots, turns the address into
  the `i32` table index `address - 1` and runs `call_indirect` of the type of `p` slots; a null address, an address
  past the table and a function of another parameter count trap (no VM message; the node runner of the program
  matrix reports 99), and an address of 2^32 or more wraps in the `i32` index. The parameter types of a function
  reached only through an address are the types the indirect calls pass, merged as for a `Call`, and the result of a
  `CallIndirect` is the widest result type of the candidate functions (an `i32` and an `i64` result merge to `i64`). The simple C++ emitters (`cpp`, `exe`) emit `FunctionAddress` as the
  constant and `CallIndirect` as a call of a generated `psCallIndirect<p>` function (the checks of the optimized
  emitter's `ps_call_indirect_<p>`, the VM's three messages on stderr and exit code 3) that shifts the parameters down
  over the address on the shared stack and calls the matching function; they take the address ABI of real calls, so a
  `Function` of any signature the VM takes lowers there. On arm64 native, a function that has `CallIndirect` keeps the stack form (it is not
  register-allocated). IR
  validation accepts the
  opcodes for the VM, arm64 native, Wasm, the C++ targets, serialized bytecode and `Any` (`irTargetRunsIndirectCalls`). GLSL, which has no calls through addresses, refuses a module that has them in validation (`calls through function addresses are not supported by this target: FunctionAddress`, naming the first opcode found). x86_64 native and the Linux JIT still take the linked module through `expandIndirectCalls`
  (`primec/ir/IrIndirectCallExpansion.h`, run by `prepareIrModule`): `FunctionAddress f` becomes `PushI64 f + 1`, and a
  `CallIndirect p` stores its address and parameters to locals and compares the address with the address of each
  function whose address the module takes and that has `p` parameters, calling the match with a direct `Call`; an
  address that matches none ends the program with exit code 3. The expansion goes when the last back end runs the
  opcodes itself (docs/roadmap/todo.md: TODO-6318, x86_64 native and the JIT; GLSL refuses the opcodes, TODO-6315).
- **Function address markers:** two compiler-internal definition markers give the opcodes a place in the source
  (`primec/semantics/FunctionAddressDefinitions.h`). Both have an empty body and an explicit return type.
  `[function_address("/path") return<u64>] address_of_def() {}` takes no parameters; a call of it is the address of the
  definition it names: the lowerer reserves that definition as a real-call function and emits `FunctionAddress`. A path
  that names no definition is refused by the validator (`function_address names no definition (/missing)`), and one that
  names the entry or a definition whose parameters or result no real call takes by the lowerer
  (`function_address of /say_address names /say, which cannot be a real call on this target`).
  `[indirect_call return<R>] call_it([u64] address, [P0] p0, ...) {}` takes the address as its first parameter and the
  callee's parameters after it; a call of it binds them as for any real call (the address ABI: structs, `mut` places and
  references pass as addresses and a struct result comes back through the caller's block, so every function an address
  can name has the parameters after the address and the result of the declaration) and the lowerer emits `CallIndirect`
  (`CallIndirectVoid` for a `void` result) with the callee's parameter count; the definition has no function in the
  module. A one-slot `Pointer<T>` result is allowed. A target without the call ABI of structs
  (x86_64 native, which takes scalar parameters only until TODO-5752) does not lower a `Function` with a struct or
  `Reference` parameter. The simple C++ emitters (`cpp`, `exe`) take the address ABI (below). The `Function` value of docs/spec/value-lifecycle.md is built on
  these two.
- **Bitwise operations (PSIR v43):** `AndI32`, `OrI32`, `XorI32`, `ShlI32`, `ShrI32`, `AndI64`, `OrI64`, `XorI64`,
  `ShlI64`, `ShrI64` and `ShrU64` pop the right operand (the shift count), then the left one, and push the result
  (immediate 0, no fault). They are pure opcodes of `IrPureSemantics.h`, so the VM kernels, constant folding and the
  C++ emitters share one definition. `And`, `Or` and `Xor` work on the full slot; the shifts take the count modulo the
  width: the I32 shifts use its low 5 bits, shift the low 32 bits of the left operand and push the result
  sign-extended (so no `SextI32` follows them), the 64-bit shifts use its low 6 bits. `ShrI32` and `ShrI64` shift in
  copies of the sign bit and `ShrU64` shifts in zeros. Lowering (docs/spec/host-and-core-library.md, `bit_and`) picks
  the I32 forms for `i32` and the 64-bit forms for `i64`, `u64` and `u8`; `bit_not` is an `Xor` with all bits set
  (255 for `u8`), and a `u8` shift masks its count with `7` first, and a `u8` `shl` is followed by `ZextU8`. Each
  backend gets the semantics from its own instructions: wasm `i32.shl`/`i64.shr_s` and friends (which mask the count
  the same way), arm64 `AND`/`ORR`/`EOR` and `LSLV`/`ASRV`/`LSRV` (the W form plus `SXTW` for the I32 shifts), x86_64
  `and`/`or`/`xor` and `shl`/`sar`/`shr` by `cl` (32-bit plus `movsxd` for the I32 shifts), and GLSL `&`, `|`, `^`,
  `<<`, `>>` on its 32-bit ints with the count masked by 31. The native JIT runs them through the VM's handlers.
  Migration: v43 only appends the opcodes, so a v33 to v42 module loads unchanged and a writer always writes v43.

  ```
  [i32] main() {
    [i32] flags{5}
    return((flags & 4) | 1 << 3)
  }
  ```

  lowers (`--dump-stage ir_lowered`) to

  ```
  PushI32 5
  StoreLocal local 0
  LoadLocal local 0
  PushI32 4
  AndI32
  PushI32 1
  PushI32 3
  ShlI32
  OrI32
  ReturnI32
  ```
- **Fused multiply-add (PSIR v40):** `FmaF32` and `FmaF64` pop `c`, then `b`, then `a` and push `a * b + c` rounded
  once, the result of C's `fmaf` and `fma` (`std::fma`); the product is not rounded before the addition, so the result
  can differ from `MulF32` then `AddF32` (and the `F64` forms), which round twice (immediate 0, no fault). The `fma`
  builtin lowers to one of them. They have three operands, so they are outside the one- and two-operand pure opcodes of
  `IrPureSemantics.h`; `evalFmaOpcode` there is their value, which the VM kernels (step and flat loop) and the constant
  folder call, so a folded and a run `fma` agree bit for bit (a NaN result is never folded). Each backend:

  | backend | form | rounding |
  | --- | --- | --- |
  | VM (step kernel, flat loop), constant folding | `std::fma` | once |
  | `optcpp`, `optexe`, `exe` (the C++ emitters) | `std::fma` (the host's fused instruction; the host compiler runs with `-ffp-contract=off`) | once |
  | arm64 native (Mach-O), stack and register-allocated functions | `FMADD`; a function that has the opcode keeps the stack path | once |
  | GLSL | `fma()` (the narrowed f64 path computes it on f32 payloads like the other f64 operations) | once |
  | Wasm (WASI and browser profiles) | WebAssembly has no fused instruction: a call of a helper function the module carries (`FmaF32`: the exact f64 product and a round-to-odd f64 sum, then one demotion; `FmaF64`: a soft-float on the bit patterns with an exact 128-bit product, an aligned add with a sticky bit and one round to nearest even, subnormals, infinities and NaN included) | once (slower than a fused instruction) |
  | x86_64 native (ELF) | the opcode becomes `StoreLocal t; Mul; LoadLocal t; Add` before emission (`expandFusedMultiplyAdd`, `primec/ir/IrFmaExpansion.h`) | twice, until FMA3 `vfmadd231` lands |
  | the Linux x86_64 JIT | not inline and not bridged, so a module with the opcode stays on the interpreter | once |

- **Conditions (PSIR v37):** `ConditionWait` and `ConditionNotify` let a task that holds a lock wait until another
  task has changed what the lock guards. A condition is the address of one heap slot. `ConditionWait` pops the
  address of a lock the task holds (on top) and the address of a condition, frees the lock and leaves the task
  waiting until the next `ConditionNotify` on that condition; it does not take the lock again, the `MutexLock`
  that follows it does. `ConditionNotify` pops the address of a condition and wakes every task that waits on it.
  Both push nothing (immediate 0). A wait by a task that does not hold the lock faults with `condition wait by a
  task that does not hold the lock`. A notify wakes only the tasks that already wait, so a waiter checks what it
  waits for in a loop with the lock held, and the notifier changes it with the lock held. Their source is
  `Channel<T>` and `RwLock<T>` of `/std/sync` (docs/spec/stdlib-reference.md, Shared state), through the `[host]` definitions
  `/std/sync/__pscondition_wait` and `__pscondition_notify`; a wait in `receive` is

  ```
  LoadLocal <condition>
  LoadLocal <cell>
  ConditionWait
  LoadLocal <cell>
  MutexLock
  ```

  The third `[host]` definition of a channel, `/std/sync/__pschannel_send_closed`, is no opcode: the lowerer
  writes the runtime error `send on a closed channel` (a line on `stderr` and exit code 3, as for an array index
  out of bounds). On the VM a waiting task is blocked on the condition's address, and a notify makes the tasks
  blocked on it runnable; the slot's value is not used. A wait and a notify are switch points under a schedule
  seed, and a task that waits counts for `deadlock: every task is waiting`. Under `--vm-threads` a wait sleeps the
  OS thread until a notify that comes after it (Tasks on threads, below). Where one call stack runs (a module
  without tasks) a notify does nothing and a wait is that deadlock. The flat loop hands a task to the scheduler at each
  condition opcode (Tasks). On `optexe` the slot counts the notifies: a wait reads the count and
  frees the lock with the program's wait gate held, then sleeps on the program's condition variable until the
  count has changed, and a notify adds one and signals when a thread sleeps (`OptCppConditionRuntime` in
  `compiler/backends/opt_cpp/src/IrToOptCppRuntime.h`, pasted only into a module with condition opcodes, so other programs are
  unchanged). A thread that sleeps for a notify counts as waiting (Tasks on threads, below). arm64 native sleeps a condition
  waiter on the same program-wide condition variable (the slot counts the notifies). The WASI profile of Wasm
  (TODO-6322) runs `ConditionNotify` as a check of its address (it wakes nobody) and `ConditionWait` as a check that the
  caller holds the lock (`condition wait by a task that does not hold the lock`) followed by a blocking site: a wait can
  never be notified when one thread runs every task, so it ends the program with exit code 3 and the message `wasm: a
  task would wait for a condition (ConditionWait): Wasm runs every task to its end at its spawn, so this program needs
  another thread` (a held `MutexLock` ends it the same way with `... for a lock that is held (MutexLock) ...`); the
  VM's `deadlock: every task is waiting` is the same situation where no other task can run. This is the refusal of the
  interleaving rule (Tasks, Wasm): a `Channel` is its stdlib queue, whose send and receive never reach a wait while the
  queue is neither full nor empty. IR validation accepts the opcodes for the VM, serialized IR, the C++ emitters, arm64
  native and the WASI profile and rejects them for the rest before it looks at the atomic and mutex opcodes of the same
  module: `channel operations are not supported by the wasm-browser backend` (`glsl`; native on a host that is not arm64
  macOS). The effect mask bit of `channel` is `1 << 15`; the WASI profile accepts it.
- **Tasks in a debug session (`VmDebugSession`, `--debug-json`, `--debug-dap`):** a program that spawns tasks runs in
  a debug session on the deterministic scheduler above (eager, or the seed of `setScheduleSeed` / `--vm-schedule-seed`),
  one instruction or one scheduler opcode per step, with the same results, output and exit code as a plain run. A debug
  session never uses threads mode. Every task is a thread of the session: the main task is thread 1 and the task
  numbered `n` is thread `n + 1`; `VmDebugSession::threads()` and DAP `threads` list the main task and every task that
  has not ended (a task ends when its call returns, so an eager run lists a spawned task only while it is the one that
  runs or is waiting), named `main` or `task <n>: <function>`. A stop (breakpoint, step, pause or fault) is in the
  task that ran the instruction, `currentThreadId()` and the `threadId` of the DAP `stopped` event name it, and every
  task is stopped with it. `stackTrace` takes a thread id and answers that task's call stack; a frame id and a
  variables reference name their thread (the frame ids of thread 1 are the plain ordinals, as for a program without
  tasks, and thread `t` adds `(t - 1) * 2^20`). A step runs one instruction of the task that runs next, so stepping a
  `TaskSpawn` lands at the first instruction of the spawned task under the eager schedule. Breakpoints are by
  instruction and apply to every task. A program without tasks takes none of this path, and its DAP and `--debug-json`
  output is unchanged. `--debug-json` and `--debug-trace` record each step with the snapshot of the task that ran it;
  replaying such a trace (`--debug-replay`) is not covered.
- **State snapshot (`primestruct/snapshot`, `--debug-json-state`; `runtime/vm/include/primec/runtime/VmStateSnapshot.h`):** at
  a stop of a debug session the VM answers the typed state of the program, for tools that draw it (the VM inspector of
  `docs/architecture/VmInspectorPlan.md`). The DAP request `primestruct/snapshot` takes no arguments and answers, in the `body` of
  its response, one JSON object; `primevm --debug-json --debug-json-state` adds the same object as the `state` member
  of every `stop` event. A request before `launch` fails like any other. The order is fixed (tasks by id, frames
  innermost call first, locals by slot, heap by address), so two runs of a program to the same stop print the same
  bytes. Members:
  - `version` (1), `state` (`Paused`, `Faulted` or `Exited`) and `stopped_task` (the task id the stop is in).
  - `tasks`: one per task that has not ended (the main task is `1`, task `n` is `n + 1`, as the DAP thread ids), each
    `{id, name, frames}`. A frame is `{function, function_index, instruction_pointer, line, column, source, locals}`;
    `line` and `column` are 0 and `source` is empty without a source-map entry, and a caller's frame names its call
    instruction.
  - a local is `{slot, name, type, raw, value}`: `name` and `type` come from the function's `IrLocalDebugSlot` (an
    unnamed slot is `slotN` of type `u64`), `raw` is the slot's 64 bits in decimal and `value` reads them as the type
    (`i32`, `i64`, `u32`, `u8`, `bool`, `f32`, `f64`; an address, with a `Pointer<`, `Reference<` or `Ref<` type, in
    hex; any other type as the decimal of `raw`). A struct local has `fields` instead of `raw` and `value`: the
    debug slots the lowerer names `local.field` (and `local.field.inner` for a nested struct) are its fields, in slot
    order. The frame block of a struct is not the packed `IrStructLayout` (a header slot, then a 16-byte slot per
    scalar field, a nested struct inline with its own header, a builtin vector record five slots, and the slot that
    holds the block's address after the block), so the lowerer writes the slot of every field and the snapshot never
    derives slots from the byte offsets of the layout.
    A local of type `vector<T>` is the five slots of its record right before the slot that holds the record's
    address (a header slot, the count, the capacity, the data pointer and the owns-data flag), and the lowerer names
    none of them: the snapshot reads the address, finds the record in the same frame and gives the local the fields
    `count`, `capacity`, `data` (`Pointer<T>`) and `ownsData`, with the five slots no longer listed apart. A vector
    field of a struct is the record inline (the lowerer types it by the internal record struct) and shows the same
    four fields; a field the struct layout declares as a pointer is read as an address, not as the `i64` its slot
    kind says. A compiled program inlines the stdlib bodies of a call into the frame of its caller, so the frame of
    a program that builds a `map` lists the locals and the unnamed temporaries of those bodies too (TODO-6381).
  - `heap`: the one heap all tasks share, `{blocks, free_runs, no_owner}`. A block is `{address, kind, size,
    size_bytes, generation, created_by, owner}` and a free run `{address, kind, size, size_bytes}`; `kind` is `slots` (`size`
    counts 16-byte slots) or `bytes` (a byte region), `address` is a hex string, and a free run's address has no
    generation. Slot entries come first, then byte entries, each in address order.
  - **Owner and type of a block** (`runtime/vm/include/primec/runtime/VmHeapOwners.h`, `docs/architecture/VmInspectorPlan.md` section 3): a
    typed walk gives each live block `owner: {task, function, path}` plus `type`, `elements` and `retained_bytes`;
    `owner` is `null` (and the block has no `type`) when no walk reaches it. The roots are the locals of every frame:
    a struct local is read through the field types of its `IrStructLayout` (the declared type; the frame slot of a
    pointer field is named with its value kind), a builtin `vector<T>` local (typed as the program wrote it, `vector<Bag>`: its instance struct path has no element type) through its five-slot record (header,
    count, capacity, data pointer, owns-data flag), and a `Pointer<T>`, `Reference<T>` or `Ref<T>` local through its
    pointee. The walk follows a pointer that holds the address of a live block (an address with a stale generation, a
    stack address or a null owns nothing), then the elements of the block: `type` is `T` with `uninitialized<>`
    removed (`i32`, `Bag`, `Pointer<i32>`), `elements` is the block's size in `T` slots, and a stdlib `Vector` (or a
    builtin vector) walks only its first `count` elements. Paths read `local`, `local.field`, `local[2].field`: a
    vector or buffer is named by the local or field that holds it, and an element by its index. A block gets the first
    path that reaches it, in two passes: struct locals and vectors that own their buffer (`ownsData`) first, then raw
    pointer locals and borrowed views, so a temporary pointer to a map's buffer does not take the buffer from the map.
    `retained_bytes` is the block's bytes plus those of every block reached through its elements. A local of a type
    without an `IrStructLayout` (a monomorph the lowerer left out) is not walked. The struct layouts give only field
    order and types here: the slots are the frame layout of the previous bullet, never the packed byte offsets.
  - `heap.no_owner`: `{count, size_bytes, blocks}` of the live blocks with `owner: null` (a leak, or memory held only
    through a raw integer): "No owner" of the inspector. It is `{"count":0,"size_bytes":0,"blocks":[]}` when every
    block has an owner.
  - **Allocation table** (`runtime/vm/include/primec/runtime/VmAllocationTable.h`): a debug session records, per live heap block,
    the function, instruction, task and allocation number that made it, in a side table filled only when the step is a
    `HeapAlloc`, `HeapAllocBytes`, `HeapRealloc` or `HeapFree` (a normal run has no table, and the heap's layout is the
    same with and without it). Each block of `heap.blocks` has `created_by: {function, function_index,
    instruction_pointer, line, column, task, sequence}`, or `created_by: null` for a block the table has no record of
    (one a host function allocated). `sequence` counts the blocks the session has allocated, from 1; `line` and
    `column` are 0 when the instruction has no source position. A block moved by `HeapRealloc` keeps its site and its
    sequence; a freed block's record is dropped. `task` is the task that ran the allocating step (the thread id of the
    DAP: the main task is 1, task n is n + 1), taken before the step, not the one that runs next after it.

  ```json
  {"version":1,"state":"Paused","stopped_task":1,"tasks":[{"id":1,"name":"main","frames":[{"function":"/main",
  "function_index":0,"instruction_pointer":14,"line":7,"column":3,"source":"segment.prime","locals":[{"slot":0,
  "name":"seg","type":"/Segment","fields":[{"slot":1,"name":"start","type":"/Point","fields":[{"slot":2,"name":"x",
  "type":"i32","raw":3,"value":"3"},{"slot":3,"name":"y","type":"i32","raw":18446744073709551612,"value":"-4"}]},
  {"slot":4,"name":"length","type":"f64","raw":4612811918334230528,"value":"2.5"}]},{"slot":5,"name":"slot5",
  "type":"u64","raw":16,"value":"16"},{"slot":6,"name":"ready","type":"bool","raw":1,"value":"true"}]}]}],
  "heap":{"blocks":[],"free_runs":[],"no_owner":{"count":0,"size_bytes":0,"blocks":[]}}}
  ```

  (The example is one line in the wire format; `tests/fixtures/vm_snapshot/` holds the goldens of a program with
  structs on the stack, one with heap blocks and a free run, and one with two tasks.) A compile for a
  debugger (`--debug-json`, `--debug-dap`, a debug trace, or `--emit=ir`, the switch of `wantsUserSourceColumns`) has
  the lowerer name each local and each parameter of a function that is called in `IrLocalDebugSlot`; any other compile
  writes no names. A call it inlines is not a part of the caller's frame: the slots the inlined body took (its
  locals, parameters and the temporaries of its arguments) are recorded as one range, a slot with an empty name and
  the type `inline:<count>:<callee path>` (`primec/ir/IrLocalDebugSlots.h`; the serialized form does not change), and
  the snapshot and the DAP `variables` list none of them unless a named local of the caller claims the slot, as for a
  struct the caller binds from the call's result. The `main` of a program that builds a `map` therefore lists its own
  locals, not the locals of the stdlib helpers its calls expanded.
- **Tasks on threads (the VM, `--vm-threads`):** `primevm --vm-threads` and `primec --emit=vm --vm-threads` (the
  embedder's `Vm::setTaskThreads`) run each `TaskSpawn` on an OS thread of its own instead of under the deterministic
  scheduler; the default stays the deterministic scheduler and threads are opt-in (decided 2026-11-18), so without the
  flag nothing changes, and a program without tasks runs as before (its heap is the first
  arena, with today's addresses). The calling thread is the main task. A spawned task is a detached pthread with an
  8 MiB stack that runs a call stack of its own (`VmThreadedTasks` in `runtime/vm/src/VmThreadedTasks.cpp`) and numbers
  its locals from 0, as every task does. Each task runs on the flat loop (the fast kernel of Tasks above: its
  `VmFastTask` holds the task's operand stack, locals arena and frames) between scheduler opcodes, so a task costs
  the instructions of the same code in a program without tasks, plus a stop poll at every call and every jump that
  goes back; the thread that runs a task handles `TaskSpawn`, `TaskWait` and the atomic, mutex and condition opcodes
  itself, as real primitives, when the loop hands the call stack back at one, and resumes the loop after it. Whatever
  the flat loop declines (`PRIMEVM_KERNEL=step`, a module its CFG analysis rejects) runs on the step kernel. The task table (slots with generations, the handle format of Tasks above) and the flags below sit
  behind one mutex; `TaskWait` consumes the handle, sleeps on one condition variable until the task's function has
  returned and reads the result, with the faults of the deterministic scheduler (`invalid task handle in IR`, `task
  handle already waited`). A thread is started per live task (`too many live tasks` past a million, and
  `cannot start a task thread: <reason>` when the system refuses one), so a program that has thousands of tasks live
  at once is bounded by the operating system. **Heaps:** the VM allocates through `VmHeapArenas`
  (`runtime/vm/include/primec/runtime/VmHeapArenas.h`, shared with `optexe`): the main task uses arena 0 and each task thread
  an arena its spawner acquired, found by the arena number in address bits 41 to 46, so a block a task allocates has
  a non-zero arena number and an arena whose task ended is used again. The first spawn moves arena 0's storage into
  its address-space reservation while the main task is the only thread, so every address stays valid. A block a task
  returns (a `String`, a vector, a struct) stays valid after the task ended and is freed by the waiter through the
  owning arena's remote-free queue. **Host calls:** a `print`, a file operation and every embedder host function take
  one global lock, so a line is written by one thread at a time (the output sink needs no lock of its own) and a host
  function never runs twice at once; a host function that blocks therefore blocks every task's host calls. An
  embedder refines this per function (`VmHostBinding::threading`, `Script::setHostThreading`): `Reentrant` runs
  without the lock, so it may be entered by several threads at once and a blocking call blocks only its own task;
  `MainThreadOnly` (the native UI) runs on the thread that started the run and faults with `<name> called off the
  main thread` when a spawned task calls it; the default `Serialized` is the lock above. Without `--vm-threads` the
  flag has no effect. The `__pstext_*` functions the VM answers itself run without the lock, on the calling
  thread's own string heap. **Faults and cancel:** a fault, a `Trap` or the main task's return sets a stop flag that
  every thread polls every 256 steps and that wakes every waiter; the first of them is the run's outcome (its fault
  message, or the trap's or the return's value), and the run returns once every task thread ended, so the process
  survives and a task never hangs the run (a thread inside a blocking host call ends when that call returns). A task
  nobody waited for is stopped when the main task returns. `Vm::setCancelFlag` is polled too. The mode does not use
  the schedule seed, takes no JIT (`primevm` skips the native tier). The embed API offers it as `RunOptions::threads` (TODO-5899): a fault or `RunOptions::cancel` stops every thread, `Script::run` returns once all are joined, and a script without task opcodes starts no thread. Tasks run in parallel, so the
  order of what two live tasks print is not fixed.
  **Atomics, mutexes, conditions and deadlock (TODO-5897):** the atomic opcodes run on the slot through `std::atomic_ref`,
  sequentially consistent (a 32-bit add or compare-exchange is a compare-exchange loop on the sign-extended slot), so
  `Atomic<T>` and the owner count of a `SharedString` are real atomics across tasks. A lock slot holds 0 while free
  and the holder's task number otherwise (the main task is 1, spawned tasks count up from 2); a free lock is taken
  with one compare-exchange and a held one parks the thread on the run's one condition variable until an unlock wakes
  it (an unlock with nobody parked is one compare-exchange and takes no mutex). A condition is only an address: the run
  keeps a notify count for each condition some task waits on, a wait registers and frees its lock with the run's mutex
  held and sleeps until the count changes, and a notify with nobody waiting does nothing, so no wake-up is lost and the
  slot is never written. `Channel<T>`, `Mutex<T>` and `SharedString` work unchanged on these. The faults of the
  deterministic scheduler are the same (`mutex locked again by the task that holds it`, `mutex unlocked by a task
  that does not hold it`, `condition wait by a task that does not hold the lock`). Every thread that waits (in
  `TaskWait`, for a lock or for a notify) counts itself waiting; every lock release, notify and task end clears the
  count and wakes the waiters, which count themselves again only if they still have to wait. The thread that makes
  the count reach the number of live threads (the spawned tasks that have not returned, plus the main task) is the
  last that could have changed anything, so the run faults with `deadlock: every task is waiting` (exit code 3), as
  `optexe` does; a thread in a host call or spinning on an atomic counts as running, so a program that waits for a
  host function or an atomic is never reported as deadlocked. The fault stops and joins every thread like any other.
  `primevm --vm-threads --vm-repeat <n>` (primevm only) compiles the program once and runs the module `n` times, each
  on a fresh VM; the runs' output follows one another and the exit code is the runs' common one, and a run that exits
  otherwise ends the process with exit code 1 and a `vm-repeat: run <k> exited <x> but run 0 exited <y>` line. The
  concurrent corpus of `tests/vm_threads_corpus.txt` uses it so the front end is paid once per program (TODO-6030).
- **Bytecode (`primec --emit=ir`):** a `.psir` file is VM bytecode. `--emit=ir` lowers for the VM target (the one
  `Script::loadBytecode`, `primevm`, `--link` and library archives validate for), so struct, `String` and collection
  calls are real calls with the address ABI and a threaded program (`serveWorkers`-style tasks) can be saved. The
  validation target `Serialized` stays for the checks that name it.
  Schema v41 writes the instruction source map with each distinct source unit once (a table of strings; an entry holds a
  delta debug id, line, column, provenance and a unit index as LEB128 numbers), so a large program's map no longer
  repeats a file path per entry; v33 to v40 files still load and are rewritten as v41 (notes next to `IrSchemaVersion`
  in `compiler/ir/include/primec/ir/Ir.h`, golden `tests/fixtures/ir/schema40_two_units.bytecode`).
- **IR link (`primevm --link`; TODO-5922; docs/architecture/ModulesAndLibrariesPlan.md, section 9):** `primevm <program> --link
  <module.psir>` (repeatable; `--link=<path>` too) runs a program merged with serialized IR modules. The program is a
  source file or a `.psir` file; a `.psir` input is loaded and run without compiling. `linkIrModule`
  (`primec/ir/IrLinker.h`) merges each module into the one before it and keeps the program's entry. Functions merge by
  name: an import (`IrFunction::isImport`) resolves to the definition, an import nobody defines yet stays one, and a
  name defined twice is `duplicate definition of <name>`, except a generic instantiation (a path segment
  `<template>__t<hex digits>`, which the compiler derives from the template arguments): two definitions of one are one
  copy when their instructions are the same (a function, host import or string operand compared by the name or text it
  names, not by its index) and `instantiation <name> differs between the modules` otherwise; a name declared with two
  parameter counts is an error too.
  Struct layouts merge by name and must be equal (`struct layout of <name> differs between the modules`); host imports
  merge by name and signature (`host import <name> has two signatures`). The library's string table is appended and
  its `Call`, `CallVoid`, `TaskSpawn`, `CallHost` and string operands are rewritten by the operand classes of
  `primec/ir/IrOperandTable.h` (one row per opcode, checked by `scripts/checks/check_ir_opcode_table.py`: an opcode without a
  class fails the check and a `static_assert`). Debug ids of the library shift past the program's. After the last
  module, an import that is left is `undefined symbol <name> (library <lib>)` and the result is validated for the VM;
  any link error is a VM error with exit code 3 and the program does not run. **String literals (TODO-6031):** a string
  literal is a `PushI32` or `PushI64` of an index into the string table, and lowering marks each one
  (`IrInstruction::isStringLiteral`; in the serialized form the opcode bytes `0xFE` and `0xFF` stand for a marked `PushI32` and `PushI64`, since the opcode table already uses values above 127; PSIR v39), so the linker
  shifts exactly the marked pushes, wherever the string flows afterwards: a library function that prints a string it
  received as a parameter, or returns a literal, links like any other. The mark is a field in the padding of the
  24-byte `IrInstruction`, not an opcode, so the VM kernels, the fused `PushI32` sequences and every emitter see the
  push they always saw and ignore the mark; passes that build a new instruction (`InstructionRewriter::replace`) drop
  it and the constant folders do not treat a marked push as a constant. A byte after the import section of a v39
  module (`IrModule::stringPushesMarked`) says that every string push is marked. A module of v33 to v38 has no marks:
  it loads, runs and relinks as a program, but as a library with strings it is refused with `the library was written
  before IR schema v39 and does not mark its string literals; rebuild it` (the file name leads the message).
- **Synchronization record and replay (the VM, `--vm-record-sync`, `--vm-replay-sync`; TODO-5901):** a `--vm-threads`
  run is not repeatable by itself, so `primevm --vm-threads --vm-record-sync <path>` (also `primec --emit=vm`, the
  embedder's `Vm::setSyncRecordPath` and `RunOptions::syncRecord`) writes the order in which the run's tasks
  synchronized, and `primevm --vm-replay-sync <path>` (`Vm::setSyncReplayPath`, `RunOptions::syncReplay`) runs the same
  program on the deterministic scheduler in that order, so a threaded run can be repeated, stepped and inspected. A
  record needs `--vm-threads` (`--vm-record-sync records a --vm-threads run and needs --vm-threads`), a replay cannot be
  combined with `--vm-threads` or a record, and a replay ignores `--vm-schedule-seed`. Without either flag nothing
  changes: the recorder is a null pointer that the threaded primitives test, and the scheduler's replay check is one
  null test per scheduler opcode. **What is recorded:** one event for each `TaskSpawn`, `TaskWait` (when it completes),
  `MutexLock` (when the lock is taken), `MutexUnlock`, `ConditionWait` (when it registers and frees its lock),
  `ConditionNotify` and every atomic operation (load, store, add, exchange, compare-exchange), each with the number of
  the task that did it (the main task is 1, spawned tasks count up from 2 in the order of their spawn events, as lock
  slots hold them). `Channel<T>` and `Mutex<T>` are stdlib code over these opcodes, so a channel operation is the lock,
  condition and atomic events it is made of. Host input and output, string and heap operations and plain loads and
  stores are not recorded; a program that reads from the outside is replayed only if the host calls return the same
  bytes. **Ordering point:** the events are appended to one buffer under one mutex (`SyncLogRecorder`,
  `runtime/vm/src/VmSyncLog.h`). A lock event is appended after the lock was taken and an unlock event before it is
  released, so the log has the unlock before the next holder's lock; a condition wait is appended with the run's mutex
  held before its lock is freed and a notify with the mutex held, a spawn with the task numbered and a wait when the
  task has ended. An atomic operation is the one place the recorder serializes tasks: it holds the record mutex across
  the operation itself, so the log orders atomic operations as they ran (a recorded run therefore does not exhibit the
  races between two atomic operations that an unrecorded one does; a race between a lock and an atomic, or between
  plain accesses, is not hidden). The buffer is written in 64 KiB blocks and a faulted run still writes the events up
  to its fault. A module without task opcodes records a log with no events. **Format (version 1, little-endian):** a
  24-byte header (the bytes `PSSYNCLG`, the `u32` format version 1, a `u32` of 0, and a `u64` fingerprint), the events
  as 8-byte records (`u32` task number, `u8` kind, three zero bytes), and a trailer (a record of kind 0, then a `u64`
  count of the events). Kinds: 1 spawn, 2 wait, 3 lock, 4 unlock, 5 condition wait, 6 condition notify, 7 atomic load,
  8 atomic store, 9 atomic add, 10 atomic exchange, 11 atomic compare-exchange. The fingerprint is the FNV-1a hash of the
  serialized IR of the module (`serializeIr`), so a record is refused for another program and for the same program
  compiled with other options (another `-O` level changes the IR): `the sync record <path> was recorded from a
  different program (or the same program compiled with other options)`. A file that is not a record (`is not a sync
  record`), has another format version (`has format version <n> (this VM reads version 1)`), is cut short (`is truncated`)
  or holds a kind that is not an event (`holds an unknown event kind <n>`) is refused the same way, before the program
  starts. A change of the format raises the version, and a reader refuses a version it does not know. **Replay:** the
  deterministic scheduler lets a task run a scheduler opcode (spawn, wait, lock, unlock, condition wait, notify or an
  atomic operation) only when the next event of the record is that task's and has that kind; a task that reaches one
  out of turn is parked until the record gets to it, and the task whose turn it becomes is released after each event.
  Between two events a task runs on, so what a task prints between its own events appears in the order the tasks run,
  not in the order of the threaded run: output is reproduced when it is ordered by the synchronization (inside a lock,
  or after a channel receive), not when two tasks print without any. A replay that does what the record does not have
  fails with `sync replay diverged at event <n> of <total> (task <t> <kind>): <what>`; when no task can run and the
  record has events left, the same diagnostic, and when the record is used up and every task waits, the deadlock fault
  of the run that was recorded.
- **Tasks on threads (arm64 native, PSIR v34):** the direct Mach-O emitter runs each `TaskSpawn` on a pthread
  (TODO-5942; `compiler/backends/native/src/NativeEmitterInternalsArm64Tasks.h`). The spawner allocates a task block on the
  heap (result, `pthread_t`, argc, argv, then the parameters; the handle is its address), fills it from the value
  stack and calls the spawn routine of the callee, which starts a pthread with an 8 MiB stack (`pthread_create`,
  bound from libSystem like any imported function) at a thread entry of its own per callee: it saves x19-x30, gives
  the task a 1 MiB value stack below them, pushes the parameters as a caller would, calls the function and stores
  x0. A spawn target never takes register arguments. `TaskWait` checks the handle's block header (`task handle
  already waited` for a freed block, `invalid task handle in IR` otherwise; a freed block that was reused reads as a
  handle), joins the thread, reads the result and frees the block. A module with `TaskSpawn` allocates from
  per-thread allocator states (below); a module without it emits the code it did before. A fault leaves
  through the exit system call, which ends every thread. Atomics, mutexes and conditions on native are described in their own entries (Atomics, Mutexes, Conditions).
  **Heaps of native threads (TODO-5800):** each thread has an allocator state of its own (the chunk cursor and end,
  one free-list head per size class, a remote-free head and a pool link). The main thread keeps the data segment's;
  a spawned thread takes one from a pool (mmap'd pages that are never unmapped, since a block can outlive its
  thread) when it starts, records it in a pthread key and gives it back when it ends, so a later thread continues
  with the chunks and free lists of an earlier one. The routines are C in the runtime blob (`compiler/backends/native/src/runtime/PrimeRt.c`); the running thread's
  state is the value of the pthread key (`pthread_getspecific`), which the entry function creates and sets to the
  data segment's state for the main thread and every spawned thread sets to its own, so no machine code reads the
  thread pointer register. A pooled chunk is mapped aligned to its 256 KiB (twice the size is mapped and the excess unmapped)
  and starts with its owner's state, so the owner of a block is found by masking its address; `HeapFree` of a block
  of another thread's chunk marks it free and pushes it onto the owner's remote-free list with a compare-and-swap, which the
  owner takes back with one exchange and sorts into its size classes when the free list of the class it needs is
  empty, so a double free across threads is `invalid heap free address: the block is already free` as on one thread.
  Only taking a state from the pool and giving it back take the lock word. Large blocks (their own mapping) are
  unmapped by whoever frees them. Four tasks that allocate and free 2,000,000 small blocks each ran 70 times faster
  than with the one lock of TODO-5942 (0.022 s against 1.55 s), and one task takes the time it took (0.067 s).
- **Tasks on threads (`optexe`, `optcpp`):** the optimized C++ emitter runs each `TaskSpawn` on an OS thread of its
  own (`OptCppTaskRuntime` in `compiler/backends/opt_cpp/src/IrToOptCppRuntime.h`, pasted into the program only when the module has
  task opcodes, so a program without tasks is unchanged). The spawner copies the arguments into a task block,
  acquires a heap arena for the task and starts a pthread with an 8 MiB stack (the main thread's size; a secondary
  thread's default is 512 KiB on macOS, too little for 4096 calls); the thread builds its own `Rt` (call depth,
  local-address frames, the arena's heap and string heap) and calls the function. `TaskWait` sleeps until the
  task's function has returned, joins the thread, copies the result out and frees the task block. Handles, their checks and the fault messages are the VM's (a
  table of slots with generations behind one mutex). A block a task allocated stays valid after the task ends, so
  a task can return a heap or string heap address and the waiter frees it (the free is queued to the owning
  arena). Tasks run in parallel, so the order of what two live tasks print is not fixed; a line (a print with its
  newline) is written in one call and is never mixed with another task's. A fault on any thread flushes `stdout`,
  writes the VM's message and leaves with `_Exit(3)` while the other threads still run (only the first fault
  reports); a `Trap` and the entry function's return leave through `_Exit` the same way in a program with tasks.
  A wait that can never finish faults with the VM's `deadlock: every task is waiting` (exit code 3). The
  program counts the threads that run its code and the ones that wait (`OptCppWaitRuntime`, pasted into a module
  with task, mutex or condition opcodes): a thread waits in `TaskWait` for a task that still runs, in `MutexLock`
  for a lock another thread holds or in `ConditionWait` for a notify, all on one condition variable that an
  unlock, a notify and the end of a task signal. A signal clears
  the count and every waiter that still has to wait counts itself again, so the thread that makes the count reach
  the number of running threads is the last one that could have changed anything, and it faults. A thread inside
  a host call (a read, an `accept`) counts as running. There is no thread pool: each live task is one thread, and
  threads past the 64 heap arenas share the last one (`VmHeapArenas`).
- **Heap:** `HeapAlloc`/`HeapRealloc` return heap addresses `bit 63 | generation << 48 | slot * 16` (generation in bits
  48-62, slot offset in bits 0-47; zero slots allocate nothing and return 0). A live allocation never moves, so an
  address a program has seen stays valid until the program frees or reallocates that allocation; `HeapRealloc` returns
  a new allocation holding the old one's leading values and frees the old one. Freed slots are zeroed and reused by
  later allocations (best fit among free runs, adjacent runs merged, a free run at the end of the heap extended), and a
  reuse gives the slots the next generation, so an address from before the free still faults (`invalid indirect
  address`, `invalid heap free address`, `invalid heap realloc address`) instead of reaching the new object; the
  generation wraps after 32,768 reuses of the same slot. Slots never allocated before carry generation 0. A
  `HeapRealloc` that grows an allocation whose next slots are free (a free run long enough, or the end of the heap)
  grows it where it is: the values stay, and all its slots take a new generation, so the old address faults as after a
  moving realloc. The slot storage is reserved ahead (a million slots, then doubling) from zeroed memory that is
  written only where a program stores a value or a free clears one, so a growing heap is not copied and the slots of
  an allocation that are never written cost no memory. The VM, the
  debugger, the native execution tier and the IR-to-C++ and optexe runtimes share one implementation
  (`runtime/vm/include/primec/runtime/VmHeapCore.h`), so all of them produce the same addresses. The arm64 native backend uses
  machine addresses instead: a block of up to 32 KiB (header included) comes from 256 KiB chunks that every size class
  shares (exact sizes up to 128 bytes, then four classes per doubling), a freed one goes on its class's free list and
  is handed out again zeroed, and a larger block has a mapping of its own; a double free or a realloc of a freed block
  prints `invalid heap free address` / `invalid heap realloc address` and exits with code 3
  (`compiler/backends/native/src/NativeEmitterInternalsArm64Heap.h`). The x86_64 native backend maps every block on its own.
  Wasm ports `VmHeapCore`'s single-arena algorithm to hand-assembled helper functions of the module
  (`compiler/backends/wasm/src/WasmEmitterHeap.cpp`, `WasmEmitterHeapRegions.cpp`) over four regions of its linear memory (values,
  states, allocation sizes and a sorted table of free runs; their base addresses are mutable globals), so its addresses,
  reuse and fault texts equal the VM's. The regions start with room for 16,384 slots; when the slots handed out outgrow
  them the helper `ensureCapacity` takes `memory.grow` pages at the end of the memory for twice the slots, copies the
  four regions and switches the bases (the old pages stay unused), up to 134,217,728 slots; an allocation past that, or one
  the host refuses, is `VM heap allocation overflow`. A module answers `__pstext_stat` itself: statistic 8
  (`heapLiveBlocks()`) is the number of live slot allocations, kept in a mutable global that every allocation and release
  updates; statistics 0 to 7 count blocks of the string heap, which Wasm does not have yet, so they read 0 (as on the VM for
  a program that allocates no text); a number above 8 is the VM's `unknown string heap statistic: <n>` fault with exit code
  3 on the WASI profile (the helper `statFault`) and a trap on the browser profile. Byte regions are ported the same way (`WasmEmitterByteHeap.cpp`): five regions (bytes, an owner
  entry for every 8-byte granule, the byte count and generation of each region, and a sorted table of free runs) that move to the end
  of the memory when they outgrow their 16 KiB, up to 512 MiB of bytes, with the VM's byte addresses, best fit reuse and fault texts;
  the owner table replaces the VM's sorted map of live regions, so an access is two loads and a compare. The `__pstext_*`
  functions (`String`) are not there yet and are refused.
- **Host text (PSIR v30):** `IrHostValueKind::Text` is owned text at the host boundary. A `[host]` definition may name
  the stdlib `String` as a parameter or result type. A `String` argument passes its data block: the VM gives the host
  a pointer to the NUL-terminated bytes without a copy (a module-table string literal is accepted in the same
  position). A `String` result is text the host returns; the VM copies it into a fresh string-heap block and the
  call builds the `String` (length, capacity, data, owning) from it, using the VM-answered `__pstext_length` and
  `__pstext_usable`. `__pstext_argument(index)` returns the entry argument at `index` the same way, and `argumentText(index)` wraps it. The optimized C++ emitters pass a `String` argument as the NUL-terminated `const char *` of its data block and copy a `const char *` result into their own string heap, and answer the `__pstext_*` functions in the generated program; the simple C++ emitters and the native backend reject text host values until they implement the boundary.
- **String heap (TODO-5539):** the VM answers the host functions named `__pstext_*` itself, so a program needs no binding for
  them. They manage text blocks over byte regions: chunks of equal blocks in size classes (four per doubling from
  32 bytes to 64 KiB; a class's first chunk is 4 KiB or one block, each further chunk as large as the class's chunks
  together, up to 256 KiB), a byte region of its own for text over 64 KiB, an optional byte limit over the chunks and
  large blocks held (the runtime fault `string memory limit exceeded`, after free chunks were returned) and
  statistics. Of the chunks whose blocks are all free each size class keeps one, the smaller of two, and the heap
  keeps at most 1 MiB of them, returning the largest first; the rest are returned at once. `Pointer<u8>` is a valid `[host]` parameter and result type (a `u64` byte address in the slot); outside the
  runtime's own `__pstext_*` functions a `Pointer<u8>` parameter is the `bytes` host value kind (PSIR v32, see
  docs/spec/host-and-core-library.md, Byte buffers).
- **Byte regions (PSIR v28):** `HeapAllocBytes` pops a byte count and pushes the address of a zeroed region of that many
  bytes (0 for a count of 0); `LoadU8` pops an address and pushes the byte there, zero-extended; `StoreU8` pops a value
  and then an address, stores the value's low 8 bits and pushes the stored byte (as `StoreIndirect` pushes its value);
  `ZextU8` pushes the low 8 bits of a slot zero-extended, the wrap step after `u8` arithmetic as `SextI32` is for
  `i32`. A byte address is `bit 63 | generation << 48 | bit 47 | byte offset`: the offset counts bytes into one byte
  arena, so `address + i` names byte `i`, and bit 47 puts the offset far beyond any slot index, which is why a slot
  access to a byte address (`slot access to a byte region`) and a byte access to a slot, frame or unknown address
  (`byte access to a slot region`, `invalid byte address`) fault instead of reading the wrong memory. A region is
  checked on every access (inside a live region, same generation) without writing anything: a table holds one state
  per 64 bytes, the generation of the one live region whose bytes lie there and the range they fill, so an access
  costs one load and compare, and only bytes that share 64 bytes with another region ask the map of live regions.
  Regions are reused best fit and merged like slot runs, and a reuse takes a new generation, so an address from before
  a free faults. `HeapFree` accepts both kinds;
  `HeapRealloc` of a byte region counts bytes and copies the leading bytes, while a realloc of address 0 still
  allocates slots (a byte container starts with `HeapAllocBytes`). Byte memory and `ZextU8` run on both kernels (the flat loop
  since TODO-5793); the native JIT and the native, wasm and GLSL
  backends do not support them yet (the validator says so). The C++ emitters run them: `optcpp` and `optexe` always, and
  `cpp` and `exe` for a module that uses them (the optimized emitter writes it). The optimized emitters their generated runtime pastes `VmHeapCore` (`VmHeapCoreSource`) and the string heap
  (`VmTextHeapSource`, from `VmTextHeapBody.inc`), so byte addresses, faults and `stringMemory()` figures match the
  VM. `VmHeapCore` holds both arenas, so the debugger and the C++ runtimes that paste it share the same addresses.
- **Foreign (borrowed) byte regions (TODO-7952):** memory some other owner holds (a C++ object's string, a mapped
  file) can be registered in the byte heap and read, or written unless it is read-only, through a `Pointer<u8>`, a
  `StringView` or a `ReadSlice<u8>` like a managed region. The owner registers `length` bytes at a machine address
  (`VmHeapCore::registerForeign(base, length, readOnly, address, error)`, at most 2^32 - 1 bytes, 512 live at once) and
  releases them when its handle dies (`releaseForeign(address, error)`); the heap never frees or copies the memory. The
  address is a byte address of the reserved arena 63 (no thread arena uses it): `bit 63 | generation << 48 | bit 47 |
  63 << 41 | region number << 32 | byte offset`, so `address + i` names byte `i`; a released region's number is reused
  with a new generation. Every byte load, store and text routine resolves it: on the VM and `optexe` the managed
  granule check misses and the miss path asks the foreign table (a managed access costs nothing more; stores use
  `byteAtStoreHit` and writable spans `byteSpan(address, count, true)` so a read-only region refuses them); the arm64
  native backend sends an address with bit 63 set through the runtime blob's `rt_foreign_resolve` (a module that uses
  foreign regions only; its register-allocated form is off for functions with byte accesses). An access past the end, after
  the release or a store into a read-only region stops the program by name on all three backends: `access past the end
  of a foreign byte region: N bytes at offset O of L`, `foreign byte region was released`, `store to a read-only foreign
  byte region`. `__pstext_length`, `_capacity`, `_usable` and a free of a foreign address are not text blocks and fault
  or answer 0 as for any non-block. The runtimes answer two test-only host functions that need no C++ owner:
  `__pstext_foreign_test_region(length, readOnly)` registers a region of `length` bytes the runtime allocates (byte `i`
  is `'a' + i % 26`) and `__pstext_foreign_test_release(address)` ends it; no stdlib module declares them, and the
  `abi="cpp"` surface does not change. Wasm, GLSL and x86_64 native do not answer them. The `abi="cpp"` result bridge
  uses two more host functions, declared by `/std/ffi`: `__pstext_foreign_view(owner, base, length)` registers a read-only
  region over `length` bytes (at most 2^31 - 1) at the machine address `base` that the C++ object at address `owner`
  holds, and answers one region for the same view of the same owner (`registerForeignView`, `rt_foreign_view`);
  `__pstext_foreign_release(owner)` ends every region of the object (`releaseForeignOwner`, `rt_foreign_release`), which the
  Destroy of the class handle calls (docs/spec/transforms.md, C++ classes).
- **Native execution tier:** on Linux x86_64, `primevm` at `-O2` (its default) runs a module as native code in its own
  process (`compiler/backends/native/include/primec/backend/NativeJit.h`) with the VM's observable behavior. Integer, f64 and f32
  arithmetic (f32 results zero-extended as in the VM), comparisons, branches, calls, returns, prints of numbers and module strings, argc, string bytes and lengths, and
  indirect loads and stores are machine code; addresses keep the VM's values (frame addresses are byte offsets into the
  current frame, heap addresses are tagged slot offsets) and are translated on access. Heap allocation, freeing and
  reallocation, files, prints of argv and dynamic strings, dynamic string bytes and the float-to-i32/u64 and u64-to-f32
  conversions call into the runtime (`runtime/vm/src/VmNativeJitHost.cpp`), which runs them with the VM's own
  handlers; the heap the runtime keeps uses the VM's addresses and the code reads and writes it directly. The VM's
  runtime faults (division by zero, string index out of bounds, invalid string index, unaligned or invalid indirect
  address, heap misuse, I/O handler errors, more than 4096 frames, a missing return) are reported with the VM's
  messages and exit code 3, and a `Trap` ends the run with its code as the VM's does; `INT64_MIN / -1` wraps as in the VM. Modules importing host functions are interpreted.
  `PRIMEVM_JIT=0` (or `PRIMEVM_KERNEL=step`, `-O0`/`-O1`, any debug mode) keeps the interpreter, and `--opt-report`
  prints `execution_tier=native` or `execution_tier=interpreter reason=...`.
- **Float comparisons:** `CmpEq/Ne/Lt/Le/Gt/GeF32/F64` follow IEEE 754: when either operand is NaN, every comparison is
  false except `CmpNe`, which is true. The VM, native (x86_64 and arm64), Wasm and C++ backends all agree; the
  `nan_comparisons` program-matrix case checks it.
- **Execution kernels:** plain runs (`primevm`, `--emit=vm`, embedded scripts) use a flat loop when every function
  passes the shared CFG analysis (consistent stack depths, valid jump targets, balanced returns, an entry without
  parameters): it keeps the instruction pointer, operand-stack pointer and locals pointer in registers, fuses common
  sequences inside a basic block into single instructions (including three-address forms that store a result straight
  into a local), and turns chains of three or more `local == constant` tests into one table lookup. A module with tasks runs under the task scheduler with each task's call stack (operand stack, locals arena, frames) on the
  flat loop: the loop runs a task until it ends or reaches a task, atomic, mutex or condition opcode, where it hands the
  call stack back with the instruction pointer at that opcode; the scheduler runs the opcode (the schedule is the one
  of the step kernel, so a seeded run prints what it printed) and resumes a task. The task opcodes are accepted only in
  that mode; a run that stops the flat loop (`PRIMEVM_KERNEL=step`, a cancel flag, a module the analysis rejects) runs
  every task on the step kernel. Measured on arm64 (instructions retired, 200000 `String`s of 77 bytes built and dropped
  in one function): in a spawned task 87.8e9 on the step kernel, 8.22e9 on the flat loop, against 8.16e9 for the same
  loop in a program without tasks (the compile step is about 2.0e9 of each). Debug sessions and any module the analysis
  rejects use
  the checked step kernel; a `Trap` ends the flat loop with its code as it ends the step kernel. Both produce the same results, output and fault messages; `PRIMEVM_KERNEL=step` forces the step
  kernel for comparison (see `docs/architecture/OptimizingBackendsPlan.md`, Phase 4).
- **Module layout:** `IrModule` bundles functions, string table, and struct layouts; lowering emits entry instructions
  plus reachable non-entry callable function bodies so function names/metadata and executable IR survive serialization.
  VM/native execution starts from `entryIndex`; recursive source functions lower to callable IR and run on every
  backend (the program matrix has a recursive `fib` case).
- **Strings & IO:** string values are indices into the module string table; `PrintString`/`LoadStringByte` read from it.
  File operations use OS descriptors stored as `i64` values and must be explicitly closed or they close on scope end via
  lowering.
- **No run-time string indices (PSIR v31):** a string value is only an index into the module string table, resolved
  by `resolveVmString(module, index)` (`runtime/vm/include/primec/runtime/VmStringLookup.h`), which faults with `invalid string
  index in IR` for anything else. The earlier VM-owned dynamic strings (bit-63 indices into a per-run `VmStringHeap`,
  created by host calls that returned `string` and by embed string arguments) are gone: run-time text is the stdlib
  `String`, a block of the string heap below, and crosses the host boundary as `Text`. A host function that returns
  `string` is refused when the bindings are verified and when the call runs, `[host return<string>]` is a compile
  error, and `LoadStringByteDynamic` keeps its meaning for module-table strings only (the string index comes from the
  stack instead of the instruction, for example a `string` parameter or an entry-independent computed index).
- **Memory/GC:** there is no GC in the VM today. Arrays are inline locals with
  count metadata plus contiguous element slots. VM/native vector locals use a
  heap-backed `count/capacity/data_ptr` record; push/reserve growth reallocates
  that backing storage and preserves existing elements up to the current
  `1024` local dynamic-capacity limit. No
  reference counting is performed.
- **Errors:** guard rails emit errors by printing to stderr and returning error codes (e.g., bounds checks), while VM
  runtime faults (stack underflow, invalid addresses) surface as `VM error:` with exit code 3. Inside a function that
  lowering calls rather than inlines, a guard rail ends with `Trap 3` instead of a return, which ends the program with
  exit code 3 from that frame; `panic` traps the same way. `Trap` (PSIR v33) runs on the VM, serialized bytecode,
  the C++ emitters (`cpp`/`exe` and `optcpp`/`optexe`: `exit` after flushing the output), `--emit=native` (the exit
  syscall: `exit` on macOS arm64, `exit_group` on Linux x86_64; output is already written) and the Linux x86_64 JIT
  (which hands the code back to `primevm` as the program's result) and Wasm (see Runtime errors on Wasm and GLSL in
  [integration-and-tooling.md](integration-and-tooling.md)). GLSL never receives it. **Runtime faults on every backend:**
  integer division by zero (`i32`, `i64`, `u64`) is the runtime fault `division by zero in IR`: the VM, the C++
  emitters (`cpp`/`exe` and `optcpp`/`optexe`), the Linux x86_64 JIT and Wasm under the WASI profile (a checking helper
  function before the wasm division; the browser profile keeps the trap) write `VM error: division by zero in IR` to
  stderr and exit with code 3, keeping the output printed before it. The simple C++ emitter exits 3 for all its
  runtime faults (stack underflow, invalid or unaligned address, invalid string index, string index out of bounds,
  heap misuse, host function misuse), after flushing the buffered output, with the VM's message. `INT64_MIN / -1` and
  `INT32_MIN / -1` wrap on the VM and the C++ emitters. Float division never faults (an infinity or NaN). Native arm64 division by zero is the same fault (an inline zero check before `sdiv`/`udiv`); native x86_64 is
  still a hardware result (SIGFPE; TODO-6051). **Recursion limits (backend
  specific, measured on macOS arm64 with the default 8 MiB stack, a recursive `i32` function):** the VM, the flat
  loop and `optexe` allow 4096 frames and past that fault with `VM error: VM call stack overflow` and exit code 3
  (`depth(4096)` of the measured function already faults); the Linux x86_64 JIT does the same.
  `--emit=native` and `--emit=exe` keep the frames on the process stack and have no depth check: native ran 8000 and
  failed at 20000, `exe` ran 20000 and failed at 50000, both ending with SIGSEGV (exit status 139) and, for `exe`,
  without the buffered output. A program needing more than 4096 levels is therefore portable to neither the VM nor
  `optexe`. `--emit=wasm` lowers a recursive call to a native Wasm `call`, so the limit is the host's stack, not
  the compiler's: the same function (an `i32` parameter, `plus(depth(n - 1i32), 1i32)`) returned the right value at
  depth 15000 and failed at 20000 under Node 24 (V8, default stack of about 1 MB), where the host raises
  `RangeError: Maximum call stack size exceeded` (a trap; there is no `VM error:` line and no exit code 3 of the
  module itself) and the limit differs per runtime, per frame size and per stack setting (`--stack-size`, the
  embedder). `--emit=glsl` has no recursion at all: a recursive function is refused at compile time
  (`GLSL-IR validation error: ... glsl target does not support recursive function calls`, exit code 2). The Linux
  x86_64 depths of `--emit=native` and `--emit=exe` are not measured (no Linux machine was available: TODO-6142);
  the process stack there is the `ulimit -s` of the shell, 8 MiB by default as on macOS, and frame sizes differ.
- **Deployment target:** the VM serves as the sandboxed runtime for user-supplied scripts (e.g., on iOS) where native
  code generation is unavailable. Effect masks and capabilities enforce per-platform restrictions.

- Real calls: the VM, the optimizing C++ emitters (`optcpp`, `optexe`) and the arm64 native backend lower a definition
  once as a function and call it from every call site when its body is more than a tiny leaf (more than two statements
  or more than 12 expression nodes; a tiny leaf stays inline unless it is recursive) and its shape allows it (below).
  The first call site that meets such a definition reserves it, so every definition the program reaches is decided,
  not only those with two static call sites. Arguments pass by the address ABI: the call site binds the parameters
  exactly as an inlined call would, in its own frame, and passes each parameter local's value - a scalar, or the
  address of a struct, of a `mut` place or of a referenced value; the receiver passes as its address, `mut` or not. A
  local address names the same slot in every frame (Frames & stack), so writes through these addresses reach the
  caller. A temporary argument is destroyed after the call, where an inlined call destroys it at the end of the callee's
  body. A struct or sum result (any struct but a collection record, with or without lifecycle helpers, and a sum: `Result`, `Maybe` or a user `[sum]`; a spawned call also returns a builtin `map`) is returned
  through a block of the caller's frame whose address is the last argument: the callee's `return` moves or copies the
  value there (as it would into the inlined call's result) and returns the address. A sum is built in the callee's frame
  (or, with `Result` and `Maybe`, constructed there) and moves into the block slot for slot, so the payload's owner is the
  caller from then on; a sum result nobody binds is not destroyed, as for an inlined call. A called function therefore never
  returns an address of its own frame, which is gone once it returns: what it returns came in as a parameter. IR
  validation rejects a function that a `Call` reaches and that returns an address derived from its own
  `AddressOfLocal`. A `Reference<T>` result of a program's own function is one slot, the address of its referent, which
  the callee returns as it returns a scalar and the caller reads as it reads the result of an inlined call (the place
  itself where the reference is kept, its value where the result is read as a value); semantic validation already
  limits the referent to a place reached through a parameter or the receiver, so the address never names the callee's
  frame. The functions of a library, a spawned call and a `function_address` target keep refusing it. Measured on
  apps/hsk1_tutor under `--emit=optcpp`: the 59 calls of `Sessions.openAt` had added 445,745 IR instructions
  inline and add 708 as calls; the C++ went from 70.5 MB (2.96 million lines) to 57.2 MB (2.36 million lines).
  A definition that stays inline at every call site has no function in the module: the module holds
  the entry and the bodies of real calls only. A scalar or struct parameter taken by
  `copy` or `move` is bound (copied or moved) by the call site too, but belongs to the callee: a scalar arrives as the
  value of the call site's copy (a `copy mut` scalar is the body's own slot, not an address), a struct as the copy's
  address, and the body holds the drop flag and destroys the struct on every exit unless it moves it on, as the
  inlined body does. A builtin `vector<T>` parameter (`mut`, read only, or `Reference<vector<T>>`; element a scalar, a `String`, a struct or
  a vector) passes the address of the vector's record, which sits in the caller's frame: the callee reads and writes that
  record, so a push past capacity in the callee (it reallocates the buffer and updates the record) is seen by the caller,
  and assigning to a `mut` vector parameter replaces the caller's record in place. No copy is made for a borrowed vector and the caller stays the
  owner; a temporary vector argument of a read-only parameter is freed by the call site after the call. The callee's parameter local takes its
  element layout (`LocalInfo::vectorStructElementSlotCount`) and, for `mut`, the element lifecycle path
  (`vectorElementLifecyclePath`) from the parameter type (`registerRealCallOwnedParameters`). A `copy` parameter gets a copy
  the call site makes in its frame (a place; a fresh vector or `move(x)` is handed over as it is) and a `move` parameter
  the vector handed over; the call site binds it and registers no drop, and the body owns it like a struct `copy`
  parameter: a drop flag and a drop entry (`registerRealCallOwnedParameters`), so it is freed once, on every exit
  unless the body moves it on (a spawned call passes it owned the same way).
  Shapes that stay inline for a direct call (a spawned call takes owned sums and builtin maps, above):
  `copy` and `move` parameters of sums, args-pack, collection,
  `File` and template-typed parameters;
  definitions with `require`, `try`/`?` and no `on_error` handler, or a generated tail value; `/std/collections/`
  definitions and methods of their records; lifecycle helpers on the scalar ABI; and the `call` of a closure with a `[ref]` capture
  (docs/spec/value-lifecycle.md, Borrowing). A definition with an `on_error` handler is a real call: its `?` runs the
  handler in the callee's own frame, destroys the locals of the body and returns the error code, as the expanded body
  does, when its result is a scalar or void; when it returns a stdlib `Result` the error goes into the caller's block
  like any `return` of a struct (the scalar ABI of the other targets keeps every such definition inline). A packed `Result<E>` or `Result<T, E>` result with a
  scalar or `File` value (a program that does not import `/std/result`) is one slot, the value or the error code in
  the high half: the body's `return` packs it as an expanded body does and the caller reads its status, `why()` and
  `?` as it reads an inlined result. A value that is a struct of several slots is the address of its payload block (the error code in the high half, as the readers tell them apart by the low 32 bits): a real call writes the block into the caller's block, the last argument, as it does a struct result, and returns its address. A `Buffer` (an array of the producer's frame), a collection or a `string` value stays inline (`unsupported-result` in the report). The rule for `Result<Buffer<T>, E>` is that it stays inline: the array of a `Buffer` payload is a run-time sized block of the producer's frame (count and elements), not the two-slot struct layout of `Buffer`, so a real call has no fixed block to copy into the caller's; the alternatives (a caller block of a fixed capacity that the callee faults above, or an array returned through the heap) wait for a program that shows the cost of the inline expansion. A `string` parameter is a real call only
  on the VM and the optimizing C++
  emitters, which read a module string by a computed index, and only when the body uses it as `count()` or as the
  argument of `__pstext_literal` (`String.append`): the call passes the string's module-table index and the body reads
  a runtime string, where any other use (indexing expands to a branch per table string) stays inline.
  A `string` result of a program's own function (one slot, a module-table index) is a real call on the same two
  targets when every call site of the function, in the definitions the program reaches, uses the result only as a
  runtime index: an argument of `print`, `print_line`, `print_error` or `print_line_error`, the operand of `count()`,
  the path of a file open, or an argument that a real call's `string` parameter reads that way. The rule is judged
  per function from its call sites (a call whose resolved path is the function, and any call whose name ends in its
  leaf, which covers the `why` that `Result.why` calls); a binding, a return, a comparison or an index of the result
  keeps the function inline, where a result that is a static string indexes on every target. Indexing a string a call
  returned needs the dynamic string-byte operation, which only the VM has (`LoadStringByteDynamic`); the long-term fix
  is that operation on `optexe` and native, which makes the call-site check unnecessary. A function reserved this way
  still needs two or more call sites. The functions of a library take a `string` result whatever the call sites.
  The shape rules read the result type the signature declares: a definition whose result type is left out and
  inferred from its `return` as a struct, a `String` or a collection is expanded at every call site (a scalar or
  `string` result inferred that way is still a real call), and a public function of a library with such a result is
  refused (`inferred-result`); declare the type to make it a real call.
  `String.append` costs the same as inlined: its length check and `growFor`'s capacity check are inlined into the callers
  and the C++ emitters call the bulk move (`__pstext_move`) directly instead of through the by-name host dispatch.
  Wasm (both profiles) takes the address ABI too, since its frames have addresses (`AddressOfLocal`, `LoadIndirect`
  and `StoreIndirect` on the shadow stack), so a recursive definition with a `vector`, struct or `Reference` parameter is a
  real call there. The simple C++ emitters (`cpp`, `exe`) take it too: their locals live in one array, a frame after the
  frame of the caller, so a local address (slot index times 8) names the same slot in every frame, and the generated
  `PsLocals` of a call reserves and zeroes its frame and gives it back at return. The other targets (x86_64 native and
  the Linux JIT) keep the scalar ABI: a definition with scalar parameters and result and two or more call sites (or
  a recursive one) is a real call, a read-only method passing its receiver as slots rebuilt in the callee's frame. On
  the scalar targets that run `Trap` (x86_64 native) a `never` result counts as void, so `panic` is one
  function there too instead of a copy of its body at every call site.
  `primec --emit=vm --dump-stage inline-report prog.prime` prints what these rules decided for one program: a
  header `inline_report_v1 definitions=<n>` and one line per definition a call site reached, most instructions added
  first (then by path): `added=<n> with_callees=<n> call_sites=<n> <path>: real call`, or `<path>: <code>: <text>` for
  a definition that is expanded at every call site. `added` is what the call sites emit for the definition itself (the
  argument binding and the call of a real call, the whole body of an expansion) without the definitions expanded
  inside it; `with_callees` includes those. The code is stable and hyphenated: `scalar-only-parameter` (the scalar
  ABI's parameter rule), `sum-parameter`, `owned-sum-parameter`, `argument-pack`, `untyped-parameter`,
  `vector-parameter`, `templated-reference-parameter`, `string-parameter`, `parameter-type`, then one per body or
  result shape (`host-definition`, `foreign-declaration`, `struct-definition`, `sum-definition`, `compute-definition`,
  `on-error-handler` (the scalar ABI), `require-contract`, `collections-helper`, `lifecycle-helper`, `receiver-struct`, `closure-reference-capture`,
  `collection-result`, `vector-result-not-owned`, `unsupported-result`, `inferred-result` (a result type left
  out of the signature and inferred as a struct or a collection), `uses-try`, `generated-tail-value`), and three
  that are not a shape rule: `tiny-leaf` (cheaper inline), `entry-point`, and `not-reserved` (a shape the check takes
  that the target did not reserve; the scalar ABI has rules of its own that the report names only for its parameters, `host`, `struct`, `sum`, `compute` and `on_error` shapes). The report
  follows `--emit`: without it, and in `primevm`, the listing is lowered for the backend-neutral scalar ABI, where
  every struct, `mut` and collection parameter keeps a definition inline. The text of each code is
  `realCallBlocker` (`compiler/ir/lowerer/core/IrLowererRecursionAnalysis.cpp`); the counts come from the lowerer's call sites
  (`InlineExpansionCounter`). The report changes no decision.
  Measured for the web examples under `--emit=optcpp` in docs/architecture/OptimizingBackendsPlan.md (section 9, Real calls for web
  apps): `apps/todo_web` went from 12.7 MB of C++ to under 1.4 MB.
- Shared exit paths: a body (the entry or a real call's function) that holds two or more `return` statements (counted
  syntactically, nested blocks included) shares the destruction of its owning locals between them. A `return` whose
  live scope entries include a drop entry (an owning struct, sum or builtin vector local) stores its value in a local
  of the body (one per return opcode), jumps to a cleanup chain and does not expand the destruction itself. The chains
  are emitted once, after the body (`SharedReturnExits`, `compiler/ir/lowerer/flow/IrLowererSharedReturnExits.h`): the
  chain of one exit is its live entries last declared first, so an exit shares the chain of every exit whose live
  entries are a prefix of its own, and each chain node is the destruction of one entry (the same drop-flag check, flag
  clear and destroy helpers that a scope's own exit emits) followed by its parent, ending in the load of the stored value
  and the return. The drop flags still decide at run time what each node destroys, so every exit destroys exactly the
  locals live at it, in the same order, once. A body with one `return`, an exit with no drop entry live (nothing but
  file handles, or nothing), the exits of an inlined callee (they already jump to the call's exit), `break` and
  `continue`, and the `?` exit keep the inline cleanup, so their IR is unchanged. Measured on the one-body form of
  `tests/fixtures/build/build_graph_one_body.prime` (a `Graph` and seven checks in one `run_checks`): 51,665 lines of
  `--emit=optcpp` C++ for `run_checks` became 10,967, with the same output and heap statistics on the VM and optexe.
  A drop flag is only set where its local is declared, so a scope entry must be live (on the scope stack) only on
  the paths that ran the declaration: each arm of a `pick` statement and of a `pick` expression is a scope of its own (its owning locals are
  destroyed where the arm ends; in the expression form, after the arm's value is computed or copied into the
  result and the local the arm ends with has been taken over), because arm locals left in the enclosing scope were read at the exits of the arms
  after it, an uninitialized flag on the native backend, which does not zero its frames.
- Struct copies: a struct of fewer than 16 slots is copied by one load/store sequence per slot. A struct of 16 slots
  or more (a `Request` is about 23) is copied by a loop over chunks of 8 slots through advancing copies of the two
  addresses, then the remaining slots in line (`emitStructCopyFromPtrs`, `StructCopyLoopMinSlots` and
  `StructCopyLoopUnrollSlots` in `compiler/ir/lowerer/flow/IrLowererFlowHelpers.h`); the loop takes three
  temporary locals per copy site. Every backend sees ordinary `Jump`/`JumpIfZero` IR.

## Portable 128-bit SIMD

PSIR v49 adds fixed-width 128-bit portable SIMD (`compiler/ir/include/primec/ir/IrSimd.h` and
`compiler/ir/include/primec/ir/IrSimdSemantics.h`). Values use the `alignas(16) Simd128` carrier: two little-endian
64-bit halves (`lo`, `hi`) where lane 0 begins at byte 0 of `lo`. The four lane types occupy bits `9..12` of
`SsaTypeMask` (`SsaType` values `F32x4 = 9`, `I32x4 = 10`, `I16x8 = 11`, `U8x16 = 12`). A v33 to v48 module loads
unchanged (it cannot hold the opcodes) and writers always emit v49.

### Parameterized opcodes and immediate layout

All 11 opcodes pack their metadata into the instruction's `uint64_t imm`:

| Opcode | Packed `imm` bit layout |
| --- | --- |
| `SimdSplat`, `SimdSelect` | `[1:0]` `SimdLaneType`, `[63:2]` `0` |
| `SimdExtractLane`, `SimdReplaceLane` | `[1:0]` `SimdLaneType`, `[5:2]` lane index (`0..laneCount-1`), `[63:6]` `0` |
| `SimdLoad`, `SimdStore` | `[1:0]` `SimdLaneType`, `[5:2]` `alignExp` (`0..4` -> 1, 2, 4, 8, 16 bytes), `[7:6]` reserved `0`, `[63:8]` `0` |
| `SimdUnary`, `SimdBinary`, `SimdTernary`, `SimdCmp` | `[1:0]` `SimdLaneType`, `[9:2]` sub-op, `[15:10]` reserved `0`, `[63:16]` `0` |
| `SimdShuffle` | 16 nibbles (4 bits per destination byte `0..15`), each selecting source byte `0..15` from the single input vector |

Sub-opcodes are `SimdUnaryOp` (`Neg`, `Abs`, `Sqrt`, `Floor`, `Ceil`, `Trunc`, `Nearest`, `Not`, `SatNeg`, `SatAbs`),
`SimdBinaryOp` (`Add`, `Sub`, `Mul`, `Div`, `Min`, `Max`, `SatAdd`, `SatSub`, `And`, `Or`, `Xor`, `AndNot`, `Shl`,
`ShrS`, `ShrU`), `SimdTernaryOp` (`Fma`, `Fnma`), and `SimdCmpOp` (`Eq`, `Ne`, `Lt`, `Le`, `Gt`, `Ge`). Float-only
sub-ops require `F32x4`; signed-only sub-ops (`SatNeg`, `SatAbs`, `ShrS`) require `I32x4` or `I16x8`; `SatAdd`,
`SatSub`, `Shl`, and `ShrU` accept any integer lane type.

### Deterministic lane semantics

- **NaN canonicalization:** every `f32x4` operation that produces a NaN yields the quiet canonical NaN bit pattern
  `0x7FC00000u` (`SimdCanonicalF32NaNBits`).
- **Min / Max:** float `Min` and `Max` return canonical NaN if either operand is NaN and preserve signed zero
  (`min(-0.0, +0.0) == -0.0`, `max(-0.0, +0.0) == +0.0`).
- **Rounding and FMA:** `Nearest` rounds to nearest with ties to even; `Fma` computes `+(a * b) + c` and `Fnma`
  computes `-(a * b) + c`, each rounded once via `std::fma` and canonicalized.
- **Integer arithmetic and shifts:** `Neg`, `Abs`, `Add`, `Sub`, and `Mul` wrap modulo lane width; `SatNeg`/`SatAbs`
  clamp `INT_MIN` to `INT_MAX`; `SatAdd`/`SatSub` saturate signed for `i32`/`i16` and unsigned (`[0, 255]`) for `u8`.
  Per-lane shift counts for `Shl`, `ShrS`, and `ShrU` are masked to `laneBitWidth - 1`.
- **Comparisons, shuffle, and select:** `SimdCmp` produces all-1s (`0xFFFFFFFF`, `0xFFFF`, `0xFF`) or all-0s lane
  masks. `SimdShuffle` permutes bytes within a single `Simd128` using 16 4-bit indices. `SimdSelect(a, b, mask)` is
  bitwise `(a & mask) | (b & ~mask)`.
- **Memory access faults (`checkSimdMemoryAccess`):** `SimdLoad` and `SimdStore` check in order: `NullPointer`
  (`address == 0`), `Misaligned` (`(address & ((1 << alignExp) - 1)) != 0` with `alignExp` in `0..4`), and
  `OutOfBounds` (range `[address, address + 16)` not contained within the region). Because `HeapAllocBytes` guarantees
  8-byte alignment rather than 16-byte alignment, stdlib buffer helpers and auto-vectorization emit `alignExp = 3`.

### Opt-in `simd-vectorize` SSA pass

The `simd-vectorize` SSA pass (`compiler/ir/src/optimizer/ssa/SsaPassSimdVectorize.cpp`) runs only at `-O3` on
`IrValidationTarget::Native` (`-O2` Wasm is unchanged):

- **Pattern A (straight-line 4-lane SLP):** packs four independent scalar ops in a basic block into 128-bit SIMD ops;
  on `Native`, edits are applied on a tentative copy and committed only if every remaining instruction and terminator
  is supported by `NativeEmitterArm64Simd`.
- **Pattern B (unit-stride inner-loop vectorization):** vectorizes clean single-induction-variable (`iv` starting at 0,
  step `+1`, no reductions) loops with 1 `StoreWidth` and 1-2 `LoadWidth` accesses into 4-element SIMD iterations with
  a scalar epilogue, using `alignExp = 3` for `HeapAllocBytes` buffers. Trapping or side-effecting ops inside the loop
  body, multiple loop-carried parameters, non-zero starts, or unsupported shapes bail out safely.
