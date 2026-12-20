#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"

namespace primec {

class WasmEmitter {
public:
  // The browser profile imports nothing from WASI: a runtime error ends the program with a wasm trap (a
  // `WebAssembly.RuntimeError` in the host); the WASI profile calls `proc_exit(3)` first.
  bool browserProfile = false;
  // Emit every function from the structure of its SSA CFG. A function the structure cannot describe (an import, one that
  // takes the address of a local, an `End` terminator, an irreducible CFG), and one the SSA conversion refuses, is
  // emitted by the jump patterns as before. False emits by the jump patterns wherever they apply (a way to check the two
  // against each other on a whole corpus).
  bool structureAllFunctions = true;

  // A function whose control flow the jump patterns of the emitter do not cover is emitted from the structure of its
  // SSA CFG instead (WasmEmitterStructured.h).
  bool emitModule(const IrModule &module, std::vector<uint8_t> &out, std::string &error) const;

private:
  // One attempt: the functions named in `structured` take their control flow from the SSA structure.
  bool emitModuleWith(const IrModule &module,
                      const std::vector<std::string> &structured,
                      std::vector<uint8_t> &out,
                      std::string &error) const;
};

} // namespace primec
