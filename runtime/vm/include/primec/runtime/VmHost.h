#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "primec/ir/Ir.h"

namespace primec {

// A host function the VM can call through IrOpcode::CallHost. Arguments arrive
// as raw 64-bit VM slots in declaration order: i32 sign-extended to 64 bits,
// i64/u64 as-is, f32 as the float bit pattern, f64 as the double bit pattern,
// bool as 0 or 1, string as a `const std::string *` into the module's string
// table (valid for the duration of the call). The result uses the same encoding
// (ignored for void). A string result is returned as text through
// VmHostBinding::invokeString.
using VmHostInvoke = std::function<bool(const uint64_t *args, uint64_t &result, std::string &error)>;

// Like VmHostInvoke for a function whose return kind is `string`: the host
// returns the text and the VM stores it as a run-time string.
using VmHostStringInvoke = std::function<bool(const uint64_t *args, std::string &result, std::string &error)>;

// How a host function takes part in `--vm-threads` runs (docs/spec/vm-design.md, Tasks on threads). The default
// serializes it with every other host function behind one lock, so it is never entered twice at once. A reentrant
// function runs without the lock: it may be entered by several threads at once and a call that blocks blocks only
// its own task. A main-thread-only function (the native UI) runs on the thread that started the run and faults with
// `<name> called off the main thread` when a spawned task calls it. Without `--vm-threads` the flag has no effect.
enum class VmHostThreading : uint8_t { Serialized, Reentrant, MainThreadOnly };

struct VmHostBinding {
  std::vector<IrHostValueKind> parameters;
  IrHostValueKind returnKind = IrHostValueKind::Void;
  // For string-returning functions, set `invokeString` instead to return the
  // text itself; `invoke` then stays empty.
  VmHostInvoke invoke;
  VmHostStringInvoke invokeString = nullptr;
  VmHostThreading threading = VmHostThreading::Serialized;
};

// What `VmHostFunctions::verify` does with a host import that has no binding.
enum class UnboundHostImports { Reject, ReportAtCall };

class VmHostFunctions {
public:
  // Adds or replaces the binding for `name`.
  void bind(std::string name, VmHostBinding binding);
  const VmHostBinding *find(std::string_view name) const;
  size_t size() const { return bindings_.size(); }

  // Checks the host imports of `module` before any instruction runs: a bound import must have the script's
  // signature, and no import may return a module-table string. With `UnboundHostImports::Reject` (what an embedding
  // asks for when it checks its bindings) an unbound import fails too; with `ReportAtCall` (what execution uses) it
  // fails only when it is called, with the same `unbound host function: <name> <signature>` message, so an embedding
  // need not bind host functions its program never reaches (the `tls_*` functions of a plain-HTTP server).
  bool verify(const IrModule &module,
              std::string &error,
              UnboundHostImports unbound = UnboundHostImports::Reject) const;

private:
  std::map<std::string, VmHostBinding, std::less<>> bindings_;
};

const char *irHostValueKindName(IrHostValueKind kind);

// The message for a call of a host import that has no binding: `unbound host function: <name> (<params>) -> <ret>`.
std::string unboundHostFunctionMessage(const IrHostImport &import);

} // namespace primec
