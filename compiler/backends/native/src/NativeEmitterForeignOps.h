#pragma once

// The opcodes of C interop on the arm64 native backend: CallForeign (an imported C function, bound by name through
// the image's pointer slots like a host function), LoadWidth and StoreWidth (C bytes at a machine address).

#include "NativeEmitterEmitInternal.h"
#include "NativeEmitterInternals.h"

namespace primec {

template <typename EmitterT>
bool emitForeignOpcode(EmitterT &emitter,
                       const IrModule &module,
                       const IrInstruction &inst,
                       native_emitter::NativeEmitterHostImports &hostImports,
                       std::string &error) {
  if (inst.op != IrOpcode::CallForeign) {
    const IrForeignValueKind kind = static_cast<IrForeignValueKind>(inst.imm);
    return inst.op == IrOpcode::LoadWidth ? emitter.emitLoadWidth(kind, error)
                                          : emitter.emitStoreWidth(kind, error);
  }
  if (inst.imm >= module.foreignImports.size()) {
    error = "native backend encountered an invalid foreign import";
    return false;
  }
  const IrForeignImport &foreignImport = module.foreignImports[static_cast<size_t>(inst.imm)];
  typename EmitterT::ForeignCallSite site;
  site.import = &foreignImport;
  site.module = &module;
  size_t slotFixup = 0;
  site.slotFixup = &slotFixup;
  if (!emitter.emitForeignCall(site, error)) {
    return false;
  }
  hostImports.bind(foreignImport.symbol, slotFixup);
  return true;
}

} // namespace primec
