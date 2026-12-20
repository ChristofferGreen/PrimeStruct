// The size classes of the string heap, in plain C so that one definition serves the VM's heap
// (VmTextHeap::blockSizeFor), the optimized C++ backend (which pastes the text of the body into generated programs, as
// it does the heap's) and the native runtime blob (compiler/backends/native/src/runtime/PrimeRt.c, compiled to arm64 by
// scripts/codegen/generate_native_runtime_blob.py, which digests this file). The includer defines
// PRIMEC_TEXT_BLOCK_SIZE_BODY(...) to expand its argument as code or as a string. The constants are written out inside
// the body (a string does not expand macros) and must equal VmTextHeap::MinBlockBytes and ::LargeThreshold; the test
// "vm text heap size classes follow the shared function" and a static_assert of the native emitter check it.
//
// A class is 32 bytes, then four sizes per doubling: 32, 40, 48, 56, 64, 80, 96, 112, 128, ... Text above 64 KiB is one
// block of exactly its size; a size of 0 has no block.
PRIMEC_TEXT_BLOCK_SIZE_BODY(
static inline unsigned long long primecTextBlockSize(unsigned long long size) {
  if (size == 0) {
    return 0;
  }
  if (size > 65536ull) {
    return size;
  }
  if (size <= 32ull) {
    return 32ull;
  }
  /* Find the doubling (base, 2 * base] that holds `size`, then round up to a quarter of `base`. */
  unsigned long long base = 32ull;
  while (base * 2 < size) {
    base *= 2;
  }
  const unsigned long long step = base / 4;
  return base + (size - base + step - 1) / step * step;
}
)
