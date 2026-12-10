#include "IrLowererReturnShapes.h"
#include "primec/ir/IrLowerer.h"
#include "IrLowererEntryResultExit.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/frontend/StringLiteral.h"

#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererBindingTransformHelpers.h"
#include "primec/ir_lowerer/IrLowererBindingTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererFileWriteHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererIndexKindHelpers.h"
#include "primec/ir_lowerer/IrLowererInlineCallContextHelpers.h"
#include "primec/ir_lowerer/IrLowererInlineParamHelpers.h"
#include "primec/ir_lowerer/IrLowererInlineStructArgHelpers.h"
#include "primec/ir_lowerer/IrLowererCountAccessHelpers.h"
#include "primec/ir_lowerer/IrLowererLowerEffects.h"
#include "IrLowererLibraryRoots.h"
#include "primec/ir_lowerer/IrLowererLowerSetupStage.h"
#include "IrLowererLowerSumHelpers.h"
#include "primec/ir_lowerer/IrLowererLowerReturnEmitStage.h"
#include "primec/ir_lowerer/IrLowererLowerStatementsCallsStage.h"
#include "primec/ir_lowerer/IrLowererOnErrorHelpers.h"
#include "primec/ir_lowerer/IrLowererOperatorArithmeticHelpers.h"
#include "primec/ir_lowerer/IrLowererOperatorArcHyperbolicHelpers.h"
#include "primec/ir_lowerer/IrLowererOperatorClampMinMaxTrigHelpers.h"
#include "primec/ir_lowerer/IrLowererOperatorComparisonHelpers.h"
#include "primec/ir_lowerer/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "primec/ir_lowerer/IrLowererOperatorPowAbsSignHelpers.h"
#include "primec/ir_lowerer/IrLowererOperatorSaturateRoundingRootsHelpers.h"
#include "primec/ir_lowerer/IrLowererReturnInferenceHelpers.h"
#include "primec/ir_lowerer/IrLowererResultHelpers.h"
#include "primec/ir_lowerer/IrLowererRuntimeErrorHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupInferenceHelpers.h"
#include "IrLowererInlineReport.h"
#include "primec/ir_lowerer/IrLowererSetupLocalsHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupMathHelpers.h"
#include "primec/ir_lowerer/IrLowererStatementBindingHelpers.h"
#include "primec/ir_lowerer/IrLowererStatementCallHelpers.h"
#include "primec/ir_lowerer/IrLowererStructFieldBindingHelpers.h"
#include "primec/ir_lowerer/IrLowererStructLayoutHelpers.h"
#include "primec/ir_lowerer/IrLowererStructReturnPathHelpers.h"
#include "primec/ir_lowerer/IrLowererStructTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererUninitializedTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererStringLiteralHelpers.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"
#include "primec/ir_lowerer/IrLowererStringCallHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstring>
#include <functional>
#include <limits>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace primec {
using namespace ir_lowerer;

namespace {

// The mutable per-function-body lowering state that must be fully reset
// before lowering a new IrFunction body. Previously a hand-maintained
// lambda listing these fields individually - a new per-body field added
// anywhere in the lowering pipeline could silently be missed there,
// corrupting state when a body is reused (see the driver refactor notes
// for this session). A named struct makes the field list something a
// future change has to look at and extend, not something to remember.
//
// Holds references, not owned storage - the fields still live in
// LowerSetupStageState / LowerReturnEmitStageState. `function` and
// `locals` are deliberately NOT included here: their construction differs
// per caller (entry lowering derives `function`'s metadata from entry
// effect/capability masks; the existing callable-orchestration path
// derives it from a semantic-product callable summary instead), and there
// isn't yet a single shared "locals" mechanism between the two lowering
// paths in this codebase - folding either in is left for the refactor
// step that decides how a generalized per-body lowering loop reuses (or
// doesn't reuse) that existing orchestration path.
struct PerBodyLoweringResetState {
  int32_t &onErrorTempCounter;
  bool &sawReturn;
  ir_lowerer::LowerReturnEmitInlineContext *&activeInlineContext;
  std::unordered_set<std::string> &inlineStack;
  std::vector<std::vector<int32_t>> &fileScopeStack;
  std::optional<OnErrorHandler> &currentOnError;
  std::optional<ResultReturnInfo> &currentReturnResult;
  int32_t &nextLocal;
  std::unordered_map<size_t, uint32_t> &placeholderCallPopsByInstruction;

  void reset() {
    onErrorTempCounter = 0;
    sawReturn = false;
    activeInlineContext = nullptr;
    inlineStack.clear();
    fileScopeStack.clear();
    currentOnError.reset();
    currentReturnResult.reset();
    nextLocal = 0;
    placeholderCallPopsByInstruction.clear();
  }
};

} // namespace

bool IrLowerer::lower(const Program &program,
                      const SemanticProgram *semanticProgram,
                      const std::string &entryPath,
                      const std::vector<std::string> &defaultEffects,
                      const std::vector<std::string> &entryDefaultEffects,
                      IrModule &out,
                      std::string &error,
                      DiagnosticSinkReport *diagnosticInfo,
                      IrValidationTarget validationTarget,
                      const ExpandedSource *expandedSource,
                      std::vector<std::string> *loweringNotes,
                      const std::vector<std::string> *libraryRoots,
                      bool userSourceColumns,
                      bool skipUnloweredLibraryRoots) const {
  out = IrModule{};
  error.clear();
  const SemanticProductIndexCacheScope semanticIndexCacheScope;
  const ir_lowerer::ScopedSoaVectorSpecializations soaSpecializations(program);
  DiagnosticSink diagnosticSink(diagnosticInfo);
  diagnosticSink.reset();
  const ir_lowerer::RuntimeErrorMessagesScope messagesScope(validationTarget !=
                                                            IrValidationTarget::WasmBrowser);
  bool loweringSucceeded = false;
  ir_lowerer::LoweringErrorLocator errorLocator(expandedSource);
  struct LoweringDiagnosticScope {
    DiagnosticSink &diagnosticSink;
    std::string &error;
    bool &loweringSucceeded;
    const ir_lowerer::LoweringErrorLocator &errorLocator;
    const Program &program;

    ~LoweringDiagnosticScope() {
      if (!loweringSucceeded && !error.empty()) {
        if (const std::optional<DiagnosticSpan> span = errorLocator.spanOf(error)) {
          diagnosticSink.capturePrimarySpanIfUnset(*span);
        }
        error = ir_lowerer::markInternalLoweringError(
            ir_lowerer::userFacingLoweringError(error, program));
        diagnosticSink.setSummary(error);
      }
    }
  } loweringDiagnosticScope{diagnosticSink, error, loweringSucceeded, errorLocator, program};

  if (semanticProgram == nullptr) {
    error = "semantic product is required for IR lowering";
    return false;
  }

  ir_lowerer::LowerSetupStageState setupStage{};
  setupStage.outModule = &out;
  setupStage.errorLocator = &errorLocator;
  if (!ir_lowerer::runLowerSetupStage(
          {
              .program = &program,
              .semanticProgram = semanticProgram,
              .expandedSource = expandedSource,
              .entryPath = &entryPath,
              .defaultEffects = &defaultEffects,
              .entryDefaultEffects = &entryDefaultEffects,
              .validationTarget = validationTarget,
              .outModule = &out,
              .libraryRoots = libraryRoots,
              .userSourceColumns = userSourceColumns,
              .skipUnloweredLibraryRoots = skipUnloweredLibraryRoots,
          },
          setupStage,
          error)) {
    if (error.empty()) {
      error = "IR lowerer setup failed without diagnostic";
    }
    return false;
  }

  setupStage.loweringNotes = loweringNotes;
  const Definition *entryDef = setupStage.entryDef;
  auto &defMap = setupStage.defMap;
  auto &structNames = setupStage.structNames;
  IrFunction &function = setupStage.function;
  bool &sawReturn = setupStage.sawReturn;
  LocalMap &locals = setupStage.locals;
  int32_t &nextLocal = setupStage.nextLocal;
  int32_t &onErrorTempCounter = setupStage.onErrorTempCounter;
  auto &stringTable = setupStage.stringTable;
  auto &instructionSourceRangesByFunction = setupStage.instructionSourceRangesByFunction;
  auto &functionSyntaxProvenanceByName = setupStage.functionSyntaxProvenanceByName;
  auto &fileScopeStack = setupStage.fileScopeStack;
  auto &currentOnError = setupStage.currentOnError;
  auto &currentReturnResult = setupStage.currentReturnResult;
  auto &setupLocalsOrchestration = setupStage.setupLocalsOrchestration;

  const auto &entryReturnConfig = setupLocalsOrchestration.entryReturnConfig;
  bool returnsVoid = entryReturnConfig.returnsVoid;
  ResultReturnInfo entryResultInfo = entryReturnConfig.resultInfo;
  bool entryHasResultInfo = entryReturnConfig.hasResultInfo;

  const auto &runtimeErrorAndStringLiteralSetup = setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup;
  (void)runtimeErrorAndStringLiteralSetup;

  const auto &entryCountAccessSetup = setupLocalsOrchestration.entryCountAccessSetup;
  const auto &countAccessClassifiers = entryCountAccessSetup.classifiers;
  auto isArrayCountCall = countAccessClassifiers.isArrayCountCall;
  auto isVectorCapacityCall = countAccessClassifiers.isVectorCapacityCall;
  auto isStringCountCall = countAccessClassifiers.isStringCountCall;

  const auto &entryCallOnErrorSetup = setupLocalsOrchestration.entryCallOnErrorSetup;
  const auto &callResolutionAdapters = entryCallOnErrorSetup.callResolutionAdapters;
  auto resolveExprPath = callResolutionAdapters.resolveExprPath;
  auto isTailCallCandidate = callResolutionAdapters.isTailCallCandidate;
  if (entryCallOnErrorSetup.hasTailExecution) {
    function.metadata.instrumentationFlags |= InstrumentationTailExecution;
  }
  OnErrorByDefinition onErrorByDef = entryCallOnErrorSetup.onErrorByDefinition;

  const auto &setupMathResolvers = setupLocalsOrchestration.setupMathResolvers;
  (void)setupMathResolvers;

  const auto &bindingTypeAdapters = setupLocalsOrchestration.bindingTypeAdapters;
  auto isBindingMutable = bindingTypeAdapters.isBindingMutable;
  auto setReferenceArrayInfo = bindingTypeAdapters.setReferenceArrayInfo;
  auto bindingKind = bindingTypeAdapters.bindingKind;
  auto hasExplicitBindingTypeTransform = bindingTypeAdapters.hasExplicitBindingTypeTransform;
  if (!hasExplicitBindingTypeTransform) {
    hasExplicitBindingTypeTransform = [](const Expr &expr) {
      return ir_lowerer::hasExplicitBindingTypeTransform(expr);
    };
  }
  auto isStringBinding = bindingTypeAdapters.isStringBinding;
  auto isFileErrorBinding = bindingTypeAdapters.isFileErrorBinding;
  auto bindingValueKind = bindingTypeAdapters.bindingValueKind;

  const auto &setupTypeAndStructTypeAdapters = setupLocalsOrchestration.setupTypeAndStructTypeAdapters;
  (void)setupTypeAndStructTypeAdapters;

  const auto &structArrayInfoAdapters = setupLocalsOrchestration.structArrayInfoAdapters;
  auto applyStructArrayInfo = structArrayInfoAdapters.applyStructArrayInfo;

  const auto &structSlotResolutionAdapters = setupLocalsOrchestration.structSlotResolutionAdapters;
  auto resolveStructSlotLayout = structSlotResolutionAdapters.resolveStructSlotLayout;
  // Element sizes of vector-of-struct fields for indexed access (IrLowererAccessTargetResolution.cpp).
  const ir_lowerer::ScopedVectorElementSlotCount vectorElementSlots(
      [&](const std::string &elementTypeText, const std::string &scope) {
        std::string text = elementTypeText;
        while (!text.empty() && text.back() == ' ') {
          text.pop_back();
        }
        if (text.empty()) {
          return int32_t{0};
        }
        // A name or generic instance the way a binding resolves it (imports, namespaces, `Holder<T>`).
        {
          std::string resolvedPath;
          ir_lowerer::StructSlotLayoutInfo layout;
          if (setupTypeAndStructTypeAdapters.structTypeResolutionAdapters.resolveStructTypeName(
                  text, scope, resolvedPath) &&
              resolveStructSlotLayout(resolvedPath, layout) && layout.totalSlots > 0) {
            return layout.totalSlots;
          }
        }
        // A full path as written; else the bare name in the innermost enclosing namespace that defines it.
        std::vector<std::string> candidates;
        if (text.front() == '/') {
          candidates.push_back(text);
        } else {
          std::string prefix = scope;
          while (!prefix.empty()) {
            candidates.push_back(prefix + "/" + text);
            const size_t slash = prefix.rfind('/');
            prefix = slash == std::string::npos ? std::string() : prefix.substr(0, slash);
          }
          candidates.push_back("/" + text);
        }
        for (const std::string &path : candidates) {
          ir_lowerer::StructSlotLayoutInfo layout;
          if (resolveStructSlotLayout(path, layout) && layout.totalSlots > 0) {
            return layout.totalSlots;
          }
        }
        return int32_t{0};
      });

  const auto &uninitializedResolutionAdapters = setupLocalsOrchestration.uninitializedResolutionAdapters;
  (void)uninitializedResolutionAdapters;

  auto applyStructValueInfo = setupLocalsOrchestration.applyStructValueInfo;

  ir_lowerer::LowerReturnEmitStageState returnEmitStage;
  if (!ir_lowerer::runLowerReturnEmitStage(
          {
              .setupStage = &setupStage,
              .onErrorByDef = &onErrorByDef,
              .diagnosticInfo = diagnosticInfo,
              .consumeStage =
                  [&](ir_lowerer::LowerReturnEmitStageState &activeReturnEmitStage,
                      std::string &stageError) {
                    auto &getReturnInfo = setupStage.inferenceSetupBootstrap.getReturnInfo;
                    auto &inferExprKind = setupStage.inferenceSetupBootstrap.inferExprKind;
                    auto &resolveMethodCallDefinition =
                        setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition;

                    auto &emitExpr = activeReturnEmitStage.emitExpr;
                    auto &emitStatement = activeReturnEmitStage.emitStatement;
                    auto &allocTempLocal = activeReturnEmitStage.allocTempLocal;
                    auto &activeInlineContext = activeReturnEmitStage.activeInlineContext;
                    auto &inlineStack = activeReturnEmitStage.inlineStack;
                    auto &appendInstructionSourceRange =
                        activeReturnEmitStage.appendInstructionSourceRange;
                    auto &emitFileScopeCleanup = activeReturnEmitStage.emitFileScopeCleanup;
                    auto &pushFileScope = activeReturnEmitStage.pushFileScope;
                    auto &popFileScope = activeReturnEmitStage.popFileScope;
                    auto &resolveDefinitionCall = activeReturnEmitStage.resolveDefinitionCall;
                    auto &emitInlineDefinitionCall =
                        activeReturnEmitStage.emitInlineDefinitionCall;

                    PerBodyLoweringResetState perBodyResetState{
                        onErrorTempCounter,
                        sawReturn,
                        activeInlineContext,
                        inlineStack,
                        fileScopeStack,
                        currentOnError,
                        currentReturnResult,
                        nextLocal,
                        setupStage.placeholderCallPopsByInstruction,
                    };

                    return ir_lowerer::runLowerStatementsCallsStage(
                        {
                            .program = &program,
                            .entryDef = entryDef,
                            .semanticProgram = semanticProgram,
                            .defaultEffects = &defaultEffects,
                            .entryDefaultEffects = &entryDefaultEffects,
                            .defMap = &defMap,
                            .structNames = &structNames,
                            .onErrorByDef = &onErrorByDef,
                            .stringTable = &stringTable,
                            .instructionSourceRangesByFunction = &instructionSourceRangesByFunction,
                            .functionSyntaxProvenanceByName = &functionSyntaxProvenanceByName,
                            .currentOnError = &currentOnError,
                            .currentReturnResult = &currentReturnResult,
                            .sawReturn = &sawReturn,
                            .nextLocal = &nextLocal,
                            .onErrorTempCounter = &onErrorTempCounter,
                            .returnsVoid = returnsVoid,
                            .entryHasResultInfo = entryHasResultInfo,
                            .entryResultInfo = &entryResultInfo,
                            .function = &function,
                            .nameLocals = userSourceColumns,
                            .locals = &locals,
                            .outModule = &out,
                            .inferExprKind =
                                [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                                  return inferExprKind(valueExpr, valueLocals);
                                },
                            .emitExpr =
                                [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                                  return emitExpr(valueExpr, valueLocals);
                                },
                            .emitStatement =
                                [&](const Expr &stmt, LocalMap &localsIn) {
                                  return emitStatement(stmt, localsIn);
                                },
                            .allocTempLocal = [&]() { return allocTempLocal(); },
                            .appendInstructionSourceRange = appendInstructionSourceRange,
                            .internString =
                                runtimeErrorAndStringLiteralSetup.stringLiteralHelpers.internString,
                            .pushFileScope = [&]() { pushFileScope(); },
                            .emitCurrentFileScopeCleanup =
                                [&]() { emitFileScopeCleanup(fileScopeStack.back()); },
                            .sharedReturnExits =
                                {
                                    .begin = activeReturnEmitStage.beginSharedReturnExits,
                                    .endsWithExit = activeReturnEmitStage.endsWithSharedReturnExit,
                                    .finish = activeReturnEmitStage.finishSharedReturnExits,
                                },
                            .popFileScope = [&]() { popFileScope(); },
                            .resolveExprPath =
                                [&](const Expr &valueExpr) { return resolveExprPath(valueExpr); },
                            .resolveMethodCallDefinition =
                                [&](const Expr &callExpr, const LocalMap &callLocals) {
                                  return resolveMethodCallDefinition(callExpr, callLocals);
                                },
                            .resolveDefinitionCall =
                                [&](const Expr &callExpr) {
                                  return resolveDefinitionCall(callExpr);
                                },
                            .getReturnInfo =
                                [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
                                  return getReturnInfo(definitionPath, returnInfo);
                                },
                            .emitInlineDefinitionCall =
                                [&](const Expr &callExpr,
                                    const Definition &def,
                                    const LocalMap &definitionLocals,
                                    bool expectValue) {
                                  return emitInlineDefinitionCall(
                                      callExpr, def, definitionLocals, expectValue);
                                },
                            .isTailCallCandidate =
                                [&](const Expr &expr) { return isTailCallCandidate(expr); },
                            .isStructDefinition =
                                [&](const Definition &def) { return isStructDefinition(def); },
                            .isArrayCountCall =
                                [&](const Expr &callExpr, const LocalMap &callLocals) {
                                  return isArrayCountCall(callExpr, callLocals);
                                },
                            .isStringCountCall =
                                [&](const Expr &callExpr, const LocalMap &callLocals) {
                                  return isStringCountCall(callExpr, callLocals);
                                },
                            .isVectorCapacityCall =
                                [&](const Expr &callExpr, const LocalMap &callLocals) {
                                  return isVectorCapacityCall(callExpr, callLocals);
                                },
                            .buildDefinitionCallContext =
                                [&](const Definition &def,
                                    int32_t &definitionNextLocal,
                                    LocalMap &definitionLocals,
                                    Expr &callExpr,
                                    std::string &callError) {
                                  return ir_lowerer::buildCallableDefinitionCallContext(
                                      def,
                                      structNames,
                                      definitionNextLocal,
                                      definitionLocals,
                                      callExpr,
                                      [&](const std::string &structPath,
                                          ir_lowerer::StructSlotLayoutInfo &layoutOut) {
                                        return resolveStructSlotLayout(structPath, layoutOut);
                                      },
                                      [&](const Expr &param,
                                          const LocalMap &localsForKindInference,
                                          LocalInfo &info,
                                          std::string &inferError) {
                                        return ir_lowerer::inferCallParameterLocalInfo(
                                            param,
                                            localsForKindInference,
                                            isBindingMutable,
                                            hasExplicitBindingTypeTransform,
                                            bindingKind,
                                            bindingValueKind,
                                            inferExprKind,
                                            isFileErrorBinding,
                                            setReferenceArrayInfo,
                                            applyStructArrayInfo,
                                            applyStructValueInfo,
                                            isStringBinding,
                                            info,
                                            inferError,
                                            [&](const Expr &nestedCallExpr,
                                                const LocalMap &nestedCallLocals) {
                                              return resolveMethodCallDefinition(
                                                  nestedCallExpr, nestedCallLocals);
                                            },
                                            [&](const Expr &nestedCallExpr) {
                                              return resolveDefinitionCall(nestedCallExpr);
                                            },
                                            [&](const std::string &definitionPath,
                                                ReturnInfo &returnInfo) {
                                              return getReturnInfo(definitionPath, returnInfo);
                                            },
                                            callResolutionAdapters.semanticProgram,
                                            &callResolutionAdapters.semanticProductTargets
                                                 .semanticIndex);
                                      },
                                      callError);
                                },
                            .resetDefinitionLoweringState = [&]() { perBodyResetState.reset(); },
                            .realCallEligibleOrder = &setupStage.realCallEligibleOrder,
                            .realCallReservationIndex = &setupStage.realCallReservationIndex,
                            .libraryRoots = libraryRoots,
                            .realCallAddressAbi = setupStage.realCallAllowStructs,
                            .registerOwnedParameters =
                                [&](const Definition &def,
                                    LocalMap &bodyLocals,
                                    std::string &ownError) {
                                  return ir_lowerer::registerRealCallOwnedParameters(
                                      def,
                                      bodyLocals,
                                      setupStage.defMap,
                                      [&](const std::string &structPath,
                                          ir_lowerer::StructSlotLayoutInfo &layoutOut) {
                                        return resolveStructSlotLayout(structPath, layoutOut);
                                      },
                                      [&](const std::string &typeName,
                                          const std::string &namespacePrefix,
                                          std::string &pathOut) {
                                        return setupTypeAndStructTypeAdapters
                                            .structTypeResolutionAdapters.resolveStructTypeName(
                                                typeName, namespacePrefix, pathOut);
                                      },
                                      [&](const std::string &structPath) -> const Definition * {
                                        ir_lowerer::SumHelpersContext sumHelpers(
                                            setupStage,
                                            returnEmitStage,
                                            callResolutionAdapters,
                                            ownError);
                                        const Definition *sumDef =
                                            sumHelpers.resolveSumDefinitionByPath(structPath);
                                        return sumDef != nullptr &&
                                                       sumHelpers.sumPayloadsNeedDestroy(*sumDef)
                                                   ? sumDef
                                                   : nullptr;
                                      },
                                      [&]() { return allocTempLocal(); },
                                      function.instructions,
                                      setupStage.dropEntries,
                                      fileScopeStack,
                                      ownError);
                                },
                            .realCallPackedResultSlots =
                                [&](const Definition &def) {
                                  return ir_lowerer::realCallPackedResultSlots(
                                      def,
                                      structNames,
                                      [&](const std::string &structPath,
                                          ir_lowerer::StructSlotLayoutInfo &layoutOut) {
                                        return resolveStructSlotLayout(structPath, layoutOut);
                                      });
                                },
                            .runtimeErrorsTrap = setupStage.runtimeErrorsTrap,
                            .refuseRuntimeErrorsInCalls =
                                validationTarget == IrValidationTarget::Glsl,
                            .entryReturnsVoidStorage =
                                &setupStage.setupLocalsOrchestration.entryReturnConfig.returnsVoid,
                            .realCallStructReturnStorage =
                                &setupStage.setupLocalsOrchestration.entryReturnConfig
                                     .realCallStructReturnLocal,
                        },
                        stageError);
                  },
          },
          returnEmitStage,
          error)) {
    if (error.empty()) {
      error = "IR lowering failed without diagnostic";
    }
    return false;
  }

  // The wasm emitters take structured control flow only, so they get the decode in place of the appended block. The GLSL
  // emitter keeps the entry's raw return value.
  if (out.entryIndex >= 0 && static_cast<size_t>(out.entryIndex) < out.functions.size()) {
    IrFunction &entryFunction = out.functions[static_cast<size_t>(out.entryIndex)];
    if (validationTarget == IrValidationTarget::Wasm ||
        validationTarget == IrValidationTarget::WasmBrowser) {
      ir_lowerer::applyEntryResultExitCodeStructured(*entryDef, defMap, entryFunction);
    } else if (validationTarget != IrValidationTarget::Glsl) {
      ir_lowerer::applyEntryResultExitCode(*entryDef, defMap, entryFunction);
    }
  }

  if (libraryRoots != nullptr && !ir_lowerer::removeLibraryEntryStub(out, error)) {
    return false;
  }

  out.inlineReport = ir_lowerer::buildInlineReport({
      .counter = &setupStage.inlineExpansionCounter,
      .definitionsByPath = &defMap,
      .structNames = &structNames,
      .realCallReservationIndex = &setupStage.realCallReservationIndex,
      .entryDefinition = entryDef,
      .inferredNonScalarResults = &setupStage.inferredNonScalarResults,
      .allowStructs = setupStage.realCallAllowStructs,
      .allowStrings = setupStage.realCallAllowStrings,
  });

  error.clear();
  loweringSucceeded = true;
  return true;
}

} // namespace primec
