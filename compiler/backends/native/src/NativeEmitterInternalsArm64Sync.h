#pragma once

// Locks and conditions on arm64 native (MutexLock, MutexUnlock, ConditionWait, ConditionNotify), with the
// semantics, the sleeping rules and the fault messages of `optexe` (OptCppMutexRuntime, OptCppConditionRuntime and
// OptCppWaitRuntime in compiler/backends/opt_cpp/src/IrToOptCppRuntime.h). A module that has one of the opcodes is
// `synchronized`: its entry function initializes the program's wait state, and the routines are C in the runtime
// blob (compiler/backends/native/src/runtime/PrimeRtSync.c, where the lock and wait protocol is described), embedded
// once after the functions. The wait state (SyncState) is in the data segment after the allocator state.

// The entry function's first instructions in a synchronized module: the gate and the condition variable initialized
// by the C library, and the main thread as the one thread that runs (rt_sync_init).
inline void Arm64Emitter::emitSyncInit() {
  syncInitCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
}

inline void Arm64Emitter::emitMutexLock() {
  flushValueStackCache();
  emitPopReg(0);
  mutexLockCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
}

inline void Arm64Emitter::emitMutexUnlock() {
  flushValueStackCache();
  emitPopReg(0);
  mutexUnlockCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
}

// The lock on top, the condition below it.
inline void Arm64Emitter::emitConditionWait() {
  flushValueStackCache();
  emitPopReg(0);
  emitPopReg(1);
  conditionWaitCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
}

inline void Arm64Emitter::emitConditionNotify() {
  flushValueStackCache();
  emitPopReg(0);
  conditionNotifyCalls_.push_back(currentWordIndex());
  emit(encodeBl(0));
}

// The routines of the wait state, embedded once after the functions; the BL sites of the opcodes and of the task
// routines go to their entry points.
inline void Arm64Emitter::emitSyncRuntime() {
  using native_runtime::SyncEntry;
  if (!sync_) {
    return;
  }
  embedRuntimeBlob(native_runtime::SyncVariant, syncEntries_);
  const auto patchCalls = [&](const std::vector<size_t> &sites, SyncEntry which) {
    for (const size_t site : sites) {
      patchWord(site,
                encodeBl(static_cast<int32_t>(syncEntry(which)) - static_cast<int32_t>(site)));
    }
  };
  patchCalls(syncInitCalls_, SyncEntry::SyncInit);
  patchCalls(mutexLockCalls_, SyncEntry::MutexLock);
  patchCalls(mutexUnlockCalls_, SyncEntry::MutexUnlock);
  patchCalls(conditionWaitCalls_, SyncEntry::ConditionWait);
  patchCalls(conditionNotifyCalls_, SyncEntry::ConditionNotify);
}

inline bool Arm64Emitter::emitConcurrencyOpcode(IrOpcode op,
                                                uint64_t imm,
                                                uint32_t spawnedParameters,
                                                std::string &error) {
  switch (op) {
  case IrOpcode::MutexLock:
    emitMutexLock();
    return true;
  case IrOpcode::MutexUnlock:
    emitMutexUnlock();
    return true;
  case IrOpcode::ConditionWait:
    emitConditionWait();
    return true;
  case IrOpcode::ConditionNotify:
    emitConditionNotify();
    return true;
  case IrOpcode::TaskWait:
    emitTaskWait();
    return true;
  case IrOpcode::TaskSpawn:
    return emitTaskSpawn(spawnedParameters, static_cast<size_t>(imm), error);
  default:
    emitAtomic(op, imm);
    return true;
  }
}
