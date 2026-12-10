#pragma once

// The whole-file text functions (primec/ir/IrNativeTextHost.h, NativeFileHost), answered as the VM answers them
// (runtime/vm/include/primec/runtime/VmTextHeapBody.inc): the path is a byte range, copied into a NUL-terminated text block; the
// file is opened with `fopen` ("rb", "wb" or "ab"), and the result is the size, the count read, 0 for a write, or
// the negated errno (EIO when a failure left none). Every value that has to live across a call of the C library is
// a slot of a 96-byte area of the machine stack; the emitter's own registers (x19 to x28) survive the calls.

inline void
Arm64Emitter::emitTextFileHost(NativeFileHost kind,
                               const std::function<void(const char *, size_t)> &bindSymbol) {
  constexpr uint16_t AreaBytes = 96;
  constexpr uint16_t PathSlot = 0;
  constexpr uint16_t PathCountSlot = 8;
  constexpr uint16_t FirstSlot = 16;  // the destination of a read, the source of a write
  constexpr uint16_t SecondSlot = 24; // the capacity of a read, the count of a write
  constexpr uint16_t AppendSlot = 32;
  constexpr uint16_t FileSlot = 40;
  constexpr uint16_t CStringSlot = 48;
  constexpr uint16_t ModeSlot = 56;
  constexpr uint16_t ResultSlot = 64;
  constexpr uint16_t ScratchSlot = 72;
  constexpr uint16_t ErrnoSlot = 80;
  constexpr uint64_t ModeRead = 0x6272;   // "rb"
  constexpr uint64_t ModeWrite = 0x6277;  // "wb"
  constexpr uint64_t ModeAppend = 0x6261; // "ab"
  constexpr uint8_t StackPointer = 31;

  const auto call = [&](const char *symbol) {
    const size_t slotFixup = emitHostSlotLoad(16);
    emit(0xD63F0200u); // BLR x16
    bindSymbol(symbol, slotFixup);
  };
  const auto store = [&](uint8_t reg, uint16_t offset) {
    emit(encodeStrRegBase(reg, StackPointer, offset));
  };
  const auto load = [&](uint8_t reg, uint16_t offset) {
    emit(encodeLdrRegBase(reg, StackPointer, offset));
  };
  const auto branchHere = [&](size_t index, CondCode cond) {
    patchCondBranch(index, static_cast<int32_t>(currentWordIndex() - index), cond);
  };
  const auto jumpHere = [&](size_t index) {
    patchJump(index, static_cast<int32_t>(currentWordIndex() - index));
  };
  const auto loadErrno = [&]() {
    call("__error");
    emit(0xB9400000u); // LDR W0, [X0]
  };

  flushValueStackCache();
  emitSubRegImm(StackPointer, StackPointer, AreaBytes);
  store(StackPointer, CStringSlot); // STR XZR: no text block yet

  if (kind == NativeFileHost::Write) {
    emitPopReg(0);
    store(0, AppendSlot);
  }
  if (kind != NativeFileHost::Size) {
    emitPopReg(0);
    store(0, SecondSlot);
    emitPopReg(0);
    store(0, FirstSlot);
  }
  emitPopReg(0);
  store(0, PathCountSlot);
  emitPopReg(0);
  store(0, PathSlot);

  // The path as a NUL-terminated text block.
  load(0, PathCountSlot);
  emitAddRegImm(0, 0, 1);
  emitPushReg(0);
  emitTextAlloc();
  emitPopReg(8);
  store(8, CStringSlot);
  emitCompareRegZero(8);
  const size_t jumpNoMemory = emitCondBranchPlaceholder(CondCode::Eq);
  emitPushReg(8);
  load(1, PathSlot);
  emitPushReg(1);
  load(2, PathCountSlot);
  emitPushReg(2);
  emitTextMove();
  load(8, CStringSlot);
  load(2, PathCountSlot);
  emitAddReg(8, 8, 2);
  emit(encodeStrbRegBase(StackPointer, 8, 0)); // STRB WZR, [x8]

  // The mode string, in a stack slot.
  if (kind == NativeFileHost::Write) {
    emitMovImm64(9, ModeWrite);
    load(10, AppendSlot);
    emitCompareRegZero(10);
    const size_t jumpPlain = emitCondBranchPlaceholder(CondCode::Eq);
    emitMovImm64(9, ModeAppend);
    branchHere(jumpPlain, CondCode::Eq);
  } else {
    emitMovImm64(9, ModeRead);
  }
  store(9, ModeSlot);
  load(0, CStringSlot);
  emitAddRegImm(1, StackPointer, ModeSlot);
  call("fopen");
  store(0, FileSlot);
  emitCompareRegZero(0);
  const size_t jumpOpenFailed = emitCondBranchPlaceholder(CondCode::Eq);

  std::vector<size_t> errnoJumps;
  std::vector<size_t> writeFailedJumps;
  if (kind == NativeFileHost::Size) {
    load(0, FileSlot);
    emitMovImm64(1, 0);
    emitMovImm64(2, 2); // SEEK_END
    call("fseek");
    load(0, FileSlot);
    call("ftell");
    store(0, ResultSlot);
    load(0, FileSlot);
    call("fclose");
    load(0, ResultSlot);
    emitCompareRegZero(0);
    errnoJumps.push_back(emitCondBranchPlaceholder(CondCode::Lt));
  } else if (kind == NativeFileHost::Read) {
    load(0, FirstSlot);
    emitMovImm64(1, 1);
    load(2, SecondSlot);
    load(3, FileSlot);
    call("fread");
    store(0, ResultSlot);
    load(0, FileSlot);
    call("ferror");
    emit(0x93407C00u); // SXTW x0, w0
    store(0, ScratchSlot);
    load(0, FileSlot);
    call("fclose");
    load(0, ScratchSlot);
    emitCompareRegZero(0);
    errnoJumps.push_back(emitCondBranchPlaceholder(CondCode::Ne));
  } else {
    load(0, FirstSlot);
    emitMovImm64(1, 1);
    load(2, SecondSlot);
    load(3, FileSlot);
    call("fwrite");
    store(0, ResultSlot);
    load(0, FileSlot);
    call("fflush");
    emit(0x93407C00u); // SXTW x0, w0
    store(0, ScratchSlot);
    loadErrno();
    store(0, ErrnoSlot);
    load(0, FileSlot);
    call("fclose");
    load(1, ResultSlot);
    load(2, SecondSlot);
    emitCompareReg(1, 2);
    writeFailedJumps.push_back(emitCondBranchPlaceholder(CondCode::Ne));
    load(1, ScratchSlot);
    emitCompareRegZero(1);
    writeFailedJumps.push_back(emitCondBranchPlaceholder(CondCode::Ne));
    emitMovImm64(0, 0);
    store(0, ResultSlot);
  }
  const size_t jumpFinish = emitJumpPlaceholder();

  // Failures: the errno of the call (or the one a write saved, or ENOMEM), negated.
  size_t jumpWriteCode = SIZE_MAX;
  if (kind == NativeFileHost::Write) {
    for (const size_t index : writeFailedJumps) {
      branchHere(index, CondCode::Ne);
    }
    load(0, ErrnoSlot);
    jumpWriteCode = emitJumpPlaceholder();
  }
  branchHere(jumpNoMemory, CondCode::Eq);
  emitMovImm64(0, 12); // ENOMEM
  const size_t jumpNoMemoryCode = emitJumpPlaceholder();
  branchHere(jumpOpenFailed, CondCode::Eq);
  for (const size_t index : errnoJumps) {
    branchHere(index, kind == NativeFileHost::Size ? CondCode::Lt : CondCode::Ne);
  }
  loadErrno();
  if (jumpWriteCode != SIZE_MAX) {
    jumpHere(jumpWriteCode);
  }
  jumpHere(jumpNoMemoryCode);
  emitCompareRegZero(0);
  const size_t jumpHasCode = emitCondBranchPlaceholder(CondCode::Ne);
  emitMovImm64(0, 5); // EIO
  branchHere(jumpHasCode, CondCode::Ne);
  emitMovImm64(1, 0);
  emitSubReg(0, 1, 0);
  store(0, ResultSlot);

  jumpHere(jumpFinish);
  load(0, CStringSlot);
  emitCompareRegZero(0);
  const size_t jumpNoBlock = emitCondBranchPlaceholder(CondCode::Eq);
  emitPushReg(0);
  emitTextFree();
  branchHere(jumpNoBlock, CondCode::Eq);
  load(0, ResultSlot);
  emitAddRegImm(StackPointer, StackPointer, AreaBytes);
  emitPushReg(0);
}
