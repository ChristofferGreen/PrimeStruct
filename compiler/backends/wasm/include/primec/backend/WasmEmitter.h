#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"

namespace primec {

struct SsaModule;

class WasmEmitter {
public:
  // The browser profile imports nothing from WASI: a runtime error ends the program with a wasm trap (a
  // `WebAssembly.RuntimeError` in the host); the WASI profile calls `proc_exit(3)` first.
  bool browserProfile = false;
  // Kept for compatibility; all functions are now emitted directly from their SSA CFG structure.
  bool structureAllFunctions = true;

  // Emits the module directly from each function's structured SSA CFG (WasmEmitterStructured.h).
  bool emitModule(const IrModule &module, std::vector<uint8_t> &out, std::string &error) const;

  // Emits the module directly from an optimized SsaModule without `SSA -> PSIR -> SSA` round-tripping.
  bool emitModuleFromSsa(const IrModule &meta,
                         const SsaModule &ssa,
                         std::vector<uint8_t> &out,
                         std::string &error) const;

  // Emits a SIMD128 WebAssembly module directly from an SSA module (WasmEmitterSimd.h).
  // Non-SIMD `emitModule` output is unaffected.
  bool
  emitSsaModule(const SsaModule &ssaModule, std::vector<uint8_t> &out, std::string &error) const;

private:
  // One attempt: the functions named in `structured` take their control flow from the SSA structure.
  bool emitModuleWith(const IrModule &module,
                      const std::vector<std::string> &structured,
                      const SsaModule *ssaInput,
                      std::vector<uint8_t> &out,
                      std::string &error) const;
};

} // namespace primec
