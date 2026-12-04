#include "IrLowererLowerInlineCalls.h"
#include "IrLowererFunctionAddress.h"
#include "primec/ir_lowerer/IrLowererStringPushMarks.h"
#include "IrLowererCollectionRecordShapes.h"
#include "IrLowererCountAccessClassifiers.h"
#include "IrLowererLowerSumHelpers.h"
#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererInlineCallContextHelpers.h"
#include "primec/ir_lowerer/IrLowererInlineParamHelpers.h"
#include "primec/ir_lowerer/IrLowererInlineStructArgHelpers.h"
#include "primec/ir_lowerer/IrLowererLowerInlineCallActiveContextStep.h"
#include "primec/ir_lowerer/IrLowererLowerInlineCallCleanupStep.h"
#include "primec/ir_lowerer/IrLowererLowerInlineCallContextSetupStep.h"
#include "primec/ir_lowerer/IrLowererLowerInlineCallGpuLocalsStep.h"
#include "primec/ir_lowerer/IrLowererLowerInlineCallReturnValueStep.h"
#include "primec/ir_lowerer/IrLowererLowerInlineCallStatementStep.h"
#include "IrLowererRecursionAnalysis.h"
#include "IrLowererRequirementContractHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererStructLayoutHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"
#include "IrLowererVectorRecordLayoutHelpers.h"
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "primec/ir_lowerer/IrLowererLocalDebugNames.h"
#include "primec/support/SourceLocationMapper.h"

#include <limits>
#include <optional>

namespace primec::ir_lowerer {
bool emitInlineDefinitionCallImpl(
    LowerSetupStageState &setupStage,
    LowerReturnEmitStageState &stateOut,
    const CallResolutionAdapters &callResolutionAdapters,
    DiagnosticSinkReport *diagnosticInfo,
    OnErrorByDefinition *onErrorByDefPtr,
    const Expr &callExpr,
    const Definition &callee,
    const LocalMap &callerLocals,
    bool requireValue,
    std::string &error) {
    using InlineContext = LowerReturnEmitInlineContext;
    DiagnosticSink diagnosticSink(diagnosticInfo);
    auto captureLoweringDiagnosticPrimarySpan = [&](const Expr &expr) {
      if (expr.sourceLine <= 0 || expr.sourceColumn <= 0) {
        return;
      }
      DiagnosticSpan span;
      span.line = expr.sourceLine;
      span.column = expr.sourceColumn;
      span.endLine = expr.sourceLine;
      span.endColumn = expr.sourceColumn;
      if (setupStage.expandedSource != nullptr) {
        span = mapDiagnosticSpanToSourceUnit(*setupStage.expandedSource, span);
      }
      diagnosticSink.capturePrimarySpanIfUnset(span);
    };

    OnErrorByDefinition &onErrorByDef = *onErrorByDefPtr;
    auto *&activeInlineContext = stateOut.activeInlineContext;
    auto &inlineStack = stateOut.inlineStack;
    auto &function = setupStage.function;
    auto &nextLocal = setupStage.nextLocal;
    auto &structNames = setupStage.structNames;
    auto &fileScopeStack = setupStage.fileScopeStack;
    auto &currentOnError = setupStage.currentOnError;
    auto &currentReturnResult = setupStage.currentReturnResult;
    auto &realCallReservationIndex = setupStage.realCallReservationIndex;
    auto &setupLocalsOrchestration = setupStage.setupLocalsOrchestration;
    const auto &runtimeErrorAndStringLiteralSetup =
        setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup;
    const auto &stringLiteralHelpers = runtimeErrorAndStringLiteralSetup.stringLiteralHelpers;
    auto &internString = stringLiteralHelpers.internString;
    auto &resolveStringTableTarget = stringLiteralHelpers.resolveStringTableTarget;
    const auto &runtimeErrorEmitters = runtimeErrorAndStringLiteralSetup.runtimeErrorEmitters;
    auto &emitArrayIndexOutOfBounds = runtimeErrorEmitters.emitArrayIndexOutOfBounds;
    const auto &bindingTypeAdapters = setupLocalsOrchestration.bindingTypeAdapters;
    auto &isBindingMutable = bindingTypeAdapters.isBindingMutable;
    auto &setReferenceArrayInfo = bindingTypeAdapters.setReferenceArrayInfo;
    auto &bindingKind = bindingTypeAdapters.bindingKind;
    auto &hasExplicitBindingTypeTransform = stateOut.hasExplicitBindingTypeTransform;
    auto &isStringBinding = bindingTypeAdapters.isStringBinding;
    auto &isFileErrorBinding = bindingTypeAdapters.isFileErrorBinding;
    auto &bindingValueKind = bindingTypeAdapters.bindingValueKind;
    const auto &structArrayInfoAdapters = setupLocalsOrchestration.structArrayInfoAdapters;
    auto &applyStructArrayInfo = structArrayInfoAdapters.applyStructArrayInfo;
    auto &applyStructValueInfo = setupLocalsOrchestration.applyStructValueInfo;
    auto &getReturnInfo = setupStage.inferenceSetupBootstrap.getReturnInfo;
    auto &resolveMethodCallDefinition = setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition;
    auto &inferExprKind = setupStage.inferenceSetupBootstrap.inferExprKind;
    auto &appendInstructionSourceRange = stateOut.appendInstructionSourceRange;
    auto &pushFileScope = stateOut.pushFileScope;
    auto &popFileScope = stateOut.popFileScope;
    const auto &structSlotResolutionAdapters = setupLocalsOrchestration.structSlotResolutionAdapters;
    auto &resolveStructSlotLayout = structSlotResolutionAdapters.resolveStructSlotLayout;
    const auto &uninitializedResolutionAdapters = setupLocalsOrchestration.uninitializedResolutionAdapters;
    auto &inferStructExprPath = uninitializedResolutionAdapters.inferStructExprPath;
    auto &emitExpr = stateOut.emitExpr;
    auto &emitStatement = stateOut.emitStatement;
    auto &emitStringValueForCall = stateOut.emitStringValueForCall;
    auto &allocTempLocal = stateOut.allocTempLocal;
    auto &resolveDefinitionCall = stateOut.resolveDefinitionCall;
    const auto &structTypeResolutionAdapters =
        setupLocalsOrchestration.setupTypeAndStructTypeAdapters.structTypeResolutionAdapters;
    auto &resolveStructTypeName = structTypeResolutionAdapters.resolveStructTypeName;
    auto &emitStructCopySlots = stateOut.emitStructCopySlots;
    auto &emitFileScopeCleanup = stateOut.emitFileScopeCleanup;
    // TODO-4747 Phase 1: definitions statically identified as safe for real
    // (non-inlined) Call/CallVoid emission - see
    // computeRealCallEligibleDefinitionPaths - are redirected here instead of
    // falling through to the inline path below. `imm` is a placeholder
    // ((1<<32)|reservationIndex, unambiguous since real function counts never
    // approach 2^32) rewritten to the callee's final module.functions index by
    // a fixup pass once every reserved function has been appended (mutual
    // recursion means the callee's final index isn't known yet here, and may
    // not even be known when the *caller* is fully lowered, if the caller
    // comes first in reservation order). Arguments are resolved to callee
    // parameter order via the same buildInlineCallOrderedArguments the inline
    // path below uses (so named arguments and callee-side defaults work
    // identically here - a naive left-to-right walk of callExpr.args would
    // silently mis-order or drop them), then evaluated via the ordinary
    // emitExpr path and left on the shared operand stack - the callee's own
    // prologue is responsible for popping them into its locals, matching the
    // calling convention already used by every existing Call/CallVoid site.
    // Host definitions ([host] f(...) {}) lower to CallHost: arguments on the
    // stack, import index in imm. The import table lives on the module.
    if (isFunctionAddressDefinition(callee)) {
      return lowerFunctionAddressCall(callee, setupStage, function.instructions, requireValue, error);
    }
    if (isHostDefinition(callee) && isAtomicIntrinsicHostPath(callee.fullPath)) {
      // An atomic operation of /std/sync: the cell address and the values on the stack, then one Atomic* opcode
      // whose imm is the width (docs/spec/vm-design.md, Atomics).
      std::string_view operation = std::string_view(callee.fullPath)
                                       .substr(std::string_view("/std/sync/__psatomic_").size());
      uint64_t width = 0;
      if (operation.ends_with("_i32")) {
        width = 32;
      } else if (operation.ends_with("_i64")) {
        width = 64;
      }
      if (width != 0) {
        operation.remove_suffix(4);
      }
      std::optional<IrOpcode> opcode;
      size_t operandCount = 0;
      if (operation == "load") {
        opcode = IrOpcode::AtomicLoad;
        operandCount = 1;
      } else if (operation == "store") {
        opcode = IrOpcode::AtomicStore;
        operandCount = 2;
      } else if (operation == "add") {
        opcode = IrOpcode::AtomicAdd;
        operandCount = 2;
      } else if (operation == "exchange") {
        opcode = IrOpcode::AtomicExchange;
        operandCount = 2;
      } else if (operation == "compare_exchange") {
        opcode = IrOpcode::AtomicCompareExchange;
        operandCount = 3;
      }
      if (width == 0 || !opcode.has_value()) {
        error = "unknown atomic operation: " + callee.fullPath;
        return false;
      }
      std::vector<Expr> atomicParams;
      std::vector<const Expr *> atomicOrderedArgs;
      std::vector<const Expr *> atomicPackedArgs;
      size_t atomicPackedParamIndex = 0;
      if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                       callee,
                                                       structNames,
                                                       callerLocals,
                                                       atomicParams,
                                                       atomicOrderedArgs,
                                                       atomicPackedArgs,
                                                       atomicPackedParamIndex,
                                                       error)) {
        return false;
      }
      if (!atomicPackedArgs.empty() || atomicOrderedArgs.size() != operandCount ||
          callee.parameters.size() != operandCount) {
        error = "atomic operation argument mismatch for " + callee.fullPath;
        return false;
      }
      for (const Expr *argExpr : atomicOrderedArgs) {
        if (argExpr == nullptr) {
          error = "internal error: missing argument for atomic operation " + callee.fullPath;
          return false;
        }
        if (!emitExpr(*argExpr, callerLocals)) {
          return false;
        }
      }
      function.instructions.push_back({*opcode, width});
      if (!requireValue && *opcode != IrOpcode::AtomicStore) {
        function.instructions.push_back({IrOpcode::Pop, 0});
      }
      return true;
    }
    if (isHostDefinition(callee) && isMutexIntrinsicHostPath(callee.fullPath)) {
      // A lock operation of a /std/sync Mutex: the lock slot address on the stack, then MutexLock or MutexUnlock
      // (docs/spec/vm-design.md, Mutexes).
      const std::string_view operation =
          std::string_view(callee.fullPath).substr(std::string_view("/std/sync/__psmutex_").size());
      std::optional<IrOpcode> opcode;
      if (operation == "lock") {
        opcode = IrOpcode::MutexLock;
      } else if (operation == "unlock") {
        opcode = IrOpcode::MutexUnlock;
      }
      if (!opcode.has_value()) {
        error = "unknown mutex operation: " + callee.fullPath;
        return false;
      }
      std::vector<Expr> mutexParams;
      std::vector<const Expr *> mutexOrderedArgs;
      std::vector<const Expr *> mutexPackedArgs;
      size_t mutexPackedParamIndex = 0;
      if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                       callee,
                                                       structNames,
                                                       callerLocals,
                                                       mutexParams,
                                                       mutexOrderedArgs,
                                                       mutexPackedArgs,
                                                       mutexPackedParamIndex,
                                                       error)) {
        return false;
      }
      if (!mutexPackedArgs.empty() || mutexOrderedArgs.size() != 1 ||
          callee.parameters.size() != 1 || mutexOrderedArgs.front() == nullptr) {
        error = "mutex operation argument mismatch for " + callee.fullPath;
        return false;
      }
      if (!emitExpr(*mutexOrderedArgs.front(), callerLocals)) {
        return false;
      }
      function.instructions.push_back({*opcode, 0});
      return true;
    }
    if (isHostDefinition(callee) && isChannelIntrinsicHostPath(callee.fullPath)) {
      // What a /std/sync Channel is built from besides its lock (docs/spec/vm-design.md, Conditions): the condition
      // slot address (and for a wait the lock slot address after it) on the stack, then the opcode; or the runtime
      // error of a send on a closed channel.
      const std::string_view operation =
          std::string_view(callee.fullPath).substr(std::string_view("/std/sync/").size());
      std::optional<IrOpcode> opcode;
      size_t operandCount = 0;
      if (operation == "__pscondition_wait") {
        opcode = IrOpcode::ConditionWait;
        operandCount = 2;
      } else if (operation == "__pscondition_notify") {
        opcode = IrOpcode::ConditionNotify;
        operandCount = 1;
      } else if (operation != "__pschannel_send_closed") {
        error = "unknown channel operation: " + callee.fullPath;
        return false;
      }
      std::vector<Expr> channelParams;
      std::vector<const Expr *> channelOrderedArgs;
      std::vector<const Expr *> channelPackedArgs;
      size_t channelPackedParamIndex = 0;
      if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                       callee,
                                                       structNames,
                                                       callerLocals,
                                                       channelParams,
                                                       channelOrderedArgs,
                                                       channelPackedArgs,
                                                       channelPackedParamIndex,
                                                       error)) {
        return false;
      }
      if (!channelPackedArgs.empty() || channelOrderedArgs.size() != operandCount ||
          callee.parameters.size() != operandCount) {
        error = "channel operation argument mismatch for " + callee.fullPath;
        return false;
      }
      for (const Expr *argExpr : channelOrderedArgs) {
        if (argExpr == nullptr) {
          error = "internal error: missing argument for channel operation " + callee.fullPath;
          return false;
        }
        if (!emitExpr(*argExpr, callerLocals)) {
          return false;
        }
      }
      if (opcode.has_value()) {
        function.instructions.push_back({*opcode, 0});
      } else {
        ir_lowerer::emitSendOnClosedChannel(function, internString);
      }
      return true;
    }
    if (isHostDefinition(callee)) {
      const auto hostKind = [](std::string_view typeName) -> std::optional<IrHostValueKind> {
        const auto canonical = canonicalHostTypeName(typeName);
        if (!canonical.has_value()) {
          return std::nullopt;
        }
        if (*canonical == "i32") return IrHostValueKind::I32;
        if (*canonical == "i64") return IrHostValueKind::I64;
        if (*canonical == "u64") return IrHostValueKind::U64;
        if (*canonical == "u8") return IrHostValueKind::U8;
        if (*canonical == "f32") return IrHostValueKind::F32;
        if (*canonical == "f64") return IrHostValueKind::F64;
        if (*canonical == "string") return IrHostValueKind::String;
        if (*canonical == "text") return IrHostValueKind::Text;
        return IrHostValueKind::Bool;
      };
      if (setupStage.outModule == nullptr) {
        error = "internal error: host call lowering has no module for " + callee.fullPath;
        return false;
      }
      IrHostImport import;
      import.name = callee.fullPath.size() > 1 && callee.fullPath.front() == '/' ? callee.fullPath.substr(1)
                                                                              : callee.fullPath;
      std::vector<bool> textStructParam;
      for (const Expr &param : callee.parameters) {
        textStructParam.push_back(isHostStringTypeText(extractParameterTypeNameStatic(param)));
        bool bytePointerParam = false;
        for (const Transform &transform : param.transforms) {
          bytePointerParam = bytePointerParam ||
                             (transform.name == "Pointer" && transform.templateArgs.size() == 1 &&
                              transform.templateArgs.front() == "u8");
        }
        const auto kind = bytePointerParam ? std::optional<IrHostValueKind>(IrHostValueKind::BytePointer)
                                           : hostKind(extractParameterTypeNameStatic(param));
        if (!kind.has_value()) {
          error = "host definition parameter is not a primitive: " + callee.fullPath;
          return false;
        }
        import.parameters.push_back(*kind);
      }
      ReturnInfo hostReturnInfo;
      if (!getReturnInfo(callee.fullPath, hostReturnInfo)) {
        error = "internal error: missing return info for host definition " + callee.fullPath;
        return false;
      }
      bool textStructResult = false;
      import.returnKind = IrHostValueKind::Void;
      if (!hostReturnInfo.returnsVoid) {
        std::optional<IrHostValueKind> returnKind;
        for (const auto &transform : callee.transforms) {
          if (transform.name == "return" && transform.templateArgs.size() == 1) {
            returnKind = hostKind(transform.templateArgs.front());
            textStructResult = isHostStringTypeText(transform.templateArgs.front());
          }
        }
        if (!returnKind.has_value()) {
          error = "host definition return type is not a primitive: " + callee.fullPath;
          return false;
        }
        import.returnKind = *returnKind;
      }
      std::vector<Expr> hostParams;
      std::vector<const Expr *> hostOrderedArgs;
      std::vector<const Expr *> hostPackedArgs;
      size_t hostPackedParamIndex = 0;
      if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                       callee,
                                                       structNames,
                                                       callerLocals,
                                                       hostParams,
                                                       hostOrderedArgs,
                                                       hostPackedArgs,
                                                       hostPackedParamIndex,
                                                       error)) {
        return false;
      }
      if (!hostPackedArgs.empty() || hostOrderedArgs.size() != import.parameters.size()) {
        error = "host call argument mismatch for " + callee.fullPath;
        return false;
      }
      size_t hostArgIndex = 0;
      for (const Expr *argExpr : hostOrderedArgs) {
        if (argExpr == nullptr) {
          error = "internal error: missing argument for host call " + callee.fullPath;
          return false;
        }
        if (!emitExpr(*argExpr, callerLocals)) {
          return false;
        }
        if (textStructParam[hostArgIndex]) {
          // A String argument is the address of the struct; the host takes its data block.
          StructSlotLayoutInfo stringLayout;
          if (!resolveStructSlotLayout("/std/text/String", stringLayout)) {
            error = "host call passes a String but /std/text/String is not loaded: " + callee.fullPath;
            return false;
          }
          int32_t dataSlot = -1;
          for (const StructSlotFieldInfo &field : stringLayout.fields) {
            if (field.name == "data") {
              dataSlot = field.slotOffset;
            }
          }
          if (dataSlot < 0) {
            error = "/std/text/String has no data field";
            return false;
          }
          function.instructions.push_back({IrOpcode::PushI64, static_cast<uint64_t>(dataSlot) * IrSlotBytes});
          function.instructions.push_back({IrOpcode::AddI64, 0});
          function.instructions.push_back({IrOpcode::LoadIndirect, 0});
        }
        ++hostArgIndex;
      }
      auto &imports = setupStage.outModule->hostImports;
      uint64_t importIndex = imports.size();
      for (size_t i = 0; i < imports.size(); ++i) {
        if (imports[i].name == import.name) {
          importIndex = i;
          break;
        }
      }
      if (importIndex == imports.size()) {
        imports.push_back(std::move(import));
      }
      function.instructions.push_back({IrOpcode::CallHost, importIndex});
      if (textStructResult) {
        // The host returned text: the VM made a string-heap block of it and pushed the block address.
        // Build the String (length, capacity, data, owning) around it.
        StructSlotLayoutInfo stringLayout;
        if (!resolveStructSlotLayout("/std/text/String", stringLayout)) {
          error = "host call returns a String but /std/text/String is not loaded: " + callee.fullPath;
          return false;
        }
        auto fieldSlot = [&](const char *name) {
          for (const StructSlotFieldInfo &field : stringLayout.fields) {
            if (field.name == name) {
              return field.slotOffset;
            }
          }
          return -1;
        };
        const int32_t lengthSlot = fieldSlot("fieldLength");
        const int32_t capacitySlot = fieldSlot("fieldCapacity");
        const int32_t dataSlot = fieldSlot("data");
        const int32_t ownsSlot = fieldSlot("ownsData");
        if (lengthSlot < 0 || capacitySlot < 0 || dataSlot < 0 || ownsSlot < 0) {
          error = "/std/text/String does not have the expected fields";
          return false;
        }
        auto textImport = [&](const char *name, IrHostValueKind parameter, IrHostValueKind result) {
          for (size_t i = 0; i < imports.size(); ++i) {
            if (imports[i].name == name) {
              return static_cast<uint64_t>(i);
            }
          }
          IrHostImport helper;
          helper.name = name;
          helper.parameters.push_back(parameter);
          helper.returnKind = result;
          imports.push_back(std::move(helper));
          return static_cast<uint64_t>(imports.size() - 1);
        };
        const uint64_t lengthImport = textImport("std/text/__pstext_length", IrHostValueKind::U64, IrHostValueKind::I32);
        const uint64_t usableImport = textImport("std/text/__pstext_usable", IrHostValueKind::U64, IrHostValueKind::I32);
        const uint64_t freeImport = textImport("std/text/__pstext_free", IrHostValueKind::U64, IrHostValueKind::Void);
        const int32_t blockLocal = allocTempLocal();
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(blockLocal)});
        if (!requireValue) {
          function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal)});
          function.instructions.push_back({IrOpcode::CallHost, freeImport});
          return true;
        }
        const int32_t baseLocal = nextLocal;
        nextLocal += stringLayout.totalSlots;
        function.instructions.push_back({IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(stringLayout.totalSlots - 1))});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal)});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + dataSlot)});
        function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal)});
        function.instructions.push_back({IrOpcode::CallHost, lengthImport});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + lengthSlot)});
        function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal)});
        function.instructions.push_back({IrOpcode::CallHost, usableImport});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + capacitySlot)});
        function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal)});
        function.instructions.push_back({IrOpcode::PushI64, 0});
        function.instructions.push_back({IrOpcode::CmpNeI64, 0});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + ownsSlot)});
        function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
        return true;
      }
      if (imports[importIndex].returnKind != IrHostValueKind::Void && !requireValue) {
        function.instructions.push_back({IrOpcode::Pop, 0});
      }
      return true;
    }
    // A lifecycle helper reached from inside its own expansion cannot be expanded again: it becomes a function.
    const bool lifecycleReentry = inlineStack.count(callee.fullPath) != 0 &&
                                  ir_lowerer::isLifecycleHelperPath(callee.fullPath);
    if (setupStage.realCallAllowStructs && realCallReservationIndex.count(callee.fullPath) == 0 &&
        &callee != setupStage.entryDef &&
        (lifecycleReentry || !ir_lowerer::isTinyInlineLeaf(callee) ||
         isImportedDefinition(callee) || isIndirectCallDefinition(callee)) &&
        ir_lowerer::isRealCallShapeEligible(
            callee, ir_lowerer::callSiteRealCallContext(setupStage, callee, lifecycleReentry))) {
      // The first call of a definition with a real-call shape reserves it; its body is lowered once, after the entry.
      realCallReservationIndex.emplace(
          callee.fullPath, static_cast<uint64_t>(setupStage.realCallEligibleOrder.size()));
      setupStage.realCallEligibleOrder.push_back(callee.fullPath);
    }
    // A function a library defines has no body to inline: a call that is not a real call would run nothing and
    // yield a zero value.
    // (An indirect call is the opcode CallIndirect, which takes the parameters of a real call.)
    if ((isImportedDefinition(callee) || isIndirectCallDefinition(callee)) &&
        realCallReservationIndex.count(callee.fullPath) == 0) {
      error = std::string(isImportedDefinition(callee) ? "imported function " : "indirect call ") + callee.fullPath +
              " cannot be called on this target";
      return false;
    }
    // The address ABI (the VM and the optimizing C++ emitters): the call site binds the parameters exactly as an
    // inlined call would, in its own frame, and passes each parameter local's value - a scalar, or the address of a
    // struct, a `mut` place or a referenced value. A local address names the same slot in every frame, so the callee
    // reads and writes the caller's places through it. The call itself is emitted after that binding, below.
    std::optional<uint64_t> addressAbiCallImm;
    if (const auto realCallIt = realCallReservationIndex.find(callee.fullPath);
        realCallIt != realCallReservationIndex.end() && setupStage.realCallAllowStructs) {
      addressAbiCallImm = (uint64_t(1) << 32) | realCallIt->second;
    }
    // A `string` parameter of a real call is the string's module-table index, which the body reads as a runtime
    // string (semantics rejects an entry argument string as a call argument, so none is passed here).
    if (const auto realCallIt = realCallReservationIndex.find(callee.fullPath);
        realCallIt != realCallReservationIndex.end() && !addressAbiCallImm.has_value()) {
      ReturnInfo calleeReturnInfo;
      if (!getReturnInfo(callee.fullPath, calleeReturnInfo)) {
        error = "internal error: missing return info for real-call target " + callee.fullPath;
        return false;
      }
      std::vector<Expr> realCallParams;
      std::vector<const Expr *> realCallOrderedArgs;
      std::vector<const Expr *> realCallPackedArgs;
      size_t realCallPackedParamIndex = 0;
      if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                       callee,
                                                       structNames,
                                                       callerLocals,
                                                       realCallParams,
                                                       realCallOrderedArgs,
                                                       realCallPackedArgs,
                                                       realCallPackedParamIndex,
                                                       error)) {
        return false;
      }
      if (!realCallPackedArgs.empty()) {
        // Eligibility excludes args-pack parameters, so a real-call target
        // should never produce packed arguments here - fail loudly instead
        // of silently dropping them.
        error = "internal error: unexpected packed arguments for real-call target " + callee.fullPath;
        return false;
      }
      // The scalar ABI (the other targets): the receiver of a read-only method is its slots, rebuilt in a block of
      // the callee's frame, and every parameter is a scalar. Phase 1 evaluates the receiver (first among the ordered
      // arguments) and the arguments into temporaries; phase 2 pushes them in parameter order, so an argument that
      // changes the receiver is seen by the callee.
      const bool calleeTakesThis = realCallParams.size() == callee.parameters.size() + 1;
      std::vector<int32_t> argLocals;
      argLocals.reserve(realCallOrderedArgs.size());
      int32_t receiverSlots = 0;
      for (size_t argIndex = 0; argIndex < realCallOrderedArgs.size(); ++argIndex) {
        const Expr *argExpr = realCallOrderedArgs[argIndex];
        if (argExpr == nullptr) {
          error = "internal error: missing argument for real-call target " + callee.fullPath;
          return false;
        }
        bool pushedAddress = false;
        if (calleeTakesThis && argIndex == 0) {
          std::string structPath;
          StructSlotLayoutInfo layout;
          if (!isStructHelperDefinition(callee, structNames, structPath) ||
              !resolveStructSlotLayout(structPath, layout) || layout.totalSlots <= 0) {
            error = "internal error: no receiver layout for real-call target " + callee.fullPath;
            return false;
          }
          receiverSlots = layout.totalSlots;
          if (argExpr->kind == Expr::Kind::Name) {
            const auto localIt = callerLocals.find(argExpr->name);
            if (localIt != callerLocals.end() &&
                (localIt->second.kind == LocalInfo::Kind::Reference ||
                 (localIt->second.kind == LocalInfo::Kind::Value && !localIt->second.structTypeName.empty()))) {
              function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index)});
              pushedAddress = true;
            }
          }
        }
        if (!pushedAddress && !emitExpr(*argExpr, callerLocals)) {
          return false;
        }
        argLocals.push_back(allocTempLocal());
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(argLocals.back())});
      }
      for (size_t argIndex = 0; argIndex < argLocals.size(); ++argIndex) {
        if (calleeTakesThis && argIndex == 0) {
          for (int32_t slot = 0; slot < receiverSlots; ++slot) {
            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(argLocals[argIndex])});
            if (slot != 0) {
              function.instructions.push_back(
                  {IrOpcode::PushI64, static_cast<uint64_t>(slot) * IrSlotBytes});
              function.instructions.push_back({IrOpcode::AddI64, 0});
            }
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
          }
        } else {
          function.instructions.push_back(
              {IrOpcode::LoadLocal, static_cast<uint64_t>(argLocals[argIndex])});
        }
      }
      const uint64_t placeholderImm = (uint64_t(1) << 32) | realCallIt->second;
      function.instructions.push_back(
          {calleeReturnInfo.returnsVoid ? IrOpcode::CallVoid : IrOpcode::Call, placeholderImm});
      if (!calleeReturnInfo.returnsVoid && !requireValue) {
        function.instructions.push_back({IrOpcode::Pop, 0});
      }
      return true;
    }
    const auto isInternalSoaMetadataInlineHelper =
        [](std::string_view path, std::string_view fieldName) {
          if (path.rfind(collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName), 0) != 0 &&
              path.rfind(collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, "SoaFieldView"), 0) != 0) {
            return false;
          }
          std::string leaf(path.substr(path.find_last_of('/') == std::string_view::npos
                                           ? 0
                                           : path.find_last_of('/') + 1));
          const size_t generatedSuffix = leaf.find("__");
          if (generatedSuffix != std::string::npos) {
            leaf.erase(generatedSuffix);
          }
          return leaf == fieldName;
        };
    const auto isInternalSoaMetadataOwner =
        [](std::string_view path) {
          if (path.rfind(collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName), 0) != 0 &&
              path.rfind(collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, "SoaFieldView"), 0) != 0) {
            return false;
          }
          const size_t leafStart = path.find_last_of('/');
          std::string leaf(path.substr(leafStart == std::string_view::npos
                                           ? 0
                                           : leafStart + 1));
          const size_t generatedSuffix = leaf.find("__");
          if (generatedSuffix != std::string::npos) {
            leaf.erase(generatedSuffix);
          }
          return leaf == "SoaColumn" || leaf == "SoaFieldView";
        };
    const auto callLeafName = [](const Expr &expr) {
      return ir_lowerer::callLeafNameWithoutSuffix(expr);
    };
    const auto stdCollectionsRoot = []() {
      return std::string("/std/collections");
    };
    const auto collectionMemberRoot = [&](std::string_view collectionName) {
      return stdCollectionsRoot() + "/" + std::string(collectionName) + "/";
    };
    const auto collectionWrapperAlias =
        [](std::string_view collectionName, std::string_view suffix) {
          return std::string(collectionName) + std::string(suffix);
        };
    const auto isCollectionVectorConstructor =
        [&](std::string_view path) {
          std::string leaf;
          const std::string canonicalVectorRoot = collectionMemberRoot("vector");
          const std::string experimentalVectorRoot =
              vectorBackingMemberRoot();
          for (const std::string &prefix :
               {canonicalVectorRoot,
                std::string(collection_paths::modulePrefix(collection_paths::kVectorFolder)),
                experimentalVectorRoot}) {
            if (path.rfind(prefix, 0) != 0) {
              continue;
            }
            leaf = std::string(path.substr(prefix.size()));
            break;
          }
          if (leaf.empty()) {
            return false;
          }
          const size_t generatedSuffix = leaf.find("__");
          if (generatedSuffix != std::string::npos) {
            leaf.erase(generatedSuffix);
          }
          return leaf == "vector" ||
                 leaf == collectionWrapperAlias("vector", "New") ||
                 leaf == collectionWrapperAlias("vector", "Single") ||
                 leaf == collectionWrapperAlias("vector", "Pair") ||
                 leaf == collectionWrapperAlias("vector", "Triple") ||
                 leaf == collectionWrapperAlias("vector", "Quad") ||
                 leaf == collectionWrapperAlias("vector", "Quint") ||
                 leaf == collectionWrapperAlias("vector", "Sext") ||
                 leaf == collectionWrapperAlias("vector", "Sept") ||
                 leaf == collectionWrapperAlias("vector", "Oct");
        };
#include "IrLowererLowerInlineCallsBody.h"
    if (addressAbiCallImm.has_value()) {
      for (const Expr &param : callParams) {
        const auto paramIt = calleeLocals.find(param.name);
        if (paramIt == calleeLocals.end() || paramIt->second.index < 0) {
          error = "internal error: real-call parameter is not bound: " + param.name + " of " +
                  callee.fullPath;
          popInlineStack();
          return false;
        }
        function.instructions.push_back(
            {IrOpcode::LoadLocal, static_cast<uint64_t>(paramIt->second.index)});
      }
      // A struct result is written into a block of this frame, whose address is the last argument; the callee
      // returns that address, the value an inlined call leaves. A builtin vector is a 5-slot record the same way.
      constexpr int32_t VectorRecordSlots = 5;
      int32_t resultSlots = 0;
      if (const std::string resultStructPath =
              returnInfo.returnsVoid ? std::string{}
                                     : ir_lowerer::realCallStructReturnPath(
                                           callee, structNames, setupStage.defMap, true);
          !resultStructPath.empty()) {
        StructSlotLayoutInfo resultLayout;
        if (!resolveStructSlotLayout(resultStructPath, resultLayout) ||
            resultLayout.totalSlots <= 0) {
          error = "internal error: no struct layout for the result of real-call target " +
                  callee.fullPath;
          popInlineStack();
          return false;
        }
        resultSlots = resultLayout.totalSlots;
      } else if (!returnInfo.returnsVoid &&
                 !ir_lowerer::declaredBuiltinVectorReturnElementText(callee).empty()) {
        resultSlots = VectorRecordSlots;
      }
      if (resultSlots == 0 && !returnInfo.returnsVoid) {
        resultSlots =
            ir_lowerer::realCallPackedResultSlots(callee, structNames, resolveStructSlotLayout);
      }
      const bool structResult = resultSlots > 0;
      if (structResult) {
        const int32_t blockBase = nextLocal;
        nextLocal += resultSlots;
        function.instructions.push_back(
            {IrOpcode::AddressOfLocal, static_cast<uint64_t>(blockBase)});
      }
      function.instructions.push_back(
          {returnInfo.returnsVoid ? IrOpcode::CallVoid : IrOpcode::Call, *addressAbiCallImm});
      // Temporaries the parameters own (a call result or constructor passed as an argument) end with the call; the
      // result waits in a local while they are destroyed. A frame's size is its highest local index, so the address of
      // a result block (a discarded one too) goes into a local allocated after it, which keeps the block in the frame.
      const bool ownsTemporaries = !fileScopeStack.back().empty();
      int32_t resultLocal = -1;
      if (!returnInfo.returnsVoid && (ownsTemporaries || !requireValue || structResult)) {
        if (requireValue || structResult) {
          resultLocal = allocTempLocal();
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal)});
        } else {
          function.instructions.push_back({IrOpcode::Pop, 0});
        }
      }
      emitFileScopeCleanup(fileScopeStack.back());
      popFileScope();
      popInlineStack();
      if (resultLocal >= 0 && requireValue) {
        function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
      }
      return true;
    }
    if (!ir_lowerer::runLowerInlineCallGpuLocalsStep(
            {
                .callerLocals = &callerLocals,
                .calleeLocals = &calleeLocals,
            },
            error)) {
      popInlineStack();
      return false;
    }
    if (!ir_lowerer::emitRequirementContractChecks(
            callee,
            function,
            [&](const Expr &predicateExpr) {
              return emitExpr(predicateExpr, calleeLocals);
            },
            internString,
            error)) {
      popInlineStack();
      return false;
    }

    const bool isGeneratedMapInsertHelper =
        callee.fullPath == collection_paths::memberPath(collection_paths::kMapFolder, "insertImpl") ||
        callee.fullPath.rfind(collection_paths::specializedTypePrefix(collection_paths::kMapFolder, "insertImpl"), 0) == 0 ||
        callee.fullPath == collection_paths::memberPath(collection_paths::kMapFolder, "insertRefImpl") ||
        callee.fullPath.rfind(collection_paths::specializedTypePrefix(collection_paths::kMapFolder, "insertRefImpl"), 0) == 0;
    if (isGeneratedMapInsertHelper) {
      auto extractParameterTypeName = [](const Expr &paramExpr) {
        for (const auto &transform : paramExpr.transforms) {
          if (transform.name == "mut" || transform.name == "public" ||
              transform.name == "private" || transform.name == "static" ||
              transform.name == "ctor_only" || transform.name == "shared" ||
              transform.name == "placement" || transform.name == "align" ||
              transform.name == "packed" || transform.name == "reflection" ||
              transform.name == "effects" || transform.name == "capabilities") {
            continue;
          }
          if (!transform.arguments.empty()) {
            continue;
          }
          std::string typeName = transform.name;
          if (!transform.templateArgs.empty()) {
            typeName += "<";
            for (size_t index = 0; index < transform.templateArgs.size(); ++index) {
              if (index != 0) {
                typeName += ", ";
              }
              typeName += trimTemplateTypeText(transform.templateArgs[index]);
            }
            typeName += ">";
          }
          return typeName;
        }
        return std::string{};
      };
      auto inferValueKindFromTypeText = [&](std::string typeText,
                                            LocalInfo::ValueKind &kindOut) {
        kindOut = LocalInfo::ValueKind::Unknown;
        typeText = trimTemplateTypeText(typeText);
        while (!typeText.empty()) {
          kindOut = valueKindFromTypeName(typeText);
          if (kindOut != LocalInfo::ValueKind::Unknown) {
            return true;
          }

          std::string base;
          std::string argText;
          if (!splitTemplateTypeName(typeText, base, argText)) {
            return false;
          }

          const std::string normalizedBase = trimTemplateTypeText(base);
          if ((normalizedBase == "Reference" || normalizedBase == "Pointer") && !argText.empty()) {
            typeText = trimTemplateTypeText(argText);
            continue;
          }
          return false;
        }
        return false;
      };
      std::function<bool(const std::string &,
                         LocalInfo::ValueKind &,
                         LocalInfo::ValueKind &)> inferMapKindsFromTypeText;
      inferMapKindsFromTypeText = [&](const std::string &typeText,
                                      LocalInfo::ValueKind &keyKindOut,
                                      LocalInfo::ValueKind &valueKindOut) {
        keyKindOut = LocalInfo::ValueKind::Unknown;
        valueKindOut = LocalInfo::ValueKind::Unknown;

        std::string base;
        std::string argText;
        if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
          return false;
        }

        const std::string normalizedBase = trimTemplateTypeText(base);
        if (normalizedBase == "Reference" || normalizedBase == "Pointer") {
          return inferMapKindsFromTypeText(argText, keyKindOut, valueKindOut);
        }
        const bool isMapBase =
            isBuiltinCollectionTypeName(normalizedBase, "map") ||
            isExperimentalCollectionTypeName(normalizedBase, "map", "Map");
        if (!isMapBase) {
          return false;
        }

        std::vector<std::string> mapArgs;
        if (!splitTemplateArgs(argText, mapArgs) || mapArgs.size() != 2) {
          return false;
        }
        keyKindOut = valueKindFromTypeName(trimTemplateTypeText(mapArgs.front()));
        valueKindOut = valueKindFromTypeName(trimTemplateTypeText(mapArgs.back()));
        return keyKindOut != LocalInfo::ValueKind::Unknown &&
               valueKindOut != LocalInfo::ValueKind::Unknown;
      };
      auto resolveSemanticTypeText = [&](SymbolId typeTextId,
                                         const std::string &typeText) {
        if (callResolutionAdapters.semanticProgram != nullptr &&
            typeTextId != InvalidSymbolId) {
          const std::string resolvedText =
              std::string(semanticProgramResolveCallTargetString(
                  *callResolutionAdapters.semanticProgram,
                  typeTextId));
          if (!resolvedText.empty()) {
            return trimTemplateTypeText(resolvedText);
          }
        }
        return trimTemplateTypeText(typeText);
      };
      auto tryApplySemanticMapTypeText = [&](SymbolId typeTextId,
                                             const std::string &typeText,
                                             LocalInfo &infoOut) {
        LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
        LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
        if (!inferMapKindsFromTypeText(resolveSemanticTypeText(typeTextId, typeText),
                                       keyKind,
                                       valueKind)) {
          return false;
        }
        infoOut.keyValueKeyKind = keyKind;
        infoOut.keyValueValueKind = valueKind;
        return true;
      };
      auto tryApplySemanticCollectionSpecialization = [&](const Expr &receiverExpr,
                                                         LocalInfo &infoOut) {
        const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
        if (!semanticTargets.hasSemanticProduct || receiverExpr.semanticNodeId == 0) {
          return false;
        }
        const auto *collectionFact =
            findSemanticProductCollectionSpecialization(semanticTargets.semanticIndex,
                                                        receiverExpr);
        if (collectionFact == nullptr) {
          return false;
        }
        const std::string collectionFamily =
            resolveSemanticTypeText(collectionFact->collectionFamilyId,
                                    collectionFact->collectionFamily);
        if (!isBuiltinCollectionTypeName(collectionFamily, "map")) {
          return false;
        }
        const LocalInfo::ValueKind keyKind = valueKindFromTypeName(
            resolveSemanticTypeText(collectionFact->keyTypeTextId,
                                    collectionFact->keyTypeText));
        const LocalInfo::ValueKind valueKind = valueKindFromTypeName(
            resolveSemanticTypeText(collectionFact->valueTypeTextId,
                                    collectionFact->valueTypeText));
        if (keyKind == LocalInfo::ValueKind::Unknown ||
            valueKind == LocalInfo::ValueKind::Unknown) {
          return false;
        }
        infoOut.keyValueKeyKind = keyKind;
        infoOut.keyValueValueKind = valueKind;
        return true;
      };
      auto tryPopulateMapKindsFromSemanticReceiver = [&](const Expr &receiverExpr,
                                                        LocalInfo &infoOut) {
        const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
        if (!semanticTargets.hasSemanticProduct ||
            callResolutionAdapters.semanticProgram == nullptr ||
            receiverExpr.semanticNodeId == 0) {
          return false;
        }
        if (tryApplySemanticCollectionSpecialization(receiverExpr, infoOut)) {
          return true;
        }
        if (const auto *queryFact =
                findSemanticProductQueryFact(callResolutionAdapters.semanticProgram,
                                             semanticTargets.semanticIndex,
                                             receiverExpr);
            queryFact != nullptr) {
          if (tryApplySemanticMapTypeText(queryFact->bindingTypeTextId,
                                          queryFact->bindingTypeText,
                                          infoOut) ||
              tryApplySemanticMapTypeText(queryFact->queryTypeTextId,
                                          queryFact->queryTypeText,
                                          infoOut) ||
              tryApplySemanticMapTypeText(queryFact->receiverBindingTypeTextId,
                                          queryFact->receiverBindingTypeText,
                                          infoOut)) {
            return true;
          }
        }
        if (const auto *bindingFact =
                findSemanticProductBindingFact(semanticTargets.semanticIndex,
                                               receiverExpr);
            bindingFact != nullptr &&
            tryApplySemanticMapTypeText(bindingFact->bindingTypeTextId,
                                        bindingFact->bindingTypeText,
                                        infoOut)) {
          return true;
        }
        if (const auto *localAutoFact =
                findSemanticProductLocalAutoFact(callResolutionAdapters.semanticProgram,
                                                 semanticTargets.semanticIndex,
                                                 receiverExpr);
            localAutoFact != nullptr &&
            tryApplySemanticMapTypeText(localAutoFact->bindingTypeTextId,
                                        localAutoFact->bindingTypeText,
                                        infoOut)) {
          return true;
        }
        return false;
      };
      auto valuesIt = calleeLocals.find("values");
      if (valuesIt == calleeLocals.end()) {
        valuesIt = calleeLocals.find("entries");
      }
      auto keyIt = calleeLocals.find("key");
      auto valueIt = calleeLocals.find("value");
      if (valuesIt == calleeLocals.end() || keyIt == calleeLocals.end() || valueIt == calleeLocals.end()) {
        error = "builtin canonical map insert lowering requires values or entries plus key/value locals";
        popInlineStack();
        return false;
      }
      const Expr *originalValuesArg = nullptr;
      if (!orderedArgs.empty() && orderedArgs.front() != nullptr) {
        originalValuesArg = orderedArgs.front();
        if (originalValuesArg->kind == Expr::Kind::Call &&
            isSimpleCallName(*originalValuesArg, "dereference") &&
            originalValuesArg->args.size() == 1 &&
            originalValuesArg->args.front().kind == Expr::Kind::Name) {
          originalValuesArg = &originalValuesArg->args.front();
        }
        tryPopulateMapKindsFromSemanticReceiver(*originalValuesArg, valuesIt->second);
        if (originalValuesArg->kind == Expr::Kind::Name) {
          auto callerValuesIt = callerLocals.find(originalValuesArg->name);
          if (callerValuesIt != callerLocals.end() &&
              valuesIt->second.keyValueKeyKind == LocalInfo::ValueKind::Unknown &&
              callerValuesIt->second.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
              callerValuesIt->second.keyValueValueKind != LocalInfo::ValueKind::Unknown) {
            valuesIt->second.keyValueKeyKind = callerValuesIt->second.keyValueKeyKind;
            valuesIt->second.keyValueValueKind = callerValuesIt->second.keyValueValueKind;
          }
        }
      }
      auto isExperimentalMapStructPath = [&](const std::string &structPath) {
        const std::string experimentalMapType =
            keyValueStorageStructRootPath();
        return structPath == experimentalMapType ||
               structPath.rfind(experimentalMapType + "__", 0) == 0;
      };
      bool receiverUsesExperimentalMapStruct =
          isExperimentalMapStructPath(valuesIt->second.structTypeName);
      if (!receiverUsesExperimentalMapStruct && originalValuesArg != nullptr &&
          originalValuesArg->kind == Expr::Kind::Name) {
        auto callerValuesIt = callerLocals.find(originalValuesArg->name);
        if (callerValuesIt != callerLocals.end()) {
          receiverUsesExperimentalMapStruct =
              isExperimentalMapStructPath(callerValuesIt->second.structTypeName);
        }
      }
      if (receiverUsesExperimentalMapStruct) {
        // Experimental-map receivers still need the real stdlib helper body,
        // because this helper path mutates the flat map storage layout, not
        // the struct-backed experimental map layout.
      } else {
        if (valuesIt->second.keyValueKeyKind == LocalInfo::ValueKind::Unknown &&
            callee.parameters.size() >= 3) {
          LocalInfo::ValueKind inferredKeyKind = LocalInfo::ValueKind::Unknown;
          LocalInfo::ValueKind inferredValueKind = LocalInfo::ValueKind::Unknown;
          if (inferValueKindFromTypeText(extractParameterTypeName(callee.parameters[1]), inferredKeyKind) &&
              inferValueKindFromTypeText(extractParameterTypeName(callee.parameters[2]), inferredValueKind)) {
            valuesIt->second.keyValueKeyKind = inferredKeyKind;
            valuesIt->second.keyValueValueKind = inferredValueKind;
          }
        }
        if (valuesIt->second.keyValueKeyKind == LocalInfo::ValueKind::Unknown) {
          error = "builtin canonical map insert lowering requires typed map bindings";
          popInlineStack();
          return false;
        }
        auto isDirectMapStorageLocal = [](const LocalInfo &info) {
          return info.kind == LocalInfo::Kind::Value && hasKeyValueKinds(info);
        };
        int32_t valuesLocal =
            isDirectMapStorageLocal(valuesIt->second) ? valuesIt->second.index : -1;
        int32_t valuesWrapperLocal = -1;
        int32_t ptrLocal = valuesIt->second.index;
        if (originalValuesArg != nullptr) {
          if (originalValuesArg->kind == Expr::Kind::Name) {
            auto callerValuesIt = callerLocals.find(originalValuesArg->name);
            if (callerValuesIt != callerLocals.end()) {
              if (isDirectMapStorageLocal(callerValuesIt->second)) {
                valuesLocal = callerValuesIt->second.index;
              } else if (hasWrappedKeyValueKinds(callerValuesIt->second, callerValuesIt->second.kind)) {
                valuesWrapperLocal = callerValuesIt->second.index;
              }
            }
          }
        }
        if (valuesIt->second.kind == LocalInfo::Kind::Reference ||
            valuesIt->second.kind == LocalInfo::Kind::Pointer) {
          if (hasKeyValueKinds(valuesIt->second)) {
            valuesWrapperLocal = valuesIt->second.index;
            ptrLocal = allocTempLocal();
            function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesIt->second.index)});
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
            function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
          } else {
            ptrLocal = valuesIt->second.index;
          }
        }
        if (!ir_lowerer::emitBuiltinCanonicalMapInsertOverwriteOrGrow(
                valuesLocal,
                valuesWrapperLocal,
                ptrLocal,
                keyIt->second.index,
                valueIt->second.index,
                valuesIt->second.keyValueKeyKind,
                [&]() { return allocTempLocal(); },
                [&]() { return function.instructions.size(); },
                [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
                [&](size_t indexToPatch, uint64_t target) { function.instructions[indexToPatch].imm = target; })) {
          error = "failed to lower builtin canonical map insert helper";
          popInlineStack();
          return false;
        }
        if (requireValue) {
          function.instructions.push_back({IrOpcode::PushI32, 0});
        }
        emitFileScopeCleanup(fileScopeStack.back());
        popFileScope();
        popInlineStack();
        return true;
      }
    }

    InlineContext context;
    context.defPath = callee.fullPath;
    ir_lowerer::LowerInlineCallContextSetupStepOutput contextSetup;
    if (!ir_lowerer::runLowerInlineCallContextSetupStep(
            {
                .function = &function,
                .returnInfo = &returnInfo,
                .allocTempLocal = [&]() { return allocTempLocal(); },
                .allocateOwnedResultFlag = mayReturnOwnedArray(callee),
            },
            contextSetup,
            error)) {
      popInlineStack();
      return false;
    }
    context.returnsVoid = contextSetup.returnsVoid;
    context.returnsArray = contextSetup.returnsArray;
    context.returnKind = contextSetup.returnKind;
    context.returnLocal = contextSetup.returnLocal;
    context.ownedResultFlagLocal = contextSetup.ownedResultFlagLocal;
    context.bodyScopeDepth = fileScopeStack.size();

    InlineContext *prevContext = activeInlineContext;
    if (!ir_lowerer::runLowerInlineCallActiveContextStep(
            {
                .callee = &callee,
                .structDefinition = structDef,
                .definitionReturnsVoid = context.returnsVoid,
                .activateInlineContext = [&]() { activeInlineContext = &context; },
                .restoreInlineContext = [&]() { activeInlineContext = prevContext; },
                .emitInlineStatement = [&](const Expr &stmt) {
                  return ir_lowerer::runLowerInlineCallStatementStep(
                      {
                          .function = &function,
                          .emitStatement = [&](const Expr &inlineStmt) { return emitStatement(inlineStmt, calleeLocals); },
                          .appendInstructionSourceRange = [&](const std::string &functionName,
                                                              const Expr &inlineStmt,
                                                              size_t beginIndex,
                                                              size_t endIndex) {
                            appendInstructionSourceRange(functionName, inlineStmt, beginIndex, endIndex);
                          },
                      },
                      stmt,
                      error);
                },
                .runInlineCleanup = [&]() {
                  return ir_lowerer::runLowerInlineCallCleanupStep(
                      {
                          .function = &function,
                          .returnJumps = &context.returnJumps,
                          .emitCurrentFileScopeCleanup = [&]() { emitFileScopeCleanup(fileScopeStack.back()); },
                          .popFileScope = [&]() { popFileScope(); },
                      },
                      error);
                },
            },
            error)) {
      popInlineStack();
      return false;
    }
    if (!ir_lowerer::runLowerInlineCallReturnValueStep(
            {
                .function = &function,
                .returnsVoid = context.returnsVoid,
                .returnLocal = context.returnLocal,
                .structDefinition = structDef,
                .requireValue = requireValue,
            },
            error)) {
      popInlineStack();
      return false;
    }
    if (requireValue && context.returnsVoid && !structDef && isGeneratedMapInsertHelper) {
      function.instructions.push_back({IrOpcode::PushI32, 0});
    }
    publishReturnedArrayResult(
        function.instructions, setupStage.returnedArrayResult, context, prevContext);
    popInlineStack();
    return true;
}

} // namespace primec::ir_lowerer
