#include <cstdlib>
#include "primec/support/BenchmarkSink.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "structs/IrLowererCLayoutStruct.h"
#include "primec/semantics/ExternDefinitions.h"
#include "statements/IrLowererReturnShapes.h"
#include "primec/ir/IrLowerer.h"
#include "flow/IrLowererEntryResultExit.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/frontend/StringLiteral.h"

#include "calls/IrLowererCallHelpers.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "calls/IrLowererFileWriteHelpers.h"
#include "core/IrLowererHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "access/IrLowererCountAccessHelpers.h"
#include "effects/IrLowererLowerEffects.h"
#include "core/IrLowererHirScope.h"
#include "core/IrLowererLibraryRoots.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "pipeline/IrLowererUnsupportedScalarScan.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerStatementsCallsStage.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "operators/IrLowererOperatorArithmeticHelpers.h"
#include "operators/IrLowererOperatorArcHyperbolicHelpers.h"
#include "operators/IrLowererOperatorClampMinMaxTrigHelpers.h"
#include "operators/IrLowererOperatorComparisonHelpers.h"
#include "operators/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "operators/IrLowererOperatorPowAbsSignHelpers.h"
#include "operators/IrLowererOperatorSaturateRoundingRootsHelpers.h"
#include "inference/IrLowererReturnInferenceHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "inference/IrLowererSetupInferenceHelpers.h"
#include "inline/IrLowererInlineReport.h"
#include "pipeline/IrLowererForeignStructChecks.h"
#include "bindings/IrLowererSetupLocalsHelpers.h"
#include "operators/IrLowererSetupMathHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "structs/IrLowererStructFieldBindingHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "structs/IrLowererStructReturnPathHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "bindings/IrLowererStorageResolution.h"
#include "strings/IrLowererStringLiteralHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "strings/IrLowererStringCallHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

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

bool exprUsesCLayoutBytes(const ir_lowerer::HirExprView &expr) {
  if (expr.kind() == ir_lowerer::HirExprKind::Call) {
    const std::string_view name = expr.name();
    if (name == "size_of" || name == "/std/intrinsics/memory/size_of" || name == "sliceBytes" ||
        name == "/std/ffi/sliceBytes") {
      return true;
    }
  }
  for (const auto &arg : expr.args()) {
    if (exprUsesCLayoutBytes(arg)) {
      return true;
    }
  }
  for (const auto &body : expr.bodyArguments()) {
    if (exprUsesCLayoutBytes(body)) {
      return true;
    }
  }
  return false;
}

} // namespace

bool IrLowerer::lower(const HirModule &hirModule,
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
                      bool skipUnloweredLibraryRoots,
                      bool cLayoutStructs) const {
  out = IrModule{};
  error.clear();
  const ir_lowerer::HirLoweringScope hirScope(hirModule);
  const ir_lowerer::HirProgramView programView(hirModule);
  // `PRIMEC_HIR_VIEW_COUNTS=1` reports where the views of this lowering answered from.
  struct ViewCountReport {
    ViewCountReport() {
      ir_lowerer::resetHirViewReadCounts();
    }
    ~ViewCountReport() {
      if (std::getenv("PRIMEC_HIR_VIEW_COUNTS") != nullptr) {
        const ir_lowerer::HirViewReadCounts counts = ir_lowerer::hirViewReadCounts();
        primec::support::emitBenchmarkLine(
            "hir_view_counts ast_expr=" + std::to_string(counts.astExprViews) +
            " hir_expr=" + std::to_string(counts.hirExprViews) +
            " ast_definition=" + std::to_string(counts.astDefinitionViews) +
            " built_expr=" + std::to_string(counts.builtExprViews) +
            " rejected_children=" + std::to_string(counts.rejectedBuiltChildren));
        for (const std::string &line : ir_lowerer::hirAstViewSites(60)) {
          primec::support::emitBenchmarkLine("hir_view_site " + line);
        }
      }
    }
  } viewCountReport;
  // Where the target runs LoadWidth, StoreWidth and AddressOfLocalBytes: the optimized C++ emitters and arm64 native.
  constexpr bool NativeRunsCBytes =
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
      true;
#else
      false;
#endif
  const bool targetHoldsCBytes =
      validationTarget == IrValidationTarget::OptCpp ||
      (NativeRunsCBytes && validationTarget == IrValidationTarget::Native);
  if (cLayoutStructs && !targetHoldsCBytes) {
    error = "--c-layout-structs needs --emit=optcpp, --emit=optexe or --emit=native";
    return false;
  }
  // `layout(c)` structs are C bytes on the optimized C++ emitters and on arm64 native; every other target keeps slots.
  // The VM runs C memory opcodes too (calls into C go through its foreign bridge), so a program that declares C functions
  // or queries C-layout byte sizes (`size_of` / `sliceBytes`) keeps its `layout(c)` structs as C bytes there as well;
  // one that does not keeps slots, as every VM program did.
  bool declaresForeignFunctions = false;
  if (validationTarget == IrValidationTarget::Vm) {
    for (const ir_lowerer::HirDefinitionView definition : programView.definitions) {
      if (isExternDefinition(definition) &&
          externMetadata(definition).symbol.rfind("__ps_", 0) != 0) {
        declaresForeignFunctions = true;
        break;
      }
      const std::string_view defPath = definition.fullPath;
      if (defPath.find("/sliceBytes") != std::string_view::npos &&
          defPath.find("__t") != std::string_view::npos) {
        declaresForeignFunctions = true;
        break;
      }
      if (defPath.rfind("/std/ffi/", 0) != 0) {
        for (const auto &stmt : definition.statements) {
          if (exprUsesCLayoutBytes(stmt)) {
            declaresForeignFunctions = true;
            break;
          }
        }
        if (declaresForeignFunctions) {
          break;
        }
      }
    }
  }
  const ir_lowerer::CLayoutStructsScope cLayoutScope(cLayoutStructs || targetHoldsCBytes ||
                                                     declaresForeignFunctions);
  const ir_lowerer::ScopedSoaVectorSpecializations soaSpecializations;
  const ir_lowerer::ScopedMapValueSpecializations mapValueSpecializations;
  const ir_lowerer::ScopedVectorElementResolver vectorElementResolver;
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

    ~LoweringDiagnosticScope() {
      if (!loweringSucceeded && !error.empty()) {
        if (const std::optional<DiagnosticSpan> span = errorLocator.spanOf(error)) {
          diagnosticSink.capturePrimarySpanIfUnset(*span);
        }
        error = ir_lowerer::markInternalLoweringError(ir_lowerer::userFacingLoweringError(error));
        diagnosticSink.setSummary(error);
      }
    }
  } loweringDiagnosticScope{diagnosticSink, error, loweringSucceeded, errorLocator};

  if (!hasHirPublishedFacts()) {
    error = "semantic product is required for IR lowering";
    return false;
  }

  if (const std::optional<std::string> unsupported =
          ir_lowerer::findUnsupportedFixedWidthScalar(hirModule)) {
    error = "unsupported scalar type " + *unsupported +
            ": only bindings, parameters, returns, literals, convert, comparisons, print and the "
            "wrapping operators run yet";
    return false;
  }

  ir_lowerer::LowerSetupStageState setupStage{};
  setupStage.outModule = &out;
  const ir_lowerer::CLayoutSetupScope cLayoutSetupScope(&setupStage);
  setupStage.errorLocator = &errorLocator;
  if (!ir_lowerer::runLowerSetupStage(
          {
              .program = &programView,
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
  HirDefinitionPtr entryDef = setupStage.entryDef;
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
                            .program = &programView,
                            .entryDef = entryDef,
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
                                [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
                                  return inferExprKind(valueExpr, valueLocals);
                                },
                            .emitExpr =
                                [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
                                  return emitExpr(valueExpr, valueLocals);
                                },
                            .emitStatement =
                                [&](const HirExprView &stmt, LocalMap &localsIn) {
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
                                [&](const HirExprView &valueExpr) {
                                  return resolveExprPath(valueExpr);
                                },
                            .resolveMethodCallDefinition =
                                [&](const HirExprView &callExpr, const LocalMap &callLocals) {
                                  return resolveMethodCallDefinition(callExpr, callLocals);
                                },
                            .resolveDefinitionCall =
                                [&](const HirExprView &callExpr) {
                                  return resolveDefinitionCall(callExpr);
                                },
                            .getReturnInfo =
                                [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
                                  return getReturnInfo(definitionPath, returnInfo);
                                },
                            .resolveStructSlotLayout =
                                [&](const std::string &structPath,
                                    ir_lowerer::StructSlotLayoutInfo &layoutOut) {
                                  return resolveStructSlotLayout(structPath, layoutOut);
                                },
                            .emitInlineDefinitionCall =
                                [&](const HirExprView &callExpr,
                                    const HirDefinitionView &def,
                                    const LocalMap &definitionLocals,
                                    bool expectValue) {
                                  return emitInlineDefinitionCall(
                                      callExpr, def, definitionLocals, expectValue);
                                },
                            .isTailCallCandidate =
                                [&](const HirExprView &expr) { return isTailCallCandidate(expr); },
                            .isStructDefinition =
                                [&](const HirDefinitionView &def) {
                                  return isStructDefinition(def);
                                },
                            .isArrayCountCall =
                                [&](const HirExprView &callExpr, const LocalMap &callLocals) {
                                  return isArrayCountCall(callExpr, callLocals);
                                },
                            .isStringCountCall =
                                [&](const HirExprView &callExpr, const LocalMap &callLocals) {
                                  return isStringCountCall(callExpr, callLocals);
                                },
                            .isVectorCapacityCall =
                                [&](const HirExprView &callExpr, const LocalMap &callLocals) {
                                  return isVectorCapacityCall(callExpr, callLocals);
                                },
                            .buildDefinitionCallContext =
                                [&](const HirDefinitionView &def,
                                    int32_t &definitionNextLocal,
                                    LocalMap &definitionLocals,
                                    HirBuiltExpr &callExpr,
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
                                      [&](const HirExprView &param,
                                          const LocalMap &localsForKindInference,
                                          LocalInfo &info,
                                          std::string &inferError) {
                                        return ir_lowerer::inferCallParameterLocalInfo(
                                            param,
                                            localsForKindInference,
                                            isBindingMutable,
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
                                            [&](const HirExprView &nestedCallExpr,
                                                const LocalMap &nestedCallLocals) {
                                              return resolveMethodCallDefinition(
                                                  nestedCallExpr, nestedCallLocals);
                                            },
                                            [&](const HirExprView &nestedCallExpr) {
                                              return resolveDefinitionCall(nestedCallExpr);
                                            },
                                            [&](const std::string &definitionPath,
                                                ReturnInfo &returnInfo) {
                                              return getReturnInfo(definitionPath, returnInfo);
                                            });
                                      },
                                      callError);
                                },
                            .resetDefinitionLoweringState = [&]() { perBodyResetState.reset(); },
                            .realCallEligibleOrder = &setupStage.realCallEligibleOrder,
                            .realCallReservationIndex = &setupStage.realCallReservationIndex,
                            .libraryRoots = libraryRoots,
                            .realCallAddressAbi = setupStage.realCallAllowStructs,
                            .registerOwnedParameters =
                                [&](const HirDefinitionView &def,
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
                                      [&](const std::string &structPath) -> HirDefinitionPtr {
                                        ir_lowerer::SumHelpersContext sumHelpers(
                                            setupStage,
                                            returnEmitStage,
                                            callResolutionAdapters,
                                            ownError);
                                        HirDefinitionPtr sumDef =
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
                                [&](const HirDefinitionView &def) {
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
                            .cLayoutOf =
                                [&](const std::string &path) {
                                  return flatCLayoutStruct(setupStage, path);
                                },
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

  out.foreignStructChecks = ir_lowerer::buildForeignStructChecks();

  error.clear();
  loweringSucceeded = true;
  return true;
}

} // namespace primec
