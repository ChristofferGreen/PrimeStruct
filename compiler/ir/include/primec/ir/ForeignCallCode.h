#pragma once

#include "primec/ir/Ir.h"

#include <functional>
#include <string>
#include <vector>

namespace primec {

// The C++ that calls a foreign function of C from a program that holds its values as 64-bit slots (docs/spec/
// transforms.md, extern declarations): the optexe emitter and the bridge the VM calls C through share it, so the two
// marshal a pointer, a text or a result the same way. The text names three things its context defines: `rt`, the
// runtime `ps_host_bytes(rt, address, length)` resolves a byte-region address through; `PS_R(address)`, the slot at a
// slot address; and the helpers `ps_s64`, `ps_f32`, `ps_f64`, `ps_slot_f32` and `ps_slot_f64`.

// The C++ argument for the slot expression `slot`: a slot holds the value widened to 64 bits.
std::string foreignArgumentExpression(IrForeignValueKind kind, const std::string &slot);

// The slot value of the result `call`: a signed integer widens by its sign, an unsigned one by zeros.
std::string foreignResultExpression(IrForeignValueKind kind, const std::string &call);

// What a context needs to call one import with the slot expressions `args`.
struct ForeignCallCode {
  // Declarations of the C storage of pointers whose pointee lives in VM slots, and the code that fills it from the slots
  // before the call and writes it back after. Empty when nothing is marshalled.
  std::string declarations;
  std::string copyIn;
  std::string copyOut;
  // The C-layout block a struct result is stored into (`resultStorage = call`), or empty.
  std::string resultStorage;
  // The call expression, and the slot expression of its result (empty for a void or an unread result).
  std::string call;
  std::string value;
};

// How a callback parameter (`^signature` pointee) becomes a C function pointer: the C++ expression for the pointer, given
// the signature and the slot expression of the function address. Null when the context has no callbacks.
using ForeignCallbackPointer = std::function<bool(const std::string &signature,
                                                  const std::string &slot,
                                                  std::string &expression,
                                                  std::string &error)>;

// Builds the call of `import` with the argument slot expressions `args` (one per parameter). `resultRead` says whether the
// caller uses the result.
// The C++ expression of a call of abi "cpp": `symbol` with each `$N` replaced by argument N (parameter N of the
// declaration), or `symbol(args...)` when it has no `$N`.
std::string foreignCppExpression(const std::string &symbol, const std::vector<std::string> &args);

bool buildForeignCall(const IrForeignImport &import,
                      const std::vector<std::string> &args,
                      bool resultRead,
                      const ForeignCallbackPointer &callbackPointer,
                      ForeignCallCode &out,
                      std::string &error);

// The distinct C callback signatures the foreign imports name: a parameter pointee `^r,p0,p1` is a function pointer whose
// C return kind is `r` and whose parameter kinds are `p0`, `p1` (each an `IrForeignValueKind` number). Sorted, so a
// signature's position is its id.
std::vector<std::string> callbackSignatures(const std::vector<IrForeignImport> &imports);

// The kinds of a signature, the return kind first.
std::vector<IrForeignValueKind> parseCallbackSignature(const std::string &signature);

// The slot value of the C value `expression` of `kind`, widened by its sign or by zeros, and the C value of `kind` that
// the slot expression holds (the two directions of a callback trampoline).
std::string widenCallbackValue(IrForeignValueKind kind, const std::string &expression);
std::string narrowCallbackValue(IrForeignValueKind kind, const std::string &expression);

} // namespace primec
