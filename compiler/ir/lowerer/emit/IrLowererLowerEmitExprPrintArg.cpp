#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirBindingTypes.h"
#include "core/IrLowererHirExprView.h"
#include "emit/IrLowererLowerEmitExprPrintArg.h"

#include "access/IrLowererCountAccessHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "strings/IrLowererStringLiteralHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

bool emitPrintArgImpl(LowerSetupStageState &setupStageIn,
                      LowerReturnEmitStageState &stateOutIn,
                      const CallResolutionAdapters &callResolutionAdaptersIn,
                      const HirExprView &arg,
                      const LocalMap &localsIn,
                      const PrintBuiltin &builtin,
                      std::string &error) {
  IrFunction &function = setupStageIn.function;
  const ExprStringFn &resolveExprPath = callResolutionAdaptersIn.resolveExprPath;
  const auto &inferExprKind = setupStageIn.inferenceSetupBootstrap.inferExprKind;
  const auto &allocTempLocal = stateOutIn.allocTempLocal;
  const auto &emitExpr = stateOutIn.emitExpr;
  const auto &internString =
      setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup.stringLiteralHelpers.internString;
  const auto &emitArrayIndexOutOfBounds =
      setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup.runtimeErrorEmitters
          .emitArrayIndexOutOfBounds;
  const bool &hasEntryArgs = setupStageIn.setupLocalsOrchestration.entryCountAccessSetup.hasEntryArgs;
  const std::string &entryArgsName = setupStageIn.setupLocalsOrchestration.entryCountAccessSetup.entryArgsName;
  const auto &isEntryArgsName =
      setupStageIn.setupLocalsOrchestration.entryCountAccessSetup.classifiers.isEntryArgsName;

  uint64_t flags = encodePrintFlags(builtin.newline, builtin.target == PrintTarget::Err);
  auto isEntryArgsPrintTarget = [&](const HirExprView &target) {
    if (isEntryArgsName(target, localsIn)) {
      return true;
    }
    if (!hasEntryArgs || !hasHirPublishedFacts() || target.kind() != HirExprKind::Name ||
        target.name() != entryArgsName) {
      return false;
    }
    std::string factName;
    std::string factSiteKind;
    std::string factTypeText;
    if (!findHirBindingFactSite(target, factName, factSiteKind, factTypeText)) {
      return false;
    }
    return factName == entryArgsName && factTypeText == "array<string>" &&
           (factSiteKind == "parameter" || factSiteKind == "parameter-reference");
  };
  if (arg.kind() == HirExprKind::Call) {
    std::string accessName;
    const bool isBuiltinAccess =
        getBuiltinArrayAccessName(arg, accessName) ||
        ([&]() {
          const std::string resolvedAccessPath = resolveExprPath(arg);
          if (resolvedAccessPath == "/at") {
            accessName = "at";
            return true;
          }
          if (resolvedAccessPath == "/at_unsafe") {
            accessName = "at_unsafe";
            return true;
          }
          return false;
        })();
    if (isBuiltinAccess) {
      if (arg.args().size() != 2) {
        error = accessName + " requires exactly two arguments";
        return false;
      }
      if (isEntryArgsPrintTarget(arg.args().front())) {
        LocalInfo::ValueKind indexKind = LocalInfo::ValueKind::Unknown;
        if (!resolveValidatedAccessIndexKind(
                arg.args()[1], localsIn, accessName, inferExprKind, indexKind, error)) {
          return false;
        }

        const int32_t indexLocal = allocTempLocal();
        if (!emitExpr(arg.args()[1], localsIn)) {
          return false;
        }
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));

        if (accessName == "at") {
          if ((indexKind != LocalInfo::ValueKind::UInt64 && indexKind != LocalInfo::ValueKind::UInt8)) {
            IrLowererFunctionEmitter(function.instructions)
                .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
            IrLowererFunctionEmitter(function.instructions).emit(pushZeroForIndex(indexKind), 0);
            IrLowererFunctionEmitter(function.instructions).emit(cmpLtForIndex(indexKind), 0);
            size_t jumpNonNegative =
                IrLowererFunctionEmitter(function.instructions).currentPosition();
            IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
            emitArrayIndexOutOfBounds();
            size_t nonNegativeIndex =
                IrLowererFunctionEmitter(function.instructions).currentPosition();
            patchJumpTarget(function,
                            jumpNonNegative,
                            static_cast<uint64_t>(static_cast<int32_t>(nonNegativeIndex)));
          }

          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushArgc, 0);
          IrLowererFunctionEmitter(function.instructions).emit(cmpGeForIndex(indexKind), 0);
          size_t jumpInRange = IrLowererFunctionEmitter(function.instructions).currentPosition();
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
          emitArrayIndexOutOfBounds();
          size_t inRangeIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
          patchJumpTarget(
              function, jumpInRange, static_cast<uint64_t>(static_cast<int32_t>(inRangeIndex)));
        }

        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
        IrOpcode printOp = (accessName == "at_unsafe") ? IrOpcode::PrintArgvUnsafe : IrOpcode::PrintArgv;
        IrLowererFunctionEmitter(function.instructions).emit(printOp, flags);
        return true;
      }
    }
  }
  if (arg.kind() == HirExprKind::StringLiteral) {
    std::string decoded;
    if (!ir_lowerer::parseLowererStringLiteral(arg.stringValue(), decoded, error)) {
      return false;
    }
    int32_t index = internString(decoded);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::PrintString, encodePrintStringImm(static_cast<uint64_t>(index), flags));
    return true;
  }
  if (arg.kind() == HirExprKind::Name) {
    auto it = localsIn.find(arg.name());
    if (it == localsIn.end()) {
      error = "native backend does not know identifier: " + arg.name();
      return false;
    }
    const LocalInfo::ValueKind printNameKind = inferExprKind(arg, localsIn);
    if ((printNameKind == LocalInfo::ValueKind::Unknown ||
         printNameKind == LocalInfo::ValueKind::String) &&
        it->second.valueKind == LocalInfo::ValueKind::String) {
      if (it->second.stringSource == LocalInfo::StringSource::TableIndex) {
        if (it->second.stringIndex < 0) {
          error = "native backend missing string data for: " + arg.name();
          return false;
        }
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::PrintString,
                  encodePrintStringImm(static_cast<uint64_t>(it->second.stringIndex), flags));
        return true;
      }
      if (it->second.stringSource == LocalInfo::StringSource::ArgvIndex) {
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
        IrOpcode printOp = it->second.argvChecked ? IrOpcode::PrintArgv : IrOpcode::PrintArgvUnsafe;
        IrLowererFunctionEmitter(function.instructions).emit(printOp, flags);
        return true;
      }
      if (it->second.stringSource == LocalInfo::StringSource::RuntimeIndex) {
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PrintStringDynamic, flags);
        return true;
      }
    }
  }
  if (!emitExpr(arg, localsIn)) {
    return false;
  }
  LocalInfo::ValueKind kind = inferExprKind(arg, localsIn);
  if (kind == LocalInfo::ValueKind::String) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PrintStringDynamic, flags);
    return true;
  }
  if (kind == LocalInfo::ValueKind::Int64) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PrintI64, flags);
    return true;
  }
  if ((kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8)) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PrintU64, flags);
    return true;
  }
  if (kind == LocalInfo::ValueKind::Int32 || kind == LocalInfo::ValueKind::Bool) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PrintI32, flags);
    return true;
  }
  if (arg.kind() == HirExprKind::Call) {
    const size_t slashPos = arg.name().find_last_of('/');
    const std::string whyLeaf =
        slashPos == std::string::npos ? arg.name() : arg.name().substr(slashPos + 1);
    if (whyLeaf == "why") {
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PrintStringDynamic, flags);
      return true;
    }
  }
  error = builtin.name + " requires an integer/bool or string literal/binding argument";
  return false;
}

} // namespace primec::ir_lowerer
