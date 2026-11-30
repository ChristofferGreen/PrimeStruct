#include "WasmEmitterFloatText.h"

namespace primec {

// The helper functions that answer the float text host functions in a Wasm module (both profiles, no import). See
// WasmEmitterFloatFormat.cpp for the formatter and WasmEmitterFloatBig.cpp for the bignum operations under it.

WasmFunctionType wasmFloatHelperType(WasmFloatHelper helper) {
  WasmFunctionType type;
  switch (helper) {
  case WasmFloatHelper::BigSetU64:
  case WasmFloatHelper::BigCopy:
  case WasmFloatHelper::BigMulSmall:
  case WasmFloatHelper::BigAddSmall:
  case WasmFloatHelper::BigAdd:
  case WasmFloatHelper::BigSub:
  case WasmFloatHelper::BigShl:
  case WasmFloatHelper::BigMulPow10:
    type.params = {WasmTypeI64, WasmTypeI64};
    break;
  case WasmFloatHelper::BigCmp:
  case WasmFloatHelper::BigShr:
    type.params = {WasmTypeI64, WasmTypeI64};
    type.results = {WasmTypeI64};
    break;
  case WasmFloatHelper::BigBitLen:
    type.params = {WasmTypeI64};
    type.results = {WasmTypeI64};
    break;
  case WasmFloatHelper::ParseCore:
    type.params = {WasmTypeI64, WasmTypeI64, WasmTypeI64};
    type.results = {WasmTypeI64};
    break;
  case WasmFloatHelper::F64Ok:
    type.params = {WasmTypeI64, WasmTypeI64};
    type.results = {WasmTypeI64};
    break;
  case WasmFloatHelper::ParseF64:
    type.params = {WasmTypeI64, WasmTypeI64};
    type.results = {WasmTypeF64};
    break;
  case WasmFloatHelper::FormatCore:
    type.params = {WasmTypeI64, WasmTypeI64, WasmTypeI64, WasmTypeI64, WasmTypeI64};
    type.results = {WasmTypeI64};
    break;
  case WasmFloatHelper::FormatF64:
    type.params = {WasmTypeF64, WasmTypeI64, WasmTypeI64, WasmTypeI64, WasmTypeI64};
    type.results = {WasmTypeI64};
    break;
  }
  return type;
}

WasmCodeBody buildWasmFloatHelperBody(WasmFloatHelper helper, const WasmRuntimeContext &runtime) {
  switch (helper) {
  case WasmFloatHelper::FormatCore:
    return wasm_float::buildFormatCore(runtime);
  case WasmFloatHelper::FormatF64:
    return wasm_float::buildFormatEntry(runtime);
  case WasmFloatHelper::ParseCore:
    return wasm_float::buildParseCore(runtime);
  case WasmFloatHelper::F64Ok:
    return wasm_float::buildParseEntry(runtime, false);
  case WasmFloatHelper::ParseF64:
    return wasm_float::buildParseEntry(runtime, true);
  default:
    return wasm_float::buildBigHelper(helper, runtime);
  }
}

bool wasmModuleCallsFloatText(const IrModule &module) {
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &inst : function.instructions) {
      if (inst.op == IrOpcode::CallHost && inst.imm < module.hostImports.size() &&
          floatTextHost(module.hostImports[static_cast<size_t>(inst.imm)].name) !=
              FloatTextHost::None) {
        return true;
      }
    }
  }
  return false;
}

} // namespace primec
