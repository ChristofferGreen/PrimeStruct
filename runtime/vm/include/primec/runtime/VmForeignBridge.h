#pragma once

#include "primec/ir/Ir.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace primec {

// How the C side of the bridge reaches the VM's memory during one foreign call: the bytes of a byte-region address and
// the 8-byte cell of a slot address (a VM local or heap slot), both null when the address is not valid.
struct VmForeignAccess {
  void *context = nullptr;
  uint8_t *(*bytes)(void *context, uint64_t address, uint64_t length) = nullptr;
  // The same for a pointer C only reads (a text or a view): a read-only foreign byte region answers it.
  const uint8_t *(*readBytes)(void *context, uint64_t address, uint64_t length) = nullptr;
  uint64_t *(*slot)(void *context, uint64_t address) = nullptr;
  // Runs VM function `functionIndex` with `count` parameter slots for a C callback and stores its result slot (when
  // `returnsValue`); false with `fault` set when the function faults or ends the program.
  bool (*call)(void *context,
               uint64_t functionIndex,
               const uint64_t *arguments,
               size_t count,
               bool returnsValue,
               uint64_t *result,
               const char **fault) = nullptr;
};

// What the bridge is built from: the link arguments of the host C++ compile (`--link-arg`: libraries, sources, include
// paths) and where compiled bridges are cached (empty: a directory under the system temp directory).
struct VmForeignBridgeOptions {
  std::vector<std::string> linkArgs;
  std::string cacheDir;
};

// The C functions a VM run calls (docs/spec/vm-design.md, Foreign calls). The VM has no C calling convention of its own and
// no libffi: for the foreign imports a module's reachable code calls, the bridge is a generated C++ library with one
// `extern "C"` function per import that takes the VM's 64-bit slots, converts them the way the optexe emitter does
// (they share ForeignCallCode.h) and calls the C function directly. The library is compiled with the host C++ compiler,
// cached by a hash of its source and link arguments, and loaded with dlopen.
class VmForeignBridge {
public:
  // Builds (or finds in the cache) and loads the bridge of `module`; null with `error` set when it cannot be built: an
  // import the VM cannot pass (a C callback), a compile failure (the compiler output is in `error`), or a host without
  // a C++ compiler or without dynamic loading.
  static std::unique_ptr<VmForeignBridge>
  build(const IrModule &module, const VmForeignBridgeOptions &options, std::string &error);
  ~VmForeignBridge();
  VmForeignBridge(const VmForeignBridge &) = delete;
  VmForeignBridge &operator=(const VmForeignBridge &) = delete;

  // Calls import `importIndex` with its parameter slots `arguments`; `result` is its result slot (0 for void). False
  // with `error` set when the call faults (an invalid address passed to C) or the import is not part of the bridge.
  bool call(size_t importIndex,
            const VmForeignAccess &access,
            const uint64_t *arguments,
            uint64_t &result,
            std::string &error) const;

  // The C++ source of the bridge of `module` (what build compiles); empty with `error` set when it has none. A test hook
  // and the input of the cache key.
  static std::string generateSource(const IrModule &module, std::string &error);

private:
  VmForeignBridge() = default;
  using CallFunction = int (*)(const VmForeignAccess *,
                               const uint64_t *,
                               uint64_t *,
                               const char **);
  void *library_ = nullptr;
  std::vector<CallFunction> functions_;
};

} // namespace primec
