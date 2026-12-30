#include "statements/IrLowererComputeSynthesis.h"

#include "access/IrLowererIndexKindHelpers.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHelpers.h"
#include "effects/IrLowererLowerEffects.h"
#include "flow/IrLowererFlowHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "primec/ir/IrOperandTable.h"

#include <cstdlib>

namespace primec::ir_lowerer {

namespace {

bool isSupportedComputeScalarType(IrValueType type) {
  return type == IrValueType::I32 || type == IrValueType::F32 || type == IrValueType::Bool;
}

IrValueType irValueTypeFromLocalValueKind(LocalInfo::ValueKind kind) {
  switch (kind) {
  case LocalInfo::ValueKind::Int32:
    return IrValueType::I32;
  case LocalInfo::ValueKind::Int64:
    return IrValueType::I64;
  case LocalInfo::ValueKind::UInt64:
    return IrValueType::U64;
  case LocalInfo::ValueKind::UInt8:
    return IrValueType::U8;
  case LocalInfo::ValueKind::Float32:
    return IrValueType::F32;
  case LocalInfo::ValueKind::Float64:
    return IrValueType::F64;
  case LocalInfo::ValueKind::Bool:
    return IrValueType::Bool;
  default:
    return IrValueType::Void;
  }
}

} // namespace

bool parseComputeWorkgroupSize(const HirDefinitionView &def,
                               uint32_t &wxOut,
                               uint32_t &wyOut,
                               uint32_t &wzOut) {
  wxOut = 1;
  wyOut = 1;
  wzOut = 1;
  for (const auto &transform : def.transforms) {
    if (transform.name != "workgroup_size" || transform.arguments.size() != 3) {
      continue;
    }
    auto parseDim = [](const std::string &text, uint32_t &out) -> bool {
      if (text.empty()) {
        return false;
      }
      char *end = nullptr;
      const unsigned long val = std::strtoul(text.c_str(), &end, 10);
      if (end == text.c_str() || val == 0 || val > 1024ul) {
        return false;
      }
      out = static_cast<uint32_t>(val);
      return true;
    };
    uint32_t wx = 1, wy = 1, wz = 1;
    if (parseDim(transform.arguments[0], wx) && parseDim(transform.arguments[1], wy) &&
        parseDim(transform.arguments[2], wz)) {
      wxOut = wx;
      wyOut = wy;
      wzOut = wz;
      return true;
    }
  }
  return false;
}

bool extractComputeKernelParams(const HirDefinitionView &def,
                                std::vector<IrComputeParamInfo> &paramsOut) {
  paramsOut.clear();
  for (const auto &param : def.parameters) {
    if (isArgsPackBinding(param)) {
      return false;
    }
    std::string typeName;
    std::string templateArg;
    for (const auto &transform : param.transforms()) {
      if (transform.name == "mut" || transform.name == "public" || transform.name == "private" ||
          transform.name == "copy" || transform.name == "restrict") {
        continue;
      }
      if (typeName.empty()) {
        typeName = transform.name;
        if (!transform.templateArgs.empty()) {
          templateArg = transform.templateArgs.front();
        }
      }
    }
    if (typeName.empty()) {
      return false;
    }
    std::string normalizedType = typeName;
    if (normalizedType.rfind("/std/gfx/experimental/", 0) == 0) {
      normalizedType = normalizedType.substr(22);
    } else if (normalizedType.rfind("/std/gfx/", 0) == 0) {
      normalizedType = normalizedType.substr(9);
    } else if (normalizedType.rfind("std/gfx/experimental/", 0) == 0) {
      normalizedType = normalizedType.substr(21);
    } else if (normalizedType.rfind("std/gfx/", 0) == 0) {
      normalizedType = normalizedType.substr(8);
    }
    if (!normalizedType.empty() && normalizedType.front() == '/') {
      normalizedType.erase(0, 1);
    }
    if (normalizedType == "Buffer" && !templateArg.empty()) {
      const IrValueType elemType =
          irValueTypeFromLocalValueKind(valueKindFromTypeName(templateArg));
      if (!isSupportedComputeScalarType(elemType)) {
        return false;
      }
      paramsOut.push_back({IrComputeParamKind::Buffer, elemType});
      continue;
    }
    const IrValueType scalarType = irValueTypeFromLocalValueKind(valueKindFromTypeName(typeName));
    if (!isSupportedComputeScalarType(scalarType)) {
      return false;
    }
    paramsOut.push_back({IrComputeParamKind::Scalar, scalarType});
  }
  return true;
}

void emitAtomicAddBoundsCheckedBody(const HirExprView &stmt,
                                    const LocalMap &localsIn,
                                    bool isFloat,
                                    LocalInfo::ValueKind indexKind,
                                    const ExprLocalsPredicateFn &emitExpr,
                                    const Int32ProviderFn &allocTempLocal,
                                    std::vector<IrInstruction> &instructions,
                                    bool &okOut) {
  okOut = false;
  IrLowererFunctionEmitter e(instructions);
  const int32_t ptrLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[0], localsIn))
    return;
  e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  const int32_t indexLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[1], localsIn))
    return;
  e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
  const int32_t deltaLocal = allocTempLocal();
  if (!emitExpr(stmt.args()[2], localsIn))
    return;
  e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(deltaLocal));

  const int32_t countLocal = allocTempLocal();
  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  e.emit(IrOpcode::LoadIndirect, 0);
  e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));

  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  e.emit(pushOneForIndex(indexKind), 0);
  e.emit(indexKind == LocalInfo::ValueKind::Int32 ? IrOpcode::CmpGeI32 : IrOpcode::CmpGeI64, 0);
  const size_t skipNegJump = e.currentPosition();
  e.emit(IrOpcode::JumpIfZero, 0);

  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
  e.emit(indexKind == LocalInfo::ValueKind::Int32 ? IrOpcode::CmpLtI32 : IrOpcode::CmpLtI64, 0);
  const size_t skipOobJump = e.currentPosition();
  e.emit(IrOpcode::JumpIfZero, 0);

  const int32_t addrLocal = allocTempLocal();
  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  e.emit(pushOneForIndex(indexKind), 1);
  e.emit(addForIndex(indexKind), 0);
  e.emit(pushOneForIndex(indexKind), IrSlotBytesI32);
  e.emit(mulForIndex(indexKind), 0);
  e.emit(IrOpcode::AddI64, 0);
  e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addrLocal));

  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(addrLocal));
  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(addrLocal));
  e.emit(IrOpcode::LoadIndirect, 0);
  e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(deltaLocal));
  e.emit(isFloat ? IrOpcode::AddF32 : IrOpcode::AddI32, 0);
  e.emit(IrOpcode::StoreIndirect, 0);
  e.emit(IrOpcode::Pop, 0);

  const size_t endPos = e.currentPosition();
  patchJumpTarget(instructions, skipNegJump, static_cast<uint64_t>(static_cast<int32_t>(endPos)));
  patchJumpTarget(instructions, skipOobJump, static_cast<uint64_t>(static_cast<int32_t>(endPos)));
  okOut = true;
}

bool synthesizeComputeAndGpuHelpers(const LowerStatementsCallsStageInput &input,
                                    ComputeLowerContext &computeCtx,
                                    const FinalizeComputeFunctionMetadataFn &finalizeMetadata,
                                    std::string &errorOut) {
  (void)errorOut;
  // Synthesize GPU helper stubs, standalone `[compute]` kernels, and dispatch wrappers.
  if (computeCtx.usedGpuSync || computeCtx.usedAtomicAddF32 || computeCtx.usedAtomicAddI32 ||
      !computeCtx.kernels.empty()) {
    auto emitAtomicAddStub = [&](const char *name, bool isFloat) -> uint64_t {
      IrFunction fn;
      fn.name = name;
      fn.parameterCount = 3;
      fn.hasTypedSignature = true;
      fn.returnType = IrValueType::Void;
      const IrValueType valType = isFloat ? IrValueType::F32 : IrValueType::I32;
      fn.parameterTypes = {IrValueType::Ptr, IrValueType::I32, valType};
      fn.localTypes = {
          IrValueType::Ptr, IrValueType::I32, valType, IrValueType::I32, IrValueType::Ptr};
      fn.metadata.effectMask = EffectGpuDispatch;
      fn.metadata.capabilityMask = EffectGpuDispatch;
      fn.metadata.schedulingScope = IrSchedulingScope::Default;
      IrLowererFunctionEmitter e(fn.instructions);
      e.emit(IrOpcode::StoreLocal, 2); // delta
      e.emit(IrOpcode::StoreLocal, 1); // index
      e.emit(IrOpcode::StoreLocal, 0); // buf ptr
      e.emit(IrOpcode::LoadLocal, 0);
      e.emit(IrOpcode::LoadIndirect, 0);
      e.emit(IrOpcode::StoreLocal, 3); // count
      e.emit(IrOpcode::LoadLocal, 1);
      e.emit(IrOpcode::PushI32, 0);
      e.emit(IrOpcode::CmpGeI32, 0);
      const size_t skipNeg = fn.instructions.size();
      e.emit(IrOpcode::JumpIfZero, 0);
      e.emit(IrOpcode::LoadLocal, 1);
      e.emit(IrOpcode::LoadLocal, 3);
      e.emit(IrOpcode::CmpLtI32, 0);
      const size_t skipOob = fn.instructions.size();
      e.emit(IrOpcode::JumpIfZero, 0);
      e.emit(IrOpcode::LoadLocal, 0);
      e.emit(IrOpcode::LoadLocal, 1);
      e.emit(IrOpcode::PushI32, 1);
      e.emit(IrOpcode::AddI32, 0);
      e.emit(IrOpcode::PushI32, IrSlotBytesI32);
      e.emit(IrOpcode::MulI32, 0);
      e.emit(IrOpcode::AddI64, 0);
      e.emit(IrOpcode::StoreLocal, 4); // elem addr
      e.emit(IrOpcode::LoadLocal, 4);
      e.emit(IrOpcode::LoadLocal, 4);
      e.emit(IrOpcode::LoadIndirect, 0);
      e.emit(IrOpcode::LoadLocal, 2);
      e.emit(isFloat ? IrOpcode::AddF32 : IrOpcode::AddI32, 0);
      e.emit(IrOpcode::StoreIndirect, 0);
      e.emit(IrOpcode::Pop, 0);
      const size_t endPos = fn.instructions.size();
      fn.instructions[skipNeg].imm = static_cast<uint64_t>(static_cast<int32_t>(endPos));
      fn.instructions[skipOob].imm = static_cast<uint64_t>(static_cast<int32_t>(endPos));
      e.emit(IrOpcode::ReturnVoid, 0);
      const uint64_t idx = static_cast<uint64_t>(input.outModule->functions.size());
      input.outModule->functions.push_back(std::move(fn));
      return idx;
    };

    uint64_t gpuSyncFnIdx = 0;
    if (computeCtx.usedGpuSync) {
      IrFunction fn;
      fn.name = "/__ps_gpu_sync";
      fn.parameterCount = 1;
      fn.hasTypedSignature = true;
      fn.returnType = IrValueType::Void;
      fn.parameterTypes = {IrValueType::Ptr};
      fn.localTypes = {IrValueType::Ptr};
      fn.metadata.effectMask = EffectGpuDispatch;
      fn.metadata.capabilityMask = EffectGpuDispatch;
      fn.metadata.schedulingScope = IrSchedulingScope::Default;
      IrLowererFunctionEmitter e(fn.instructions);
      e.emit(IrOpcode::StoreLocal, 0);
      e.emit(IrOpcode::ReturnVoid, 0);
      gpuSyncFnIdx = static_cast<uint64_t>(input.outModule->functions.size());
      input.outModule->functions.push_back(std::move(fn));
    }

    std::vector<uint64_t> dispatchFnIndices(computeCtx.kernels.size(), 0);
    for (size_t k = 0; k < computeCtx.kernels.size(); ++k) {
      const RegisteredComputeKernel &kernel = computeCtx.kernels[k];
      if (!kernel.def) {
        continue;
      }

      // 1) Standalone compute kernel IrFunction for MSL translation.
      {
        *input.entryReturnsVoidStorage = true;
        *input.realCallStructReturnStorage = -1;
        input.resetDefinitionLoweringState();
        *input.function = IrFunction{};
        input.locals->clear();
        const int32_t paramCount = static_cast<int32_t>(3 + kernel.params.size());
        *input.nextLocal = paramCount;
        input.function->name = kernel.kernelFunctionName;
        input.function->parameterCount = static_cast<uint32_t>(paramCount);
        input.function->metadata.effectMask = EffectGpuDispatch;
        input.function->metadata.capabilityMask = EffectGpuDispatch;
        input.function->metadata.schedulingScope = IrSchedulingScope::Default;
        input.function->computeInfo.isCompute = true;
        input.function->computeInfo.workgroupX = kernel.workgroupX;
        input.function->computeInfo.workgroupY = kernel.workgroupY;
        input.function->computeInfo.workgroupZ = kernel.workgroupZ;
        input.function->computeInfo.params = kernel.params;

        std::vector<IrValueType> loweredParamTypes;
        loweredParamTypes.reserve(static_cast<size_t>(paramCount));
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);

        IrLowererFunctionEmitter e(input.function->instructions);
        for (int32_t p = paramCount - 1; p >= 0; --p) {
          e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(p));
        }

        LocalInfo gidInfo;
        gidInfo.kind = LocalInfo::Kind::Value;
        gidInfo.valueKind = LocalInfo::ValueKind::Int32;
        gidInfo.index = 0;
        input.locals->emplace(kGpuGlobalIdXName, gidInfo);
        gidInfo.index = 1;
        input.locals->emplace(kGpuGlobalIdYName, gidInfo);
        gidInfo.index = 2;
        input.locals->emplace(kGpuGlobalIdZName, gidInfo);

        for (size_t p = 0; p < kernel.params.size(); ++p) {
          const auto &paramDef = kernel.def->parameters[p];
          const auto &pInfo = kernel.params[p];
          LocalInfo info;
          info.index = static_cast<int32_t>(3 + p);
          info.kind = pInfo.kind == IrComputeParamKind::Buffer ? LocalInfo::Kind::Buffer
                                                               : LocalInfo::Kind::Value;
          switch (pInfo.elemType) {
          case IrValueType::F32:
            info.valueKind = LocalInfo::ValueKind::Float32;
            break;
          case IrValueType::Bool:
            info.valueKind = LocalInfo::ValueKind::Bool;
            break;
          default:
            info.valueKind = LocalInfo::ValueKind::Int32;
            break;
          }
          input.locals->emplace(paramDef.name(), info);
          loweredParamTypes.push_back(pInfo.kind == IrComputeParamKind::Buffer ? IrValueType::Ptr
                                                                               : pInfo.elemType);
        }

        {
          ScopedInsideComputeKernel insideScope(true);
          *input.sawReturn = false;
          for (const HirExprView &stmt : kernel.def->statements) {
            if (!input.emitStatement(stmt, *input.locals)) {
              return false;
            }
          }
        }
        e.emit(IrOpcode::ReturnVoid, 0);
        finalizeMetadata(*input.function, *input.locals, loweredParamTypes);
        input.outModule->functions.push_back(std::move(*input.function));
      }

      // 2) Dispatch wrapper IrFunction (CPU triple-loop fallback + Metal dispatch hook).
      {
        *input.entryReturnsVoidStorage = true;
        *input.realCallStructReturnStorage = -1;
        input.resetDefinitionLoweringState();
        *input.function = IrFunction{};
        input.locals->clear();
        const int32_t paramCount = static_cast<int32_t>(3 + kernel.params.size());
        *input.nextLocal = paramCount;
        input.function->name = kernel.dispatchFunctionName;
        input.function->parameterCount = static_cast<uint32_t>(paramCount);
        input.function->metadata.effectMask = EffectGpuDispatch;
        input.function->metadata.capabilityMask = EffectGpuDispatch;
        input.function->metadata.schedulingScope = IrSchedulingScope::Default;
        input.function->computeDispatchInfo.isDispatchWrapper = true;
        input.function->computeDispatchInfo.kernelFunctionName = kernel.kernelFunctionName;

        std::vector<IrValueType> loweredParamTypes;
        loweredParamTypes.reserve(static_cast<size_t>(paramCount));
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);
        loweredParamTypes.push_back(IrValueType::I32);

        IrLowererFunctionEmitter e(input.function->instructions);
        for (int32_t p = paramCount - 1; p >= 0; --p) {
          e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(p));
        }

        const int32_t gxLocal = 0;
        const int32_t gyLocal = 1;
        const int32_t gzLocal = 2;
        const int32_t xLocal = (*input.nextLocal)++;
        const int32_t yLocal = (*input.nextLocal)++;
        const int32_t zLocal = (*input.nextLocal)++;
        const int32_t gidXLocal = (*input.nextLocal)++;
        const int32_t gidYLocal = (*input.nextLocal)++;
        const int32_t gidZLocal = (*input.nextLocal)++;

        LocalMap dispatchLocals;
        LocalInfo gidInfo;
        gidInfo.kind = LocalInfo::Kind::Value;
        gidInfo.valueKind = LocalInfo::ValueKind::Int32;
        gidInfo.index = gidXLocal;
        dispatchLocals.emplace(kGpuGlobalIdXName, gidInfo);
        gidInfo.index = gidYLocal;
        dispatchLocals.emplace(kGpuGlobalIdYName, gidInfo);
        gidInfo.index = gidZLocal;
        dispatchLocals.emplace(kGpuGlobalIdZName, gidInfo);

        HirBuiltExpr kernelCall;
        kernelCall.setKind(HirExprKind::Call);
        kernelCall.setName(kernel.kernelPath);
        for (size_t p = 0; p < kernel.params.size(); ++p) {
          const auto &paramDef = kernel.def->parameters[p];
          const auto &pInfo = kernel.params[p];
          LocalInfo info;
          info.index = static_cast<int32_t>(3 + p);
          info.kind = pInfo.kind == IrComputeParamKind::Buffer ? LocalInfo::Kind::Buffer
                                                               : LocalInfo::Kind::Value;
          switch (pInfo.elemType) {
          case IrValueType::F32:
            info.valueKind = LocalInfo::ValueKind::Float32;
            break;
          case IrValueType::Bool:
            info.valueKind = LocalInfo::ValueKind::Bool;
            break;
          default:
            info.valueKind = LocalInfo::ValueKind::Int32;
            break;
          }
          dispatchLocals.emplace(paramDef.name(), info);
          loweredParamTypes.push_back(pInfo.kind == IrComputeParamKind::Buffer ? IrValueType::Ptr
                                                                               : pInfo.elemType);
          Expr argExpr;
          argExpr.setKind(Expr::Kind::Name);
          argExpr.setName(paramDef.name());
          kernelCall.mutableArgs().push_back(std::move(argExpr));
          kernelCall.mutableArgNames().push_back(std::nullopt);
        }

        e.emit(IrOpcode::PushI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(zLocal));
        const size_t zCheck = e.currentPosition();
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gzLocal));
        e.emit(IrOpcode::CmpLtI32, 0);
        const size_t zJumpEnd = e.currentPosition();
        e.emit(IrOpcode::JumpIfZero, 0);

        e.emit(IrOpcode::PushI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(yLocal));
        const size_t yCheck = e.currentPosition();
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gyLocal));
        e.emit(IrOpcode::CmpLtI32, 0);
        const size_t yJumpEnd = e.currentPosition();
        e.emit(IrOpcode::JumpIfZero, 0);

        e.emit(IrOpcode::PushI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(xLocal));
        const size_t xCheck = e.currentPosition();
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(gxLocal));
        e.emit(IrOpcode::CmpLtI32, 0);
        const size_t xJumpEnd = e.currentPosition();
        e.emit(IrOpcode::JumpIfZero, 0);

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidXLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidYLocal));
        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(gidZLocal));

        {
          ScopedInsideComputeKernel insideScope(false);
          ScopedInsideDispatchWrapper dispatchScope(true);
          if (!input.emitInlineDefinitionCall(kernelCall, *kernel.def, dispatchLocals, false)) {
            return false;
          }
        }

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::PushI32, 1);
        e.emit(IrOpcode::AddI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(xLocal));
        e.emit(IrOpcode::Jump, static_cast<uint64_t>(xCheck));
        patchJumpTarget(input.function->instructions,
                        xJumpEnd,
                        static_cast<uint64_t>(static_cast<int32_t>(e.currentPosition())));

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::PushI32, 1);
        e.emit(IrOpcode::AddI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(yLocal));
        e.emit(IrOpcode::Jump, static_cast<uint64_t>(yCheck));
        patchJumpTarget(input.function->instructions,
                        yJumpEnd,
                        static_cast<uint64_t>(static_cast<int32_t>(e.currentPosition())));

        e.emit(IrOpcode::LoadLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::PushI32, 1);
        e.emit(IrOpcode::AddI32, 0);
        e.emit(IrOpcode::StoreLocal, static_cast<uint64_t>(zLocal));
        e.emit(IrOpcode::Jump, static_cast<uint64_t>(zCheck));
        patchJumpTarget(input.function->instructions,
                        zJumpEnd,
                        static_cast<uint64_t>(static_cast<int32_t>(e.currentPosition())));

        e.emit(IrOpcode::ReturnVoid, 0);
        finalizeMetadata(*input.function, dispatchLocals, loweredParamTypes);
        dispatchFnIndices[k] = static_cast<uint64_t>(input.outModule->functions.size());
        input.outModule->functions.push_back(std::move(*input.function));
      }
    }

    uint64_t atomicAddF32FnIdx = 0;
    if (computeCtx.usedAtomicAddF32) {
      atomicAddF32FnIdx = emitAtomicAddStub("/__ps_gpu_atomic_add_f32", true);
    }
    uint64_t atomicAddI32FnIdx = 0;
    if (computeCtx.usedAtomicAddI32) {
      atomicAddI32FnIdx = emitAtomicAddStub("/__ps_gpu_atomic_add_i32", false);
    }

    // Patch real-call reservation tags inside newly synthesized compute functions too,
    // since they were lowered after the initial real-call fixup pass.
    // (Note: save original baseFunctionIndex above and avoid double-patching!)
    if (input.realCallEligibleOrder != nullptr && !input.realCallEligibleOrder->empty() &&
        input.realCallReservationIndex != nullptr) {
      for (IrFunction &fn : input.outModule->functions) {
        if (!fn.computeInfo.isCompute && !fn.computeDispatchInfo.isDispatchWrapper) {
          continue;
        }
        for (IrInstruction &inst : fn.instructions) {
          if (irOperandClass(inst.op) != IrOperandClass::Function) {
            continue;
          }
          if ((inst.imm >> 32) == 1ull) {
            const uint64_t reservationIndex = inst.imm & 0xFFFFFFFFull;
            if (reservationIndex < input.realCallEligibleOrder->size()) {
              const std::string &targetName = (*input.realCallEligibleOrder)[reservationIndex];
              for (size_t fi = 0; fi < input.outModule->functions.size(); ++fi) {
                if (input.outModule->functions[fi].name == targetName) {
                  inst.imm = static_cast<uint64_t>(fi);
                  break;
                }
              }
            }
          }
        }
      }
    }

    // Patch all GPU placeholder CallVoid instructions.
    for (IrFunction &fn : input.outModule->functions) {
      for (IrInstruction &inst : fn.instructions) {
        if (irOperandClass(inst.op) != IrOperandClass::Function) {
          continue;
        }
        const uint64_t tag = inst.imm >> 32;
        if (tag == GpuSyncCallTag) {
          inst.imm = gpuSyncFnIdx;
        } else if (tag == GpuAtomicAddF32CallTag) {
          inst.imm = atomicAddF32FnIdx;
        } else if (tag == GpuAtomicAddI32CallTag) {
          inst.imm = atomicAddI32FnIdx;
        } else if (tag == GpuDispatchCallTag) {
          const uint64_t kernelId = inst.imm & 0xFFFFFFFFull;
          if (kernelId < dispatchFnIndices.size()) {
            inst.imm = dispatchFnIndices[static_cast<size_t>(kernelId)];
          }
        }
      }
    }
  }

  return true;
}

} // namespace primec::ir_lowerer
