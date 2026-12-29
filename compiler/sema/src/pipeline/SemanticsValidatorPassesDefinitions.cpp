#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"
#include "effects/SemanticsArrayCopyEffect.h"

#include "pipeline/SemanticsWorkerSymbolMerge.h"
#include "definitions/SemanticsExternDeclarations.h"
#include "definitions/SemanticsFunctionAddressDeclarations.h"
#include "definitions/SemanticsShaderDefinitions.h"
#include "primec/semantics/FunctionAddressDefinitions.h"
#include "primec/semantics/ShaderDefinitions.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "primec/semantics/SemanticsDefinitionPartitioner.h"

#include "primec/support/BenchmarkSink.h"
#include "primec/support/CompileContext.h"
#include "pipeline/SemanticsDefinitionWorkerProbes.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <exception>
#include <iterator>
#include <fstream>
#include <iostream>
#include <sstream>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#if defined(__APPLE__)
#include <mach/mach.h>
#include <malloc/malloc.h>
#elif defined(__linux__)
#include <unistd.h>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#endif

namespace primec::semantics {

namespace {

std::atomic<std::size_t> liveDefinitionValidationWorkerThreads{0};

// Counts definition validation worker threads from their first statement until
// their thread_local state is destroyed, the last thing a thread does.
struct DefinitionValidationWorkerThreadLifetime {
  DefinitionValidationWorkerThreadLifetime() {
    liveDefinitionValidationWorkerThreads.fetch_add(1);
  }
  ~DefinitionValidationWorkerThreadLifetime() {
    liveDefinitionValidationWorkerThreads.fetch_sub(1);
  }
};

void markDefinitionValidationWorkerThread() {
  thread_local DefinitionValidationWorkerThreadLifetime lifetime;
  (void)lifetime;
}

uint64_t captureCurrentResidentBytes() {
#if defined(__APPLE__)
  mach_task_basic_info info{};
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(
          mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) ==
      KERN_SUCCESS) {
    return static_cast<uint64_t>(info.resident_size);
  }
  return 0;
#elif defined(__linux__)
  std::ifstream statm("/proc/self/statm");
  uint64_t pages = 0;
  uint64_t residentPages = 0;
  if (!(statm >> pages >> residentPages)) {
    return 0;
  }
  const long pageSize = sysconf(_SC_PAGESIZE);
  if (pageSize <= 0) {
    return 0;
  }
  return residentPages * static_cast<uint64_t>(pageSize);
#else
  return 0;
#endif
}

void relieveAllocatorPressure() {
#if defined(__APPLE__)
  (void)malloc_zone_pressure_relief(nullptr, 0);
#elif defined(__linux__) && defined(__GLIBC__)
  (void)malloc_trim(0);
#endif
}

bool isStructDefinition(const Definition &candidate) {
  for (const auto &transform : candidate.transforms) {
    if (transform.name == "sum") {
      return false;
    }
    if (isStructTransformName(transform.name)) {
      return true;
    }
  }
  return false;
}

} // namespace

std::size_t liveDefinitionValidationWorkerThreadsForTesting() {
  return liveDefinitionValidationWorkerThreads.load();
}

bool TypeChecker::publishPassesDefinitionsDiagnostic(const Expr *expr) {
  if (expr != nullptr) {
    diagnostics_.captureExprContext(*expr);
  } else if (diagnostics_.currentDefinition() != nullptr) {
    diagnostics_.captureDefinitionContext(*diagnostics_.currentDefinition());
  }
  return diagnostics_.publishCurrentStructuredDiagnosticNow();
}

bool TypeChecker::validateDefinitionsFromStableIndexResolver(
    std::size_t stableCount, const std::function<std::size_t(std::size_t)> &resolveStableIndex) {
  std::vector<SemanticDiagnosticRecord> collectedRecords;
  const bool collectDiagnostics = diagnostics_.shouldCollectStructuredDiagnostics();
  const bool benchmarkPerDefinitionRss =
      std::getenv("PRIMEC_BENCHMARK_SEMANTIC_PER_DEFINITION_RSS") != nullptr;
  const bool forceAllocatorReliefEachDefinition =
      std::getenv("PRIMEC_BENCHMARK_SEMANTIC_FORCE_DEFINITION_RELIEF") != nullptr;
  const bool disableAllocatorRelief =
      std::getenv("PRIMEC_DISABLE_SEMANTIC_ALLOCATOR_RELIEF") != nullptr;
  uint64_t lastAllocatorReliefRss = 0;
  auto maybeRelieveAllocatorPressure = [&](uint64_t rssNow, bool force) {
    if (disableAllocatorRelief || rssNow == 0) {
      return;
    }
    constexpr uint64_t kReliefThresholdBytes = 256ull * 1024ull * 1024ull;
    constexpr uint64_t kReliefDeltaBytes = 24ull * 1024ull * 1024ull;
    if (!force && rssNow < kReliefThresholdBytes) {
      return;
    }
    if (!force && lastAllocatorReliefRss != 0 &&
        rssNow < lastAllocatorReliefRss + kReliefDeltaBytes) {
      return;
    }
    relieveAllocatorPressure();
    lastAllocatorReliefRss = captureCurrentResidentBytes();
  };
  auto resetDefinitionInferenceCaches = [&]() {
    nameResolver_.resetCallTargetResolutionScratch();
    inference_.resetDefinitionCaches();
    state_.localBindingMemoRevisionByIdentity.clear();
    state_.localBindingMemoRevisionByIdentity.rehash(0);
  };
  struct DefinitionRssRecord {
    std::string fullPath;
    uint64_t rssBefore = 0;
    uint64_t rssAfter = 0;
    int64_t rssDelta = 0;
    uint64_t wallNanos = 0;
    bool ok = false;
  };
  std::vector<DefinitionRssRecord> definitionRssRecords;
  if (benchmarkPerDefinitionRss) {
    definitionRssRecords.reserve(stableCount);
  }
  auto buildDefinitionValidationSliceContext = [&](const Definition &def,
                                                   DefinitionValidationSliceContext &out) -> bool {
    out = {};
    out.definition = &def;
    out.params = &state_.paramsByDef[def.fullPath];
    if (!inference_.makeDefinitionValidationState(def, out.validationState)) {
      return false;
    }
    for (const auto &param : *out.params) {
      out.locals.emplace(param.name, param.binding);
    }
    auto kindIt = state_.returnKinds.find(def.fullPath);
    if (kindIt != state_.returnKinds.end()) {
      out.returnKind = kindIt->second;
    }
    return true;
  };
  auto validateDefinition = [&](const Definition &def) -> bool {
    auto failPassesDefinitionsDiagnostic = [&](const Expr *expr, std::string message) -> bool {
      return diagnostics_.failInContext(expr, diagnostics_.currentDefinition(), std::move(message));
    };
    DefinitionValidationSliceContext definitionContext;
    if (!buildDefinitionValidationSliceContext(def, definitionContext)) {
      if (diagnostics_.error().empty()) {
        return failPassesDefinitionsDiagnostic(
            nullptr, "definition validation context setup failed on " + def.fullPath);
      }
      return false;
    }
    SemanticDiagnostics::WorkerLocalDefinitionValidationScope definitionScope(
        diagnostics_, state_.currentValidationState, definitionContext);
    if (!effectChecker_.validateCapabilitiesSubset(
            def.transforms, def.fullPath, effectCallerContext())) {
      if (diagnostics_.error().empty()) {
        return failPassesDefinitionsDiagnostic(
            nullptr, "validateCapabilitiesSubset failed on " + def.fullPath);
      }
      return false;
    }
    if (const std::string externNamespace = externNamespaceProblem(def); !externNamespace.empty()) {
      return failPassesDefinitionsDiagnostic(nullptr, externNamespace + ": " + def.fullPath);
    }
    if (isSumDefinition(def)) {
      return true;
    }
    const auto &defParams = *definitionContext.params;
    if (isHostDefinition(def)) {
      // Host declarations are signatures only: they lower to CallHost and have
      // no body to validate. Keep the signature to primitives the VM can pass.
      auto failHost = [&](const std::string &detail) {
        return failPassesDefinitionsDiagnostic(nullptr, detail + ": " + def.fullPath);
      };
      if (!def.templateArgs.empty()) {
        return failHost("host definition cannot be generic");
      }
      if (!def.statements.empty() || def.returnExpr.has_value()) {
        return failHost("host definition must have an empty body");
      }
      if (state_.structNames.count(def.fullPath) > 0 ||
          state_.structNames.count(def.namespacePrefix) > 0) {
        return failHost("host definition must be a free function");
      }
      bool hasExplicitReturn = false;
      for (const auto &transform : def.transforms) {
        hasExplicitReturn = hasExplicitReturn || transform.name == "return";
      }
      if (!hasExplicitReturn) {
        return failHost("host definition requires an explicit return type");
      }
      bool bytePointerReturn = false;
      for (const auto &transform : def.transforms) {
        if (transform.name == "return" && transform.templateArgs.size() == 1 &&
            (isHostBytePointerTypeText(transform.templateArgs.front()) ||
             isHostStringTypeText(transform.templateArgs.front()))) {
          bytePointerReturn = true;
        }
      }
      switch (bytePointerReturn ? ReturnKind::UInt64 : definitionContext.returnKind) {
      case ReturnKind::Int:
      case ReturnKind::Int64:
      case ReturnKind::UInt64:
      case ReturnKind::UInt8:
      case ReturnKind::Int8:
      case ReturnKind::Int16:
      case ReturnKind::UInt16:
      case ReturnKind::UInt32:
      case ReturnKind::Float32:
      case ReturnKind::Float64:
      case ReturnKind::Bool:
      case ReturnKind::Void:
        break;
      case ReturnKind::String:
        return failHost("run-time text requires String: a host function returns text as String, a "
                        "string is static text");
      default:
        return failHost("host definition return type must be i32, i64, u64, u8, f32, f64, bool, "
                        "String, or void");
      }
      const bool channelIntrinsic = isChannelIntrinsicHostPath(def.fullPath);
      const bool atomicIntrinsic = isAtomicIntrinsicHostPath(def.fullPath) ||
                                   isMutexIntrinsicHostPath(def.fullPath) || channelIntrinsic;
      for (const auto &param : defParams) {
        if (param.defaultExpr != nullptr) {
          return failHost("host definition parameter cannot have a default: " + param.name);
        }
        // An atomic or lock operation of /std/sync takes its cell as a Pointer<i64>; a condition wait takes the
        // condition slot and the lock slot.
        const bool atomicCellParam =
            atomicIntrinsic && (channelIntrinsic || &param == &defParams.front()) &&
            param.binding.typeName == "Pointer" && param.binding.typeTemplateArg == "i64";
        const bool bytePointerParam =
            atomicCellParam ||
            (param.binding.typeName == "Pointer" && param.binding.typeTemplateArg == "u8") ||
            (isHostStringTypeText(param.binding.typeName) && param.binding.typeTemplateArg.empty());
        if (param.binding.isMutable ||
            (!bytePointerParam && (!canonicalHostTypeName(param.binding.typeName).has_value() ||
                                   !param.binding.typeTemplateArg.empty()))) {
          return failHost("host definition parameter must be i32, i64, u64, f32, f64, bool, or "
                          "string (or i8, i16, u16, u32): " +
                          param.name);
        }
      }
      // A `Pointer<u8>` reaches the host as a byte pointer whose length is the next parameter
      // (docs/spec/host-and-core-library.md). The runtime's own `__pstext_*` functions keep their raw addresses.
      if (def.name.rfind("__pstext_", 0) != 0) {
        for (size_t i = 0; i < defParams.size(); ++i) {
          const auto &param = defParams[i];
          if (param.binding.typeName != "Pointer" || param.binding.typeTemplateArg != "u8") {
            continue;
          }
          const bool lengthFollows = i + 1 < defParams.size() &&
                                     defParams[i + 1].binding.typeName == "u64" &&
                                     defParams[i + 1].binding.typeTemplateArg.empty();
          if (!lengthFollows) {
            return failHost(
                "host definition Pointer<u8> parameter must be followed by its u64 length: " +
                param.name);
          }
        }
      }
      return true;
    }
    if (isExternDefinition(def)) {
      // A foreign declaration is a signature only: no body to validate.
      const bool isFree = state_.structNames.count(def.fullPath) == 0 &&
                          state_.structNames.count(def.namespacePrefix) == 0;
      const std::string problem = externDeclarationProblem(def, isFree);
      if (!problem.empty()) {
        return failPassesDefinitionsDiagnostic(nullptr, problem + ": " + def.fullPath);
      }
      for (const auto &param : defParams) {
        if (param.defaultExpr != nullptr &&
            !exprs_.validateExpr(defParams, definitionContext.locals, *param.defaultExpr)) {
          if (diagnostics_.error().empty()) {
            return failPassesDefinitionsDiagnostic(
                param.defaultExpr, "default expression validation failed on " + def.fullPath);
          }
          return false;
        }
      }
      return true;
    }
    if (isImportedDefinition(def)) {
      // An imported declaration is a signature of a library function: no body to validate, an explicit return type.
      auto failImported = [&](const std::string &detail) {
        return failPassesDefinitionsDiagnostic(nullptr, detail + ": " + def.fullPath);
      };
      if (importedLibraryName(def).empty() || importedTransform(def)->templateArgs.size() != 0) {
        return failImported("imported takes one library name, as in imported(ui)");
      }
      if (!def.templateArgs.empty()) {
        return failImported("imported declaration cannot be generic");
      }
      if (!def.statements.empty() || def.returnExpr.has_value()) {
        return failImported("imported declaration must have an empty body");
      }
      if (std::none_of(def.transforms.begin(),
                       def.transforms.end(),
                       [](const Transform &transform) { return transform.name == "return"; })) {
        return failImported("imported declaration requires an explicit return type");
      }
      for (const auto &param : defParams) {
        if (param.defaultExpr != nullptr &&
            !exprs_.validateExpr(defParams, definitionContext.locals, *param.defaultExpr)) {
          if (diagnostics_.error().empty()) {
            return failPassesDefinitionsDiagnostic(
                param.defaultExpr, "default expression validation failed on " + def.fullPath);
          }
          return false;
        }
      }
      return true;
    }
    if (isIndirectCallDefinition(def) || isFunctionAddressDefinition(def)) {
      // The function address markers are signatures only: the lowerer turns a call of one into an opcode.
      const std::string problem =
          functionAddressDeclarationProblem(def, defParams, [&](const std::string &path) {
            return state_.paramsByDef.count(path) != 0;
          });
      return problem.empty() ||
             failPassesDefinitionsDiagnostic(nullptr, problem + ": " + def.fullPath);
    }
    if (hasShaderTransform(def)) {
      const CStructLookup structLookup = programCStructLookup(state_.program.definitions);
      const std::string problem =
          shaderDeclarationProblem(def, defParams, structLookup, state_.entryPath);
      if (!problem.empty()) {
        return failPassesDefinitionsDiagnostic(nullptr, problem + ": " + def.fullPath);
      }
    }
    if (state_.structNames.count(def.fullPath) == 0) {
      std::vector<const Definition *> localGeneratedStructs;
      for (const Definition &candidate : state_.program.definitions) {
        if (candidate.isNested && candidate.namespacePrefix == def.fullPath &&
            state_.structNames.count(candidate.fullPath) > 0) {
          localGeneratedStructs.push_back(&candidate);
        }
      }
      if (!localGeneratedStructs.empty()) {
        auto shadowsLocalGeneratedStruct = [&](const std::string &name) {
          return std::any_of(localGeneratedStructs.begin(),
                             localGeneratedStructs.end(),
                             [&](const Definition *candidate) {
                               return candidate != nullptr && candidate->name == name;
                             });
        };
        for (const auto &param : defParams) {
          if (shadowsLocalGeneratedStruct(param.name)) {
            return failPassesDefinitionsDiagnostic(
                nullptr, "local generated struct name shadows parameter: " + param.name);
          }
        }
        for (const Expr &stmt : def.statements) {
          if (stmt.isBinding && shadowsLocalGeneratedStruct(stmt.name())) {
            return failPassesDefinitionsDiagnostic(
                &stmt, "local generated struct name shadows local binding: " + stmt.name());
          }
        }
      }
    }
    state_.observeLocalMapSize(definitionContext.locals.size());
    for (const auto &param : defParams) {
      if (param.defaultExpr == nullptr) {
        continue;
      }
      if (!exprs_.validateExpr(defParams, definitionContext.locals, *param.defaultExpr)) {
        if (diagnostics_.error().empty()) {
          return failPassesDefinitionsDiagnostic(
              param.defaultExpr, "default expression validation failed on " + def.fullPath);
        }
        return false;
      }
    }
    if (isLifecycleHelperName(def.fullPath) && definitionContext.returnKind != ReturnKind::Void) {
      return failPassesDefinitionsDiagnostic(nullptr,
                                             "lifecycle helpers must return void: " + def.fullPath);
    }
    const std::optional<OnErrorHandler> &onErrorHandler =
        state_.currentValidationState.context.onError;
    if (onErrorHandler.has_value() &&
        (!state_.currentValidationState.context.resultType.has_value() ||
         !state_.currentValidationState.context.resultType->isResult) &&
        definitionContext.returnKind != ReturnKind::Int) {
      return failPassesDefinitionsDiagnostic(
          nullptr, "on_error requires Result or int return type on " + def.fullPath);
    }
    if (onErrorHandler.has_value() &&
        state_.currentValidationState.context.resultType.has_value() &&
        state_.currentValidationState.context.resultType->isResult &&
        !inference_.errorTypesMatch(onErrorHandler->errorType,
                                    state_.currentValidationState.context.resultType->errorType,
                                    def.namespacePrefix)) {
      return failPassesDefinitionsDiagnostic(nullptr,
                                             "on_error error type mismatch on " + def.fullPath);
    }
    if (onErrorHandler.has_value()) {
      OnErrorScope onErrorScope(state_, std::nullopt);
      for (const auto &arg : state_.currentValidationState.context.onError->boundArgs) {
        if (!exprs_.validateExpr(defParams, definitionContext.locals, arg)) {
          if (diagnostics_.error().empty()) {
            return failPassesDefinitionsDiagnostic(
                &arg, "on_error bound-arg validation failed on " + def.fullPath);
          }
          return false;
        }
      }
    }
    // A `copy` array or vector parameter copies its argument into a heap buffer on entry.
    for (const ParameterInfo &param : defParams) {
      if (isCopiedCollectionParameter(param.binding, def.instanceTemplateArgs) &&
          !effectChecker_.requireEffect("heap_alloc", effectCallerContext())) {
        const auto paramIt =
            std::find_if(def.parameters.begin(), def.parameters.end(), [&](const Expr &candidate) {
              return candidate.name() == param.name;
            });
        return failPassesDefinitionsDiagnostic(
            paramIt != def.parameters.end() ? &*paramIt : nullptr,
            "copy parameter " + param.name +
                " copies its argument into a heap buffer and requires heap_alloc effect");
      }
    }
    OnErrorScope onErrorScope(state_, onErrorHandler);
    // The parser keeps the last top-level `return(value)` both as a statement and as `returnExpr`, and both are
    // validated. The task handles as they were before that statement let the second visit see the same handles, so a
    // `wait` in the return value consumes its handle once.
    BorrowCheckerState &borrowState = state_.currentValidationState.borrowState;
    std::optional<decltype(borrowState.taskHandles)> taskHandlesBeforeReturn;
    for (size_t stmtIndex = 0; stmtIndex < def.statements.size(); ++stmtIndex) {
      const Expr &stmt = def.statements[stmtIndex];
      if (isReturnCall(stmt)) {
        taskHandlesBeforeReturn = borrowState.taskHandles;
      }
      BorrowContinuationScope continuationScope(borrowState, &stmt);
      continuationScope.push(&def.statements, stmtIndex + 1);
      if (!statements_.validateStatement(defParams,
                                         definitionContext.locals,
                                         stmt,
                                         definitionContext.returnKind,
                                         true,
                                         true,
                                         &definitionContext.sawReturn,
                                         def.namespacePrefix,
                                         &def.statements,
                                         stmtIndex,
                                         true)) {
        if (diagnostics_.error().empty()) {
          return failPassesDefinitionsDiagnostic(&stmt,
                                                 "statement validation failed on " + def.fullPath);
        }
        return false;
      }
      state_.observeLocalMapSize(definitionContext.locals.size());
      borrowChecker_.expireReferenceBorrowsForRanges(
          defParams, definitionContext.locals, borrowState.tailLivenessRanges, borrowState);
    }
    if (def.returnExpr.has_value()) {
      bool handledTargetTypedSumReturn = false;
      auto returnStructIt = state_.returnStructs.find(def.fullPath);
      if (returnStructIt != state_.returnStructs.end() &&
          !exprs_.validateTargetTypedSumInitializer(returnStructIt->second,
                                                    *def.returnExpr,
                                                    defParams,
                                                    definitionContext.locals,
                                                    def.namespacePrefix,
                                                    handledTargetTypedSumReturn)) {
        return false;
      }
      std::optional<decltype(borrowState.taskHandles)> taskHandlesAfterReturn;
      if (taskHandlesBeforeReturn.has_value()) {
        taskHandlesAfterReturn = std::move(borrowState.taskHandles);
        borrowState.taskHandles = std::move(*taskHandlesBeforeReturn);
      }
      BorrowContinuationScope returnContinuationScope(borrowState, &*def.returnExpr);
      const bool returnExprValid =
          handledTargetTypedSumReturn ||
          exprs_.validateExpr(defParams, definitionContext.locals, *def.returnExpr);
      if (taskHandlesAfterReturn.has_value()) {
        borrowState.taskHandles = std::move(*taskHandlesAfterReturn);
      }
      if (!returnExprValid) {
        if (diagnostics_.error().empty()) {
          return failPassesDefinitionsDiagnostic(
              &*def.returnExpr, "return expression validation failed on " + def.fullPath);
        }
        return false;
      }
      definitionContext.sawReturn = true;
    }
    if (definitionContext.sawReturn && definitionHasNeverReturn(def)) {
      return failPassesDefinitionsDiagnostic(
          nullptr, "never-returning definition cannot contain return on " + def.fullPath);
    }
    if (definitionContext.returnKind != ReturnKind::Void && !isStructDefinition(def)) {
      bool allPathsReturn =
          def.returnExpr.has_value() || statements_.blockAlwaysReturns(def.statements);
      if (!allPathsReturn) {
        return failPassesDefinitionsDiagnostic(
            nullptr,
            definitionContext.sawReturn
                ? "not all control paths return in " + def.fullPath + " (missing return statement)"
                : "missing return statement in " + def.fullPath);
      }
    }
    bool shouldCheckUninitialized = (definitionContext.returnKind == ReturnKind::Void);
    if (definitionContext.returnKind != ReturnKind::Void && !isStructDefinition(def)) {
      shouldCheckUninitialized =
          def.returnExpr.has_value() || statements_.blockAlwaysReturns(def.statements);
    }
    if (shouldCheckUninitialized) {
      std::optional<std::string> uninitError =
          validateUninitializedDefiniteState(defParams, def.statements);
      if (uninitError.has_value()) {
        return failPassesDefinitionsDiagnostic(nullptr, *std::move(uninitError));
      }
    }
    if (!borrowChecker_.validateNoLiveTaskHandlesAtDefinitionEnd(borrowReadContext())) {
      return false;
    }
    return true;
  };

  for (std::size_t stableOrdinal = 0; stableOrdinal < stableCount; ++stableOrdinal) {
    const std::size_t stableIndex = resolveStableIndex(stableOrdinal);
    const Definition &def = state_.program.definitions[stableIndex];
    const uint64_t rssBefore = benchmarkPerDefinitionRss ? captureCurrentResidentBytes() : 0;
    const auto wallStart = benchmarkPerDefinitionRss ? std::chrono::steady_clock::now()
                                                     : std::chrono::steady_clock::time_point{};
    diagnostics_.clearStructuredDiagnosticContext();
    if (collectDiagnostics) {
      ValidationStateScope validationContextScope(state_.currentValidationState,
                                                  inference_.buildDefinitionValidationState(def));
      std::vector<SemanticDiagnosticRecord> intraDefinitionRecords;
      collectDefinitionIntraBodyCallDiagnostics(def, intraDefinitionRecords);
      if (!intraDefinitionRecords.empty()) {
        diagnostics_.rememberFirstCollectedDiagnosticMessage(
            intraDefinitionRecords.front().message);
        collectedRecords.insert(collectedRecords.end(),
                                std::make_move_iterator(intraDefinitionRecords.begin()),
                                std::make_move_iterator(intraDefinitionRecords.end()));
        if (benchmarkPerDefinitionRss) {
          const uint64_t rssAfter = captureCurrentResidentBytes();
          const auto wallEnd = std::chrono::steady_clock::now();
          definitionRssRecords.push_back(DefinitionRssRecord{
              def.fullPath,
              rssBefore,
              rssAfter,
              static_cast<int64_t>(rssAfter) - static_cast<int64_t>(rssBefore),
              static_cast<uint64_t>(
                  std::chrono::duration_cast<std::chrono::nanoseconds>(wallEnd - wallStart)
                      .count()),
              true,
          });
        }
        resetDefinitionInferenceCaches();
        continue;
      }
    }
    if (const auto *onlyDefs = CompileContext::current().onlyValidateDefinitions;
        onlyDefs != nullptr && onlyDefs->count(def.fullPath) == 0) {
      continue;
    }
    const bool ok = validateDefinition(def);
    if (!ok) {
      if (!collectDiagnostics) {
        if (benchmarkPerDefinitionRss) {
          const uint64_t rssAfter = captureCurrentResidentBytes();
          const auto wallEnd = std::chrono::steady_clock::now();
          definitionRssRecords.push_back(DefinitionRssRecord{
              def.fullPath,
              rssBefore,
              rssAfter,
              static_cast<int64_t>(rssAfter) - static_cast<int64_t>(rssBefore),
              static_cast<uint64_t>(
                  std::chrono::duration_cast<std::chrono::nanoseconds>(wallEnd - wallStart)
                      .count()),
              false,
          });
        }
        resetDefinitionInferenceCaches();
        return false;
      }
      diagnostics_.moveCurrentStructuredDiagnosticTo(collectedRecords);
    }
    if (benchmarkPerDefinitionRss) {
      const uint64_t rssAfter = captureCurrentResidentBytes();
      const auto wallEnd = std::chrono::steady_clock::now();
      definitionRssRecords.push_back(DefinitionRssRecord{
          def.fullPath,
          rssBefore,
          rssAfter,
          static_cast<int64_t>(rssAfter) - static_cast<int64_t>(rssBefore),
          static_cast<uint64_t>(
              std::chrono::duration_cast<std::chrono::nanoseconds>(wallEnd - wallStart).count()),
          ok,
      });
      maybeRelieveAllocatorPressure(rssAfter, forceAllocatorReliefEachDefinition);
    } else if ((stableOrdinal & 0x7u) == 0x7u) {
      maybeRelieveAllocatorPressure(captureCurrentResidentBytes(),
                                    forceAllocatorReliefEachDefinition);
    }
    resetDefinitionInferenceCaches();
  }

  if (benchmarkPerDefinitionRss) {
    std::vector<DefinitionRssRecord> sortedRecords = definitionRssRecords;
    std::sort(sortedRecords.begin(),
              sortedRecords.end(),
              [](const DefinitionRssRecord &left, const DefinitionRssRecord &right) {
                if (left.rssDelta != right.rssDelta) {
                  return left.rssDelta > right.rssDelta;
                }
                return left.wallNanos > right.wallNanos;
              });
    const size_t limit = std::min<size_t>(10, sortedRecords.size());
    std::ostringstream line;
    line << "[benchmark-semantic-definition-rss-top] {\"count\":" << definitionRssRecords.size()
         << ",\"top\":[";
    for (size_t i = 0; i < limit; ++i) {
      if (i > 0) {
        line << ",";
      }
      const DefinitionRssRecord &record = sortedRecords[i];
      line << "{\"path\":\"" << record.fullPath << "\",\"rss_before\":" << record.rssBefore
           << ",\"rss_after\":" << record.rssAfter << ",\"rss_delta\":" << record.rssDelta
           << ",\"wall_nanos\":" << record.wallNanos << ",\"ok\":" << (record.ok ? "true" : "false")
           << "}";
    }
    line << "]}";
    primec::support::emitBenchmarkLine(line.str());
  }

  if (!diagnostics_.finalizeCollectedStructuredDiagnostics(collectedRecords)) {
    return false;
  }

  return true;
}

bool TypeChecker::validateDefinitionsForStableIndices(
    const std::vector<std::size_t> &stableIndices) {
  return validateDefinitionsFromStableIndexResolver(
      stableIndices.size(),
      [&](std::size_t stableOrdinal) { return stableIndices[stableOrdinal]; });
}

bool TypeChecker::validateDefinitionsForStableRange(std::size_t stableOrderOffset,
                                                    std::size_t stableOrderCount) {
  const std::size_t declarationCount =
      state_.validationPlan->definitionPrepass.declarationsInStableOrder.size();
  if (stableOrderCount == 0 || stableOrderOffset >= declarationCount) {
    return true;
  }

  const std::size_t boundedCount = std::min(stableOrderCount, declarationCount - stableOrderOffset);
  return validateDefinitionsFromStableIndexResolver(boundedCount, [&](std::size_t stableOrdinal) {
    return state_.validationPlan->definitionPrepass
        .declarationsInStableOrder[stableOrderOffset + stableOrdinal]
        .stableIndex;
  });
}

bool TypeChecker::runDefinitionValidationWorkerChunk(std::size_t stableOrderOffset,
                                                     std::size_t stableOrderCount) {
  auto runStage = [&](const char *stageName, auto &&fn) {
    try {
      const bool ok = fn();
      if (!ok && diagnostics_.error().empty()) {
        return diagnostics_.failUncontextualizedDiagnostic(std::string(stageName) +
                                                           " failed without diagnostic");
      }
      return ok;
    } catch (...) {
      return diagnostics_.failUncontextualizedDiagnostic(
          std::string("semantic validator exception in ") + stageName);
    }
  };
  if (!runStage("buildDefinitionMaps", [&] { return buildDefinitionMaps(); })) {
    return false;
  }
  if (!runStage("inferUnknownReturnKinds", [&] { return inference_.inferUnknownReturnKinds(); })) {
    return false;
  }
  if (!runStage("validateTraitConstraints", [&] { return validateTraitConstraints(); })) {
    return false;
  }
  if (!runStage("validateStructLayouts", [&] { return validateStructLayouts(); })) {
    return false;
  }
  return runStage("validateDefinitionsChunk", [&] {
    return validateDefinitionsForStableRange(stableOrderOffset, stableOrderCount);
  });
}

bool TypeChecker::validateDefinitions() {
  const std::size_t declarationCount =
      state_.validationPlan->definitionPrepass.declarationsInStableOrder.size();
  if (state_.benchmarkSemanticDefinitionValidationWorkerCount <= 1 || declarationCount < 2) {
    return validateDefinitionsForStableRange(0, declarationCount);
  }

  const std::size_t partitionCount =
      static_cast<std::size_t>(state_.benchmarkSemanticDefinitionValidationWorkerCount);
  const bool collectDiagnostics = diagnostics_.shouldCollectStructuredDiagnostics();
  std::vector<DefinitionPartitionChunk> partitions =
      partitionDefinitionsDeterministic(state_.validationPlan->definitionPrepass, partitionCount);
  if (partitions.size() <= 1) {
    return validateDefinitionsForStableRange(0, declarationCount);
  }

  std::vector<const DefinitionPartitionChunk *> workerChunks;
  workerChunks.reserve(partitions.size());
  for (const DefinitionPartitionChunk &chunk : partitions) {
    if (chunk.stableOrderCount != 0) {
      workerChunks.push_back(&chunk);
    }
  }
  if (workerChunks.size() <= 1) {
    return validateDefinitionsForStableRange(0, declarationCount);
  }

  // Workers are std::threads joined before this function returns.
  // libc++'s std::async detaches its thread, so a worker could still be
  // tearing down its thread state after the result was handed over. That
  // state (the std::thread start tuple and libc++'s __thread_struct) is
  // allocated on this thread, from its compile arena when one is active, and
  // a test binary resets that arena at the end of every TEST_CASE: the next
  // case reused the bytes while the exiting worker still read them.
  std::vector<SemanticDefinitionWorkerResultBundle> workerResults(workerChunks.size());
  std::vector<std::exception_ptr> workerExceptions(workerChunks.size());
  auto runWorker = [this](const DefinitionPartitionChunk &chunk,
                          SemanticDefinitionWorkerResultBundle &result) {
    markDefinitionValidationWorkerThread();
    return runDefinitionWorkerFn_(chunk, result);
  };
  {
    std::vector<std::thread> workers;
    workers.reserve(workerChunks.size());
    struct JoinWorkers {
      std::vector<std::thread> &threads;
      ~JoinWorkers() {
        for (std::thread &thread : threads) {
          if (thread.joinable()) {
            thread.join();
          }
        }
      }
    } joinWorkers{workers};
    for (std::size_t i = 0; i < workerChunks.size(); ++i) {
      workers.emplace_back([&runWorker, &workerChunks, &workerResults, &workerExceptions, i] {
        try {
          if (!runWorker(*workerChunks[i], workerResults[i])) {
            workerResults[i].ok = false;
          }
        } catch (...) {
          workerExceptions[i] = std::current_exception();
        }
      });
    }
  }
  for (const std::exception_ptr &workerException : workerExceptions) {
    if (workerException) {
      std::rethrow_exception(workerException);
    }
  }
  std::ranges::sort(workerResults, {}, &SemanticDefinitionWorkerResultBundle::partitionKey);
  for (const SemanticDefinitionWorkerResultBundle &result : workerResults) {
    state_.vectorElementPlaceSites.merge(result.vectorElementPlaceSites);
    state_.proofSites.merge(result.proofSites);
    // Sorted sets: the merge does not depend on which worker finished first.
    state_.operatorRewriteDemand.insert(result.operatorRewriteDemand.begin(),
                                        result.operatorRewriteDemand.end());
    effectChecker_.mergeDemands(result.effectDemands);
  }
  if (state_.benchmarkSemanticPhaseCountersEnabled) {
    for (const SemanticDefinitionWorkerResultBundle &result : workerResults) {
      state_.validationCounters.callsVisited += result.counters.callsVisited;
      state_.validationCounters.peakLocalMapSize =
          std::max(state_.validationCounters.peakLocalMapSize, result.counters.peakLocalMapSize);
    }
  }

  auto mergeWorkerPublicationFacts = [&]() {
    mergedWorkerPublicationFactsValid_ = false;
    mergedWorkerPublicationFactSemanticNodeIdsCurrent_ = false;
    mergedWorkerPublicationFacts_ = {};

    auto appendMoved = [](auto &target, auto &source) {
      target.insert(target.end(),
                    std::make_move_iterator(source.begin()),
                    std::make_move_iterator(source.end()));
    };
    for (SemanticDefinitionWorkerResultBundle &result : workerResults) {
      appendMoved(mergedWorkerPublicationFacts_.directCallTargets,
                  result.publicationFacts.directCallTargets);
      appendMoved(mergedWorkerPublicationFacts_.methodCallTargets,
                  result.publicationFacts.methodCallTargets);
      appendMoved(mergedWorkerPublicationFacts_.bridgePathChoices,
                  result.publicationFacts.bridgePathChoices);
      appendMoved(mergedWorkerPublicationFacts_.callableSummaries,
                  result.publicationFacts.callableSummaries);
      appendMoved(mergedWorkerPublicationFacts_.typeMetadata, result.publicationFacts.typeMetadata);
      appendMoved(mergedWorkerPublicationFacts_.structFieldMetadata,
                  result.publicationFacts.structFieldMetadata);
      appendMoved(mergedWorkerPublicationFacts_.sumTypeMetadata,
                  result.publicationFacts.sumTypeMetadata);
      appendMoved(mergedWorkerPublicationFacts_.sumVariantMetadata,
                  result.publicationFacts.sumVariantMetadata);
      appendMoved(mergedWorkerPublicationFacts_.bindingFacts, result.publicationFacts.bindingFacts);
      appendMoved(mergedWorkerPublicationFacts_.arrayExtentFacts,
                  result.publicationFacts.arrayExtentFacts);
      appendMoved(mergedWorkerPublicationFacts_.returnFacts, result.publicationFacts.returnFacts);
      appendMoved(mergedWorkerPublicationFacts_.localAutoFacts,
                  result.publicationFacts.localAutoFacts);
      appendMoved(mergedWorkerPublicationFacts_.queryFacts, result.publicationFacts.queryFacts);
      appendMoved(mergedWorkerPublicationFacts_.tryFacts, result.publicationFacts.tryFacts);
      appendMoved(mergedWorkerPublicationFacts_.onErrorFacts, result.publicationFacts.onErrorFacts);
    }

    collectExecutionCallableSummaryEntries(mergedWorkerPublicationFacts_.callableSummaries);
    rebindCollectedCallableSummarySemanticNodeIds(mergedWorkerPublicationFacts_.callableSummaries);
    sortCollectedCallableSummaries(mergedWorkerPublicationFacts_.callableSummaries);
    rebindCollectedOnErrorSemanticNodeIds(mergedWorkerPublicationFacts_.onErrorFacts);
    sortCollectedOnErrorSnapshots(mergedWorkerPublicationFacts_.onErrorFacts);

    std::stable_sort(mergedWorkerPublicationFacts_.directCallTargets.begin(),
                     mergedWorkerPublicationFacts_.directCallTargets.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.callName != right.callName) {
                         return left.callName < right.callName;
                       }
                       if (left.resolvedPath != right.resolvedPath) {
                         return left.resolvedPath < right.resolvedPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.methodCallTargets.begin(),
                     mergedWorkerPublicationFacts_.methodCallTargets.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.methodName != right.methodName) {
                         return left.methodName < right.methodName;
                       }
                       if (left.resolvedPath != right.resolvedPath) {
                         return left.resolvedPath < right.resolvedPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.bridgePathChoices.begin(),
                     mergedWorkerPublicationFacts_.bridgePathChoices.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.collectionFamily != right.collectionFamily) {
                         return left.collectionFamily < right.collectionFamily;
                       }
                       if (left.helperName != right.helperName) {
                         return left.helperName < right.helperName;
                       }
                       if (left.chosenPath != right.chosenPath) {
                         return left.chosenPath < right.chosenPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.typeMetadata.begin(),
                     mergedWorkerPublicationFacts_.typeMetadata.end(),
                     [](const auto &left, const auto &right) {
                       if (left.fullPath != right.fullPath) {
                         return left.fullPath < right.fullPath;
                       }
                       if (left.category != right.category) {
                         return left.category < right.category;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.structFieldMetadata.begin(),
                     mergedWorkerPublicationFacts_.structFieldMetadata.end(),
                     [](const auto &left, const auto &right) {
                       if (left.structPath != right.structPath) {
                         return left.structPath < right.structPath;
                       }
                       if (left.fieldIndex != right.fieldIndex) {
                         return left.fieldIndex < right.fieldIndex;
                       }
                       if (left.fieldName != right.fieldName) {
                         return left.fieldName < right.fieldName;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.sumTypeMetadata.begin(),
                     mergedWorkerPublicationFacts_.sumTypeMetadata.end(),
                     [](const auto &left, const auto &right) {
                       if (left.fullPath != right.fullPath) {
                         return left.fullPath < right.fullPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.sumVariantMetadata.begin(),
                     mergedWorkerPublicationFacts_.sumVariantMetadata.end(),
                     [](const auto &left, const auto &right) {
                       if (left.sumPath != right.sumPath) {
                         return left.sumPath < right.sumPath;
                       }
                       if (left.variantIndex != right.variantIndex) {
                         return left.variantIndex < right.variantIndex;
                       }
                       if (left.variantName != right.variantName) {
                         return left.variantName < right.variantName;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.bindingFacts.begin(),
                     mergedWorkerPublicationFacts_.bindingFacts.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.siteKind != right.siteKind) {
                         return left.siteKind < right.siteKind;
                       }
                       if (left.name != right.name) {
                         return left.name < right.name;
                       }
                       if (left.resolvedPath != right.resolvedPath) {
                         return left.resolvedPath < right.resolvedPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.arrayExtentFacts.begin(),
                     mergedWorkerPublicationFacts_.arrayExtentFacts.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.siteKind != right.siteKind) {
                         return left.siteKind < right.siteKind;
                       }
                       if (left.targetName != right.targetName) {
                         return left.targetName < right.targetName;
                       }
                       if (left.extentExpression != right.extentExpression) {
                         return left.extentExpression < right.extentExpression;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.returnFacts.begin(),
                     mergedWorkerPublicationFacts_.returnFacts.end(),
                     [](const auto &left, const auto &right) {
                       if (left.definitionPath != right.definitionPath) {
                         return left.definitionPath < right.definitionPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.localAutoFacts.begin(),
                     mergedWorkerPublicationFacts_.localAutoFacts.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.bindingName != right.bindingName) {
                         return left.bindingName < right.bindingName;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.queryFacts.begin(),
                     mergedWorkerPublicationFacts_.queryFacts.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.callName != right.callName) {
                         return left.callName < right.callName;
                       }
                       if (left.resolvedPath != right.resolvedPath) {
                         return left.resolvedPath < right.resolvedPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    std::stable_sort(mergedWorkerPublicationFacts_.tryFacts.begin(),
                     mergedWorkerPublicationFacts_.tryFacts.end(),
                     [](const auto &left, const auto &right) {
                       if (left.scopePath != right.scopePath) {
                         return left.scopePath < right.scopePath;
                       }
                       if (left.sourceLine != right.sourceLine) {
                         return left.sourceLine < right.sourceLine;
                       }
                       if (left.sourceColumn != right.sourceColumn) {
                         return left.sourceColumn < right.sourceColumn;
                       }
                       if (left.operandResolvedPath != right.operandResolvedPath) {
                         return left.operandResolvedPath < right.operandResolvedPath;
                       }
                       return left.semanticNodeId < right.semanticNodeId;
                     });
    mergedWorkerPublicationFactsValid_ = true;
    mergedWorkerPublicationFactSemanticNodeIdsCurrent_ = false;
  };

  auto mergeWorkerPublicationSeedStrings = [&]() {
    mergedWorkerPublicationSeedStringsValid_ = false;
    std::vector<std::string>().swap(mergedWorkerPublicationSeedStrings_);

    std::vector<WorkerSymbolInternerSnapshot> snapshots;
    snapshots.reserve(workerResults.size());
    for (SemanticDefinitionWorkerResultBundle &result : workerResults) {
      if (result.publicationStringSnapshot.symbolsByLocalId.empty()) {
        continue;
      }
      snapshots.push_back(std::move(result.publicationStringSnapshot));
    }

    SymbolInterner mergedPublicationStrings;
    if (!snapshots.empty()) {
      mergedPublicationStrings =
          SymbolInterner::mergeWorkerSnapshotsDeterministic(std::move(snapshots));
    }
    appendSemanticPublicationStringOrigins(mergedPublicationStrings,
                                           state_.program,
                                           state_.validationPlan->definitionPrepass,
                                           mergedWorkerPublicationFacts_.callableSummaries,
                                           mergedWorkerPublicationFacts_.onErrorFacts);
    mergedWorkerPublicationSeedStrings_ =
        mergedPublicationStrings.snapshotForWorker(0).symbolsByLocalId;
    mergedWorkerPublicationSeedStringsValid_ = true;
  };

  if (!collectDiagnostics) {
    for (const SemanticDefinitionWorkerResultBundle &result : workerResults) {
      if (result.ok) {
        continue;
      }
      if (!result.error.empty()) {
        diagnostics_.error() = result.error;
      }
      if (diagnostics_.error().empty()) {
        diagnostics_.error() = "parallel definition validation failed without diagnostic";
      }
      return false;
    }
    mergeWorkerPublicationFacts();
    mergeWorkerPublicationSeedStrings();
    return true;
  }

  std::vector<SemanticDiagnosticRecord> collectedRecords;
  for (SemanticDefinitionWorkerResultBundle &result : workerResults) {
    if (!result.diagnostics.records.empty()) {
      collectedRecords.insert(collectedRecords.end(),
                              std::make_move_iterator(result.diagnostics.records.begin()),
                              std::make_move_iterator(result.diagnostics.records.end()));
      continue;
    }
    if (!result.ok && !result.error.empty()) {
      SemanticDiagnosticRecord record;
      record.message = result.error;
      collectedRecords.push_back(std::move(record));
    }
  }
  if (!diagnostics_.finalizeCollectedStructuredDiagnostics(collectedRecords)) {
    return false;
  }

  for (const SemanticDefinitionWorkerResultBundle &result : workerResults) {
    if (result.ok) {
      continue;
    }
    if (!result.error.empty()) {
      diagnostics_.error() = result.error;
    }
    if (diagnostics_.error().empty()) {
      diagnostics_.error() = "parallel definition validation failed without diagnostic";
    }
    return false;
  }
  mergeWorkerPublicationFacts();
  mergeWorkerPublicationSeedStrings();
  return true;
}

} // namespace primec::semantics
