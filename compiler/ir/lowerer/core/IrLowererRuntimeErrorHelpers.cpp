#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "core/IrLowererHirExprView.h"
#include "strings/IrLowererStringPushMarks.h"

#include "core/IrLowererHelpers.h"

#include <cerrno>
#include <unordered_set>
#include <vector>

namespace primec::ir_lowerer {

namespace {
// Lowering runs on one thread per program; the flag is per thread so concurrent compiles do not share it.
thread_local bool runtimeErrorsTrap = false;
thread_local bool runtimeErrorsPrint = true;
thread_local bool runtimeErrorsInCallScope = false;
thread_local bool faultThatDoesNotEndProgram = false;

void emitRuntimeError(IrFunction &function, const std::string &message, const InternRuntimeErrorStringFn &internString) {
  if (runtimeErrorsPrint) {
    uint64_t flags = encodePrintFlags(true, true);
    int32_t msgIndex = internString(message);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::PrintString, encodePrintStringImm(static_cast<uint64_t>(msgIndex), flags));
  }
  RuntimeErrorsTrapScope::emitExitWithCodeThree(function);
}
} // namespace

void RuntimeErrorsTrapScope::emitExitWithCodeThree(IrFunction &function) {
  if (runtimeErrorsTrap) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Trap, 3);
    return;
  }
  if (runtimeErrorsInCallScope) {
    faultThatDoesNotEndProgram = true;
  }
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 3);
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::ReturnI32, 0);
}

RuntimeErrorsTrapScope::RuntimeErrorsTrapScope(bool trap)
    : saved_(runtimeErrorsTrap), savedInCallScope_(runtimeErrorsInCallScope),
      savedFault_(faultThatDoesNotEndProgram) {
  runtimeErrorsTrap = trap;
  runtimeErrorsInCallScope = true;
  faultThatDoesNotEndProgram = false;
}

RuntimeErrorsTrapScope::~RuntimeErrorsTrapScope() {
  runtimeErrorsTrap = saved_;
  runtimeErrorsInCallScope = savedInCallScope_;
  faultThatDoesNotEndProgram = faultThatDoesNotEndProgram || savedFault_;
}

bool RuntimeErrorsTrapScope::takeFaultThatDoesNotEndProgram() {
  const bool faulted = faultThatDoesNotEndProgram;
  faultThatDoesNotEndProgram = false;
  return faulted;
}

RuntimeErrorMessagesScope::RuntimeErrorMessagesScope(bool print) : saved_(runtimeErrorsPrint) {
  runtimeErrorsPrint = print;
}

RuntimeErrorMessagesScope::~RuntimeErrorMessagesScope() {
  runtimeErrorsPrint = saved_;
}

RuntimeErrorAndStringLiteralSetup makeRuntimeErrorAndStringLiteralSetup(
    std::vector<std::string> &stringTable, IrFunction &function, std::string &error) {
  RuntimeErrorAndStringLiteralSetup setup{};
  setup.stringLiteralHelpers = makeStringLiteralHelperContext(stringTable, error);
  setup.runtimeErrorEmitters = makeRuntimeErrorEmitters(function, setup.stringLiteralHelpers.internString);
  return setup;
}

RuntimeErrorEmitters makeRuntimeErrorEmitters(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  RuntimeErrorEmitters emitters;
  emitters.emitArrayIndexOutOfBounds = makeEmitArrayIndexOutOfBounds(function, internString);
  emitters.emitPointerIndexOutOfBounds = makeEmitPointerIndexOutOfBounds(function, internString);
  emitters.emitStringIndexOutOfBounds = makeEmitStringIndexOutOfBounds(function, internString);
  emitters.emitMapKeyNotFound = makeEmitMapKeyNotFound(function, internString);
  emitters.emitVectorIndexOutOfBounds = makeEmitVectorIndexOutOfBounds(function, internString);
  emitters.emitVectorPopOnEmpty = makeEmitVectorPopOnEmpty(function, internString);
  emitters.emitVectorCapacityExceeded = makeEmitVectorCapacityExceeded(function, internString);
  emitters.emitVectorReserveNegative = makeEmitVectorReserveNegative(function, internString);
  emitters.emitVectorReserveExceeded = makeEmitVectorReserveExceeded(function, internString);
  emitters.emitLoopCountNegative = makeEmitLoopCountNegative(function, internString);
  emitters.emitPowNegativeExponent = makeEmitPowNegativeExponent(function, internString);
  return emitters;
}

ActionFn makeEmitArrayIndexOutOfBounds(IrFunction &function,
                                                 const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitArrayIndexOutOfBounds(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitPointerIndexOutOfBounds(IrFunction &function,
                                                   const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitPointerIndexOutOfBounds(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitStringIndexOutOfBounds(IrFunction &function,
                                                  const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitStringIndexOutOfBounds(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitMapKeyNotFound(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitMapKeyNotFound(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitVectorIndexOutOfBounds(IrFunction &function,
                                                  const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitVectorIndexOutOfBounds(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitVectorPopOnEmpty(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitVectorPopOnEmpty(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitVectorCapacityExceeded(IrFunction &function,
                                                  const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitVectorCapacityExceeded(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitVectorReserveNegative(IrFunction &function,
                                                 const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitVectorReserveNegative(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitVectorReserveExceeded(IrFunction &function,
                                                 const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitVectorReserveExceeded(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitLoopCountNegative(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitLoopCountNegative(*functionPtr, internStringFn);
  };
}

ActionFn makeEmitPowNegativeExponent(IrFunction &function,
                                               const InternRuntimeErrorStringFn &internString) {
  auto *functionPtr = &function;
  auto internStringFn = internString;
  return [functionPtr, internStringFn]() {
    emitPowNegativeExponent(*functionPtr, internStringFn);
  };
}

void emitArrayIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "array index out of bounds", internString);
}

void emitPointerIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "pointer index out of bounds", internString);
}

void emitStringIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "string index out of bounds", internString);
}

void emitMapKeyNotFound(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "map key not found", internString);
}

void emitVectorIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "container index out of bounds", internString);
}

void emitSendOnClosedChannel(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "send on a closed channel", internString);
}

void emitVectorPopOnEmpty(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "container empty", internString);
}

void emitVectorCapacityExceeded(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, vectorPushAllocationFailedMessage(), internString);
}

void emitVectorReserveNegative(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "vector reserve expects non-negative capacity", internString);
}

void emitVectorReserveExceeded(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, vectorReserveAllocationFailedMessage(), internString);
}

void emitLoopCountNegative(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "loop count must be non-negative", internString);
}

void emitPowNegativeExponent(IrFunction &function, const InternRuntimeErrorStringFn &internString) {
  emitRuntimeError(function, "pow exponent must be non-negative", internString);
}

void emitFileErrorWhy(IrFunction &function, int32_t errorLocal, const InternRuntimeErrorStringFn &internString) {
  struct FileErrorMapping {
    int code;
    const char *name;
  };

  std::vector<FileErrorMapping> mappings;
#ifdef EACCES
  mappings.push_back({EACCES, "EACCES"});
#endif
#ifdef ENOENT
  mappings.push_back({ENOENT, "ENOENT"});
#endif
#ifdef EEXIST
  mappings.push_back({EEXIST, "EEXIST"});
#endif
#ifdef ENOTDIR
  mappings.push_back({ENOTDIR, "ENOTDIR"});
#endif
#ifdef EISDIR
  mappings.push_back({EISDIR, "EISDIR"});
#endif
#ifdef EINVAL
  mappings.push_back({EINVAL, "EINVAL"});
#endif
#ifdef EIO
  mappings.push_back({EIO, "EIO"});
#endif
#ifdef EBADF
  mappings.push_back({EBADF, "EBADF"});
#endif
#ifdef EPERM
  mappings.push_back({EPERM, "EPERM"});
#endif
#ifdef ENOSPC
  mappings.push_back({ENOSPC, "ENOSPC"});
#endif
#ifdef EROFS
  mappings.push_back({EROFS, "EROFS"});
#endif
#ifdef EPIPE
  mappings.push_back({EPIPE, "EPIPE"});
#endif

  auto emitMatch = [&](uint64_t code, int32_t stringIndex, std::vector<size_t> &jumpToEnd) {
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal));
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, code);
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CmpEqI64, 0);
    size_t jumpNext = IrLowererFunctionEmitter(function.instructions).currentPosition();
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
    IrLowererFunctionEmitter(function.instructions)
        .emit(stringLiteralPushOp(IrOpcode::PushI64), static_cast<uint64_t>(stringIndex));
    size_t jumpEnd = IrLowererFunctionEmitter(function.instructions).currentPosition();
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Jump, 0);
    size_t nextIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
    patchJumpTarget(function, jumpNext, static_cast<uint64_t>(static_cast<int32_t>(nextIndex)));
    jumpToEnd.push_back(jumpEnd);
  };

  std::vector<size_t> jumpToEnd;
  const int32_t emptyIndex = internString("");
  emitMatch(0, emptyIndex, jumpToEnd);
  const int32_t eofIndex = internString("EOF");
  emitMatch(FileReadEofCode, eofIndex, jumpToEnd);
  std::unordered_set<int> seen;
  for (const auto &mapping : mappings) {
    if (mapping.code == 0 || !seen.insert(mapping.code).second) {
      continue;
    }
    const int32_t stringIndex = internString(mapping.name);
    emitMatch(static_cast<uint64_t>(mapping.code), stringIndex, jumpToEnd);
  }
  const int32_t unknownIndex = internString("Unknown file error");
  IrLowererFunctionEmitter(function.instructions)
      .emit(stringLiteralPushOp(IrOpcode::PushI64), static_cast<uint64_t>(unknownIndex));
  const size_t endIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
  for (size_t jumpIndex : jumpToEnd) {
    patchJumpTarget(function, jumpIndex, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
  }
}

FileErrorWhyCallEmitResult
tryEmitFileErrorWhyCall(const HirExprView &expr,
                        const LocalMap &localsIn,
                        const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
                        const std::function<int32_t()> &allocTempLocal,
                        const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
                        const std::function<void(int32_t)> &emitFileErrorWhyFn,
                        std::string &error) {
  auto resolveDirectCallPath = [&]() {
    if (!expr.name().empty() && expr.name().front() == '/') {
      return expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      std::string scoped = expr.namespacePrefix();
      if (!scoped.empty() && scoped.front() != '/') {
        scoped.insert(scoped.begin(), '/');
      }
      return scoped + "/" + expr.name();
    }
    return expr.name();
  };
  auto resolveScopedExprPath = [](const HirExprView &candidate) {
    if (!candidate.name().empty() && candidate.name().front() == '/') {
      return candidate.name();
    }
    if (!candidate.namespacePrefix().empty()) {
      std::string scoped = candidate.namespacePrefix();
      if (!scoped.empty() && scoped.front() != '/') {
        scoped.insert(scoped.begin(), '/');
      }
      return scoped + "/" + candidate.name();
    }
    return candidate.name();
  };
  auto resolveBuiltinAccessName = [&](const HirExprView &candidate, std::string &accessNameOut) {
    if (getBuiltinArrayAccessName(candidate, accessNameOut)) {
      return true;
    }
    const std::string resolvedPath = resolveScopedExprPath(candidate);
    if (resolvedPath == "/at" || resolvedPath == "at") {
      accessNameOut = "at";
      return true;
    }
    if (resolvedPath == "/at_unsafe" || resolvedPath == "at_unsafe") {
      accessNameOut = "at_unsafe";
      return true;
    }
    return false;
  };
  auto requireFileErrorWhyEmitter = [&]() {
    if (emitFileErrorWhyFn) {
      return true;
    }
    error = "FileError.why emitter is unavailable";
    return false;
  };

  if (!expr.isMethodCall && resolveDirectCallPath() == "/file_error/why") {
    if (expr.args().size() != 1) {
      error = "FileError.why requires exactly one argument";
      return FileErrorWhyCallEmitResult::Error;
    }
    if (!requireFileErrorWhyEmitter()) {
      return FileErrorWhyCallEmitResult::Error;
    }
    if (!emitExpr(expr.args().front(), localsIn)) {
      return FileErrorWhyCallEmitResult::Error;
    }
    const int32_t errorLocal = allocTempLocal();
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
    emitFileErrorWhyFn(errorLocal);
    return FileErrorWhyCallEmitResult::Emitted;
  }

  if (expr.isMethodCall && expr.name() == "why" && !expr.args().empty() &&
      expr.args().front().kind() == HirExprKind::Name) {
    const std::string receiverPath = resolveScopedExprPath(expr.args().front());
    if (receiverPath == "FileError" || receiverPath == "/std/file/FileError") {
      if (expr.args().size() != 2) {
        error = "FileError.why requires exactly one argument";
        return FileErrorWhyCallEmitResult::Error;
      }
      if (!requireFileErrorWhyEmitter()) {
        return FileErrorWhyCallEmitResult::Error;
      }
      if (!emitExpr(expr.args()[1], localsIn)) {
        return FileErrorWhyCallEmitResult::Error;
      }
      const int32_t errorLocal = allocTempLocal();
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
      emitFileErrorWhyFn(errorLocal);
      return FileErrorWhyCallEmitResult::Emitted;
    }
  }

  if (expr.isMethodCall && expr.name() == "why" && expr.args().size() == 1 &&
      expr.args().front().kind() == HirExprKind::Name) {
    auto it = localsIn.find(expr.args().front().name());
    if (it != localsIn.end() && it->second.isFileError) {
      if (!requireFileErrorWhyEmitter()) {
        return FileErrorWhyCallEmitResult::Error;
      }
      if (it->second.kind == LocalInfo::Kind::Reference || it->second.kind == LocalInfo::Kind::Pointer) {
        emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
        emitInstruction(IrOpcode::LoadIndirect, 0);
        const int32_t errorLocal = allocTempLocal();
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
        emitFileErrorWhyFn(errorLocal);
        return FileErrorWhyCallEmitResult::Emitted;
      }
      emitFileErrorWhyFn(it->second.index);
      return FileErrorWhyCallEmitResult::Emitted;
    }
  }

  if (expr.isMethodCall && expr.name() == "why" && expr.args().size() == 1 &&
      expr.args().front().kind() == HirExprKind::Call) {
    const HirExprView receiver = expr.args().front();
    std::string accessName;
    if (resolveBuiltinAccessName(receiver, accessName) && receiver.args().size() == 2 &&
        receiver.args().front().kind() == HirExprKind::Name) {
      auto it = localsIn.find(receiver.args().front().name());
      if (it != localsIn.end() && it->second.isArgsPack && it->second.isFileError &&
          (it->second.argsPackElementKind == LocalInfo::Kind::Value ||
           it->second.argsPackElementKind == LocalInfo::Kind::Reference ||
           it->second.argsPackElementKind == LocalInfo::Kind::Pointer)) {
        if (!requireFileErrorWhyEmitter()) {
          return FileErrorWhyCallEmitResult::Error;
        }
        HirBuiltExpr valueExpr = receiver.toExpr();
        if (it->second.argsPackElementKind != LocalInfo::Kind::Value) {
          valueExpr.setKind(HirExprKind::Call);
          valueExpr.setName("dereference");
          valueExpr.mutableArgs() = {receiver.toExpr()};
          valueExpr.mutableArgNames() = {std::nullopt};
        }
        if (!emitExpr(valueExpr, localsIn)) {
          return FileErrorWhyCallEmitResult::Error;
        }
        const int32_t errorLocal = allocTempLocal();
        emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
        emitFileErrorWhyFn(errorLocal);
        return FileErrorWhyCallEmitResult::Emitted;
      }
    }
    if (isSimpleCallName(receiver, "dereference") && receiver.args().size() == 1) {
      const HirExprView target = receiver.args().front();
      if (target.kind() == HirExprKind::Call && resolveBuiltinAccessName(target, accessName) &&
          target.args().size() == 2 && target.args().front().kind() == HirExprKind::Name) {
        auto it = localsIn.find(target.args().front().name());
        if (it != localsIn.end() && it->second.isArgsPack && it->second.isFileError &&
            (it->second.argsPackElementKind == LocalInfo::Kind::Reference ||
             it->second.argsPackElementKind == LocalInfo::Kind::Pointer)) {
          if (!requireFileErrorWhyEmitter()) {
            return FileErrorWhyCallEmitResult::Error;
          }
          if (!emitExpr(receiver, localsIn)) {
            return FileErrorWhyCallEmitResult::Error;
          }
          const int32_t errorLocal = allocTempLocal();
          emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
          emitFileErrorWhyFn(errorLocal);
          return FileErrorWhyCallEmitResult::Emitted;
        }
      }
    }
  }

  return FileErrorWhyCallEmitResult::NotHandled;
}

} // namespace primec::ir_lowerer
