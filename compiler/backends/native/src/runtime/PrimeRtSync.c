/* The native runtime: the locks and conditions of an arm64 executable the emitter writes (`--emit=native`), as C with a
   C ABI, compiled by scripts/codegen/generate_native_runtime_blob.py like PrimeRt.c, with the semantics, the sleeping
   rules and the fault messages of `optexe` (OptCppMutexRuntime, OptCppConditionRuntime and OptCppWaitRuntime in
   compiler/backends/opt_cpp/src/IrToOptCppRuntime.h).

   A lock is its heap slot: 0 while free, the holder's token otherwise. Taking a free lock and freeing one nobody
   sleeps for is one atomic operation. A thread that finds the lock held, or waits for a condition or for a task that
   still runs, sleeps on one program-wide pthread condition variable behind one pthread mutex (the gate), both in the
   data segment (rt_sync_init has the C library initialize them). `live` counts the threads that run program code,
   `blocked` the ones that found what they wait for unchanged since the last signal, `round` the signals. A signal (an
   unlock with sleepers, a notify with sleepers, the end of a task, a condition wait freeing its lock) clears `blocked`
   and wakes everyone, who count themselves again if they still have to wait; when the last running thread joins the
   blocked ones nothing can change any more and it faults with the VM's `deadlock: every task is waiting`. */

#include "PrimeRtState.h"

IMPORT int pthread_mutex_init(void *mutex, const void *attributes);
IMPORT int pthread_mutex_lock(void *mutex);
IMPORT int pthread_mutex_unlock(void *mutex);
IMPORT int pthread_cond_init(void *condition, const void *attributes);
IMPORT int pthread_cond_wait(void *condition, void *mutex);
IMPORT int pthread_cond_broadcast(void *condition);

#define FAULT(text)                                                                                          \
  do {                                                                                                       \
    static const char message[] = text;                                                                      \
    fault(message, sizeof message - 1);                                                                      \
  } while (0)

/* The caller's token: the thread pointer without its low bits, which every thread has and no two share. */
static u64 holderToken(void) {
  u64 thread;
  __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(thread));
  return thread & ~7ull;
}

static void gateLock(void) { pthread_mutex_lock(rt_state.sync.gate); }
static void gateUnlock(void) { pthread_mutex_unlock(rt_state.sync.gate); }

/* The gate is held; every sleeper looks again. */
static void signalAll(void) {
  rt_state.sync.round += 1;
  rt_state.sync.blocked = 0;
  pthread_cond_broadcast(rt_state.sync.changed);
}

/* The gate is held. `counted` is the round this thread was counted in (0 before its first sleep). */
static void sleepOnGate(u64 *counted) {
  if (*counted != rt_state.sync.round) {
    *counted = rt_state.sync.round;
    rt_state.sync.blocked += 1;
    if (rt_state.sync.blocked == rt_state.sync.live) {
      FAULT("deadlock: every task is waiting\n");
    }
  }
  pthread_cond_wait(rt_state.sync.changed, rt_state.sync.gate);
}

static void wakeSleepers(void) {
  gateLock();
  signalAll();
  gateUnlock();
}

/* The first thing the entry function of a module with locks does: the gate and the condition variable, and the main
   thread as the one thread that runs. Round 0 means a sleeper has not counted itself yet. */
EXPORT void rt_sync_init(void) {
  pthread_mutex_init(rt_state.sync.gate, 0);
  pthread_cond_init(rt_state.sync.changed, 0);
  rt_state.sync.live = 1;
  rt_state.sync.round = 1;
}

/* A thread starts to run program code (called by the spawner, one of the live threads, so a waiter that counts before
   this add cannot see everyone blocked). */
EXPORT void rt_task_spawned(void) { __atomic_fetch_add(&rt_state.sync.live, 1, __ATOMIC_SEQ_CST); }

/* The thread's function has returned: with the gate held the task is done, one thread fewer runs, everyone who
   sleeps looks again. */
EXPORT void rt_task_finished(u64 block) {
  gateLock();
  *(u64 *)(block + PRT_TASK_DONE_OFFSET) = 1;
  __atomic_fetch_add(&rt_state.sync.live, (u64)-1, __ATOMIC_SEQ_CST);
  signalAll();
  gateUnlock();
}

/* Sleep until the thread's function has returned (a wait that can never finish is the deadlock fault). */
EXPORT void rt_task_wait_done(u64 block) {
  u64 counted = 0;
  gateLock();
  while (*(volatile unsigned *)(block + PRT_TASK_DONE_OFFSET) == 0) {
    sleepOnGate(&counted);
  }
  gateUnlock();
}

EXPORT void rt_mutex_lock(u64 lockAddress) {
  u64 *lock = (u64 *)lockAddress;
  const u64 token = holderToken();
  u64 holder = 0;
  if (__atomic_compare_exchange_n(lock, &holder, token, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
    return;
  }
  if (holder == token) {
    FAULT("mutex locked again by the task that holds it\n");
  }
  u64 counted = 0;
  gateLock();
  __atomic_fetch_add(&rt_state.sync.sleepers, 1, __ATOMIC_SEQ_CST);
  for (;;) {
    holder = 0;
    if (__atomic_compare_exchange_n(lock, &holder, token, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
      break;
    }
    sleepOnGate(&counted);
  }
  __atomic_fetch_add(&rt_state.sync.sleepers, (u64)-1, __ATOMIC_SEQ_CST);
  gateUnlock();
}

EXPORT void rt_mutex_unlock(u64 lockAddress) {
  u64 *lock = (u64 *)lockAddress;
  if (__atomic_load_n(lock, __ATOMIC_SEQ_CST) != holderToken()) {
    FAULT("mutex unlocked by a task that does not hold it\n");
  }
  __atomic_store_n(lock, 0, __ATOMIC_SEQ_CST);
  if (__atomic_load_n(&rt_state.sync.sleepers, __ATOMIC_SEQ_CST) != 0) {
    wakeSleepers();
  }
}

/* The caller holds the lock: free it, sleep until the condition's notify count changes. */
EXPORT void rt_condition_wait(u64 lockAddress, u64 conditionAddress) {
  u64 *lock = (u64 *)lockAddress;
  u64 *condition = (u64 *)conditionAddress;
  if (__atomic_load_n(lock, __ATOMIC_SEQ_CST) != holderToken()) {
    FAULT("condition wait by a task that does not hold the lock\n");
  }
  u64 counted = 0;
  gateLock();
  __atomic_fetch_add(&rt_state.sync.sleepers, 1, __ATOMIC_SEQ_CST);
  const u64 seen = __atomic_load_n(condition, __ATOMIC_SEQ_CST);
  __atomic_store_n(lock, 0, __ATOMIC_SEQ_CST);
  signalAll();
  while (__atomic_load_n(condition, __ATOMIC_SEQ_CST) == seen) {
    sleepOnGate(&counted);
  }
  __atomic_fetch_add(&rt_state.sync.sleepers, (u64)-1, __ATOMIC_SEQ_CST);
  gateUnlock();
}

EXPORT void rt_condition_notify(u64 conditionAddress) {
  __atomic_fetch_add((u64 *)conditionAddress, 1, __ATOMIC_SEQ_CST);
  if (__atomic_load_n(&rt_state.sync.sleepers, __ATOMIC_SEQ_CST) != 0) {
    wakeSleepers();
  }
}
