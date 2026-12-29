#include "NativeEmitterArm64CallHost.h"

#include "NativeEmitterRegAllocSsa.h"
#include "primec/ir/IrNativeTextHost.h"

namespace primec::native_emitter {

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))

void planArm64RegisterAllocation(const IrModule &module,
                                 const SsaModule *ssa,
                                 const Arm64Emitter &emitter,
                                 bool argRegsFree,
                                 std::vector<RegAllocFunctionPlan> &regAllocPlans,
                                 std::vector<IrFunction> &opStreams,
                                 std::vector<bool> &registerAllocated,
                                 NativeEmitterInstrumentation *instrumentation) {
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    const IrFunction &function = module.functions[functionIndex];
    std::string planError;
    for (const IrInstruction &inst : function.instructions) {
      if (inst.op == IrOpcode::LoadStringByte && inst.imm >= module.stringTable.size()) {
        planError = "string index out of range";
      }
      // The template of a call through an address does not save the registers a callee may change.
      if (inst.op == IrOpcode::CallIndirect || inst.op == IrOpcode::CallIndirectVoid) {
        planError = "indirect call";
      }
      if (emitter.refusesRegisterForm(inst.op)) {
        planError = "foreign byte regions";
      }
    }
    registerAllocated[functionIndex] =
        planError.empty() &&
        planNativeFunction(module,
                           ssa,
                           functionIndex,
                           argRegsFree ? Arm64RegAllocPoolWithArgRegs : Arm64RegAllocPool,
                           regAllocPlans[functionIndex],
                           opStreams[functionIndex],
                           planError,
                           Arm64RegAllocFloatRegisters,
                           Arm64RegAllocSimdRegisters);
    if (instrumentation != nullptr) {
      auto &fi = instrumentation->perFunction[functionIndex];
      fi.registerAllocated = registerAllocated[functionIndex];
      fi.registerAllocationSpillSlots =
          fi.registerAllocated ? regAllocPlans[functionIndex].spillSlotCount : 0;
      fi.registerAllocationFallback = fi.registerAllocated ? std::string() : planError;
    }
  }
}

bool emitArm64CallHost(Arm64Emitter &emitter,
                       const IrModule &module,
                       const IrInstruction &inst,
                       const NativeEmitterFunctionLayout &layout,
                       uint64_t stringTableOffsetDelta,
                       std::vector<size_t> &stringTableFixups,
                       NativeEmitterHostImports &hostImports,
                       std::string &error) {
  if (inst.imm >= module.hostImports.size()) {
    error = "native backend encountered an invalid host import";
    return false;
  }
  const IrHostImport &hostImport = module.hostImports[static_cast<size_t>(inst.imm)];
  const NativeTextHost textHost = nativeTextHost(hostImport.name);
  switch (textHost) {
  case NativeTextHost::Alloc:
  case NativeTextHost::TryAlloc:
  case NativeTextHost::Stat:
  case NativeTextHost::SetLimit:
    emitter.emitTextHeapHost(textHost);
    break;
  case NativeTextHost::ArenaBegin:
    emitter.emitArenaBegin();
    break;
  case NativeTextHost::ArenaEnd:
    emitter.emitArenaEnd();
    break;
  case NativeTextHost::Free:
    emitter.emitTextFree();
    break;
  case NativeTextHost::Capacity:
    emitter.emitTextCapacity();
    break;
  case NativeTextHost::Length:
    emitter.emitTextLength();
    break;
  case NativeTextHost::Usable:
    emitter.emitTextUsable();
    break;
  case NativeTextHost::Argument:
    emitter.emitTextArgument(layout.argcLocalIndex, layout.argvLocalIndex);
    break;
  case NativeTextHost::Move:
    emitter.emitTextMove();
    break;
  case NativeTextHost::Fill:
    emitter.emitTextFill();
    break;
  case NativeTextHost::Compare:
    emitter.emitTextCompare();
    break;
  case NativeTextHost::Find:
    emitter.emitTextFind();
    break;
  case NativeTextHost::ForeignTestRegion:
    emitter.emitForeignTestRegion();
    break;
  case NativeTextHost::ForeignTestRelease:
    emitter.emitForeignTestRelease();
    break;
  case NativeTextHost::ForeignView:
    emitter.emitForeignView();
    break;
  case NativeTextHost::ForeignRelease:
    emitter.emitForeignRelease();
    break;
  case NativeTextHost::Literal:
    stringTableFixups.push_back(emitter.emitTextLiteral(stringTableOffsetDelta));
    break;
  case NativeTextHost::NotText: {
    // Any other host function is a C function the image imports by name.
    Arm64Emitter::HostCallSite site;
    site.parameters = &hostImport.parameters;
    site.returnKind = hostImport.returnKind;
    site.stringTableDelta = stringTableOffsetDelta;
    site.stringTableFixups = &stringTableFixups;
    size_t slotFixup = 0;
    site.slotFixup = &slotFixup;
    if (!emitter.emitHostCall(site, error)) {
      return false;
    }
    hostImports.bind(hostImport.name, slotFixup);
    break;
  }
  case NativeTextHost::Unsupported: {
    const NativeFileHost fileHost = nativeFileHost(hostImport.name);
    if (fileHost == NativeFileHost::None) {
      error = "unsupported host function for native backend: " + hostImport.name;
      return false;
    }
    emitter.emitTextFileHost(fileHost, [&](const char *symbol, size_t slotFixup) {
      hostImports.bind(symbol, slotFixup);
    });
    break;
  }
  default:
    error = "unsupported host function for native backend: " + hostImport.name;
    return false;
  }
  return true;
}

#endif

} // namespace primec::native_emitter
