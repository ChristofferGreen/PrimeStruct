#include "SsaTestModules.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaBuilder.h"
#include "primec/ir/ssa/SsaTargetValidation.h"
#include "primec/ir/ssa/SsaToPsir.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.verifier");

namespace {

using namespace ssa_test;
using primec::IrForeignImport;
using primec::IrForeignValueKind;
using primec::IrHostImport;
using primec::IrModule;
using primec::IrOpcode;
using primec::IrValidationTarget;
using primec::SsaBlockId;
using primec::SsaFunction;
using primec::SsaModule;
using primec::SsaType;
using primec::SsaValueId;

void checkParity(const SsaModule &ssa,
                 IrValidationTarget target,
                 bool expectedValid,
                 bool allowImports = false) {
  std::string ssaError;
  const bool ssaOk = primec::validateSsaModuleForTarget(ssa, target, ssaError, allowImports);

  IrModule psir;
  std::string convError;
  INFO(convError);
  REQUIRE(primec::convertSsaToPsir(ssa, psir, convError));

  std::string psirError;
  const bool psirOk = primec::validateIrModule(psir, target, psirError, allowImports);

  INFO("ssaError=" << ssaError << " psirError=" << psirError);
  CHECK(ssaOk == expectedValid);
  CHECK(psirOk == expectedValid);
  CHECK(ssaOk == psirOk);
}

SsaModule makeSimpleScalarModule() {
  SsaModule module;
  SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
  const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
  const SsaValueId val = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 7, {}, SsaType::I32);
  primec::ssaSetRet(fn, b0, val);
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;
  return module;
}

SsaModule makeSimdModule() {
  SsaModule module;
  SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
  const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
  const SsaValueId scalar = primec::ssaAppend(fn, b0, IrOpcode::PushF32, 0, {}, SsaType::F32);
  const uint64_t splatImm = primec::packSimdLaneTypeImm(primec::SimdLaneType::F32x4);
  const SsaValueId vec =
      primec::ssaAppend(fn, b0, IrOpcode::SimdSplat, splatImm, {scalar}, SsaType::F32x4);
  (void)vec;
  const SsaValueId zero = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 0, {}, SsaType::I32);
  primec::ssaSetRet(fn, b0, zero);
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;
  return module;
}

SsaModule makeForeignCallModule() {
  SsaModule module;
  IrForeignImport imp;
  imp.abi = "c";
  imp.symbol = "ext_fn";
  imp.lib = "libext";
  imp.header = "ext.h";
  imp.parameters = {IrForeignValueKind::I32};
  imp.returnKind = IrForeignValueKind::I32;
  module.foreignImports.push_back(imp);

  SsaFunction fn = makeFunction("/main", {}, SsaType::I32);
  const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
  const SsaValueId arg = primec::ssaAppend(fn, b0, IrOpcode::PushI32, 1, {}, SsaType::I32);
  const SsaValueId res =
      primec::ssaAppend(fn, b0, IrOpcode::CallForeign, 0, {arg}, SsaType::I32);
  primec::ssaSetRet(fn, b0, res);
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;
  return module;
}

} // namespace

TEST_CASE("validateSsaModuleForTarget matches validateIrModule across all targets") {
  const SsaModule scalar = makeSimpleScalarModule();
  for (const IrValidationTarget target : {IrValidationTarget::Any,
                                          IrValidationTarget::Serialized,
                                          IrValidationTarget::Vm,
                                          IrValidationTarget::Cpp,
                                          IrValidationTarget::OptCpp,
                                          IrValidationTarget::Native,
                                          IrValidationTarget::Wasm,
                                          IrValidationTarget::WasmBrowser,
                                          IrValidationTarget::Glsl}) {
    checkParity(scalar, target, true);
  }
}

TEST_CASE("validateSsaModuleForTarget enforces effects, capabilities, and SIMD per target") {
  SUBCASE("WasmBrowser rejects io_out effect; Wasm accepts it") {
    SsaModule mod = makeSimpleScalarModule();
    mod.functions[0].metadata.effectMask = primec::EffectIoOut;
    checkParity(mod, IrValidationTarget::Wasm, true);
    checkParity(mod, IrValidationTarget::WasmBrowser, false);
    checkParity(mod, IrValidationTarget::Vm, true);
  }

  SUBCASE("Glsl rejects net_io effect") {
    SsaModule mod = makeSimpleScalarModule();
    mod.functions[0].metadata.effectMask = primec::EffectNetIo;
    checkParity(mod, IrValidationTarget::Glsl, false);
    checkParity(mod, IrValidationTarget::Vm, true);
  }

  SUBCASE("SIMD accepted on Vm/OptCpp/Native/Wasm/WasmBrowser and rejected on Cpp/Glsl") {
    const SsaModule simd = makeSimdModule();
    checkParity(simd, IrValidationTarget::Any, true);
    checkParity(simd, IrValidationTarget::Vm, true);
    checkParity(simd, IrValidationTarget::OptCpp, true);
    checkParity(simd, IrValidationTarget::Native, true);
    checkParity(simd, IrValidationTarget::Wasm, true);
    checkParity(simd, IrValidationTarget::WasmBrowser, true);
    checkParity(simd, IrValidationTarget::Cpp, false);
    checkParity(simd, IrValidationTarget::Glsl, false);
  }

  SUBCASE("Foreign calls match target policy") {
    const SsaModule foreign = makeForeignCallModule();
    checkParity(foreign, IrValidationTarget::Vm, true);
    checkParity(foreign, IrValidationTarget::Cpp, false);
    checkParity(foreign, IrValidationTarget::Glsl, false);
  }
}

TEST_CASE("validateSsaModuleForTarget rejects invalid entry, imports, traps, and GLSL recursion") {
  SUBCASE("invalid entry index") {
    SsaModule mod = makeSimpleScalarModule();
    mod.entryIndex = -1;
    std::string error;
    CHECK_FALSE(primec::validateSsaModuleForTarget(mod, IrValidationTarget::Vm, error));
    CHECK(error == "invalid IR entry index");
  }

  SUBCASE("duplicate host import rejected") {
    SsaModule mod = makeSimpleScalarModule();
    IrHostImport imp;
    imp.name = "dup";
    mod.hostImports.push_back(imp);
    mod.hostImports.push_back(imp);
    checkParity(mod, IrValidationTarget::Vm, false);
  }

  SUBCASE("unlinked import rejected unless allowImports is true") {
    SsaModule mod = makeSimpleScalarModule();
    SsaFunction impFn = makeFunction("/ext", {}, SsaType::Void);
    impFn.isImport = true;
    impFn.importLibrary = "libext";
    mod.functions.push_back(std::move(impFn));
    checkParity(mod, IrValidationTarget::Vm, false, /*allowImports=*/false);
    checkParity(mod, IrValidationTarget::Vm, true, /*allowImports=*/true);
  }

  SUBCASE("trap rejected on Glsl and allowed on Vm/Wasm") {
    SsaModule mod;
    SsaFunction fn = makeFunction("/main", {}, SsaType::Void);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
    primec::ssaSetTrap(fn, b0, 1);
    mod.functions.push_back(std::move(fn));
    mod.entryIndex = 0;
    checkParity(mod, IrValidationTarget::Vm, true);
    checkParity(mod, IrValidationTarget::Wasm, true);
    checkParity(mod, IrValidationTarget::Glsl, false);
  }

  SUBCASE("GLSL rejects direct recursion") {
    SsaModule mod;
    SsaFunction fn = makeFunction("/rec", {}, SsaType::I32);
    const SsaBlockId b0 = primec::ssaAddBlock(fn, {});
    const SsaValueId r = primec::ssaAppend(fn, b0, IrOpcode::Call, 0, {}, SsaType::I32);
    primec::ssaSetRet(fn, b0, r);
    mod.functions.push_back(std::move(fn));
    mod.entryIndex = 0;
    checkParity(mod, IrValidationTarget::Vm, true);
    checkParity(mod, IrValidationTarget::Glsl, false);
  }
}
