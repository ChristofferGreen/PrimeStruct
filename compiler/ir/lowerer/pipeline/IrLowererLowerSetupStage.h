#pragma once

#include <cstdint>
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/IrLowererErrorLocator.h"
#include "inline/IrLowererInlineExpansionCounter.h"
#include "pipeline/IrLowererLowerImportsStructsSetup.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "inference/IrLowererLowerInferenceSetup.h"
#include "pipeline/IrLowererLowerStatementsSourceMapStep.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "bindings/IrLowererSetupLocalsHelpers.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrValidation.h"

namespace primec::ir_lowerer {

class DefinitionPathIndex;

struct LowerSetupStageInput {
  const HirProgramView *program = nullptr;
  const primec::ExpandedSource *expandedSource = nullptr;
  const std::string *entryPath = nullptr;
  const std::vector<std::string> *defaultEffects = nullptr;
  const std::vector<std::string> *entryDefaultEffects = nullptr;
  IrValidationTarget validationTarget = IrValidationTarget::Native;
  IrModule *outModule = nullptr;
  // `--emit=lib`: the paths of the public functions that are roots of the library, each reserved as a real call
  // Null for a program.
  const std::vector<std::string> *libraryRoots = nullptr;
  // See `IrLowerer::lower`.
  bool userSourceColumns = false;
  // See `IrLowerer::lower`.
  bool skipUnloweredLibraryRoots = false;
};

// What the last finished inline expansion of a definition handed back (IrLowererReturnedArray.h): the definition and
// the flag local that is set when its array result is an owned heap buffer (negative: no array result).
struct ReturnedArrayResult {
  std::string defPath;
  int32_t ownedFlagLocal = -1;
  // Whether the result of a definition is an `array<T>` (`definitionResultIsArray`), computed once per definition.
  std::unordered_map<HirDefinitionPtr, bool> arrayResultCache;
};

struct LowerSetupStageState {
  // Lowering for the VM target: string accesses may use LoadStringByteDynamic.
  bool allowDynamicStrings = false;
  HirDefinitionPtr entryDef = nullptr;
  std::unordered_map<std::string, HirDefinitionPtr> defMap;
  // Lookups over `defMap` that avoid scanning it; built on first use (definitionPathIndexOf).
  std::shared_ptr<const DefinitionPathIndex> definitionPathIndex;
  std::unordered_set<std::string> structNames;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_map<std::string, std::vector<LayoutFieldBinding>> structFieldInfoByName;

  IrFunction function;
  bool sawReturn = false;
  LocalMap locals;
  int32_t nextLocal = 0;
  int32_t onErrorTempCounter = 0;
  std::vector<std::string> stringTable;
  std::unordered_map<std::string, std::vector<InstructionSourceRange>> instructionSourceRangesByFunction;
  std::unordered_map<std::string, FunctionSyntaxProvenance> functionSyntaxProvenanceByName;
  const primec::ExpandedSource *expandedSource = nullptr;
  bool userSourceColumns = false;
  // How many inlined calls are being emitted; a debugger compile names no local while it is above zero (the locals of
  // an inlined body are marked as the body's, IrLowererLocalDebugNames.h).
  int32_t inlineDebugDepth = 0;
  // Remembers where a failing expression sits so `IrLowerer::lower` can locate the error; null when nothing locates.
  LoweringErrorLocator *errorLocator = nullptr;
  // Per-scope cleanup: a non-negative entry is a file handle local to close, a negative entry
  // `-(i + 1)` is `dropEntries[i]`, an owning struct local to destroy if its drop flag is set.
  std::vector<std::vector<int32_t>> fileScopeStack;
  struct DropEntry {
    int32_t ptrLocal = -1;
    int32_t flagLocal = -1;
    std::string structPath;
    // Non-zero for a builtin vector record: slots per element. Its elements are destroyed
    // (structPath names the element struct, empty when elements need no destroy) and its data
    // buffer freed.
    int32_t builtinVectorElementSlots = 0;
    // Set for a builtin vector local whose element type is known: the path an element copy is found by (empty
    // for scalars). `assign` to such a local can give it a vector of its own.
    std::optional<std::string> builtinVectorElementCopyPath = std::nullopt;
    // True for a mutable `array<T>` local that owns a heap copy of its elements: the buffer the local points at is
    // freed.
    bool ownedArrayBuffer = false;
    // For such a local whose elements need destroy code: the element struct's path. The flag then says what the
    // local owns (OwnedArrayLocalFlag): the elements are destroyed for any non-zero flag, the buffer freed for
    // OwnedArrayLocalFlag::Buffer only.
    std::string ownedArrayElementPath{};
    // Set for a sum local: its active variant's payload is destroyed.
    HirDefinitionPtr sumDef = nullptr;
  };
  std::vector<DropEntry> dropEntries;
  // Adds `entry` to `dropEntries` and to the innermost scope, which runs it when it ends.
  void addScopeDrop(DropEntry entry) {
    dropEntries.push_back(std::move(entry));
    fileScopeStack.back().push_back(-static_cast<int32_t>(dropEntries.size()));
  }
  // Drop entries (as stored in `fileScopeStack`) of hidden locals that live to the end of the statement
  // being lowered, and how many statements are being lowered around the current expression.
  std::vector<int32_t> statementTemporaryDrops;
  ReturnedArrayResult returnedArrayResult;
  // The per-element copy and destroy code of an `array<T>` whose element struct (the path) needs it, emitted into
  // the function being lowered; set once the function's emitters exist.
  std::function<OwnedArrayElementHelpers(const std::string &, const LocalMap &)>
      ownedArrayElementHelpers;
  int32_t statementNesting = 0;
  // The innermost scope of the statement being lowered (a scope of the block the statement is in), and the scopes
  // that belong to calls being expanded in it. A hidden local that lives to the end of the statement goes into the
  // statement's scope, not into the scope of the call whose argument it appears in, which ends with that call.
  size_t statementScopeFloor = 0;
  std::vector<size_t> callScopeDepths;
  std::optional<OnErrorHandler> currentOnError;
  std::optional<ResultReturnInfo> currentReturnResult;
  bool hasMathImport = false;
  // Module being lowered; set by lowerer so call-site emitters can register
  // module-level tables (host imports) as they are discovered.
  IrModule *outModule = nullptr;

  SetupLocalsOrchestration setupLocalsOrchestration{};
  LowerInferenceSetupBootstrapState inferenceSetupBootstrap{};

  // Definitions selected for real (non-inlined) Call/CallVoid emission
  // (TODO-4747 Phase 1) - see computeRealCallEligibleDefinitionPaths.
  // realCallEligibleOrder is realCallReservationIndex's keys in the fixed
  // order they were assigned reservation indices 0..N-1; both are computed
  // once here and read by the inline-call redirect and the callable-body
  // lowering loop later in the pipeline. Empty when nothing is eligible
  // (the common case today - this is a purely additive, deliberately
  // conservative candidate set).
  // A call site whose callee has a real-call shape (isRealCallShapeEligible) and is not a tiny leaf appends it here
  // while lowering, so the set grows to every such definition the program actually calls.
  std::vector<std::string> realCallEligibleOrder;
  std::unordered_map<std::string, uint64_t> realCallReservationIndex;
  // The definitions without a declared result type whose inferred result is a struct or a collection: they stay
  // inline at every call site (RealCallShapeContext::inferredNonScalarResults).
  std::unordered_set<std::string> inferredNonScalarResults;
  // Those of them whose inferred result is a builtin `vector<T>`, with `T`.
  InferredVectorResults inferredVectorResults;
  // Those of them whose inferred result is a `soa<T>`.
  std::unordered_set<std::string> inferredSoaResults;
  // Struct parameters and results and `mut` receivers take real calls (the VM, the optimizing C++ emitters and the
  // arm64 native backend).
  bool realCallAllowStructs = false;
  // `string` parameters of real calls: the targets that read a module string by a computed index (the VM, optcpp).
  bool realCallAllowStrings = false;
  // A runtime error inside a called function ends the program (`Trap`): the VM, the C++ emitters and native. On
  // these targets a `never` definition (panic) is a real call too; elsewhere it returns an error code to its caller,
  // so it stays inline.
  bool runtimeErrorsTrap = false;
  // The target's runtime runs tasks (the vm target and serialized bytecode under the VM's scheduler, the optimized
  // C++ emitter on threads): `[spawn] f(...)` becomes TaskSpawn when f's shape allows it (IrLowererTaskSpawn.h).
  bool tasksRunOnScheduler = false;
  // A spawn whose struct arguments or struct result cross to the task in a heap block (a local address does not
  // cross to another call stack). The block holds the result's slots first, then each struct argument's. The
  // spawner keeps owning the arguments it lends: their drop flags are cleared while the task may read them and set
  // again by the wait, which also copies the result out and frees the block. A task that is never waited leaks the
  // block and what it holds instead of freeing memory a running task reads.
  struct TaskSpawnSite {
    int32_t handleLocal = -1;
    int32_t blockLocal = -1;
    int32_t resultSlots = 0;
    // A builtin vector result: the block starts with the 5-slot record the task copied there, and the wait moves
    // it to the frame record `resultRecordLocal` (a vector is a pointer to a record of the frame that owns it).
    bool resultIsVector = false;
    int32_t resultRecordLocal = -1;
    std::vector<int32_t> lentArgumentDropFlags;
  };
  std::vector<TaskSpawnSite> taskSpawnSites;
  // Exact operand-stack pop counts for placeholder Call/CallVoid/TaskSpawn instructions
  // in `function.instructions`, recorded while lowering the active function body.
  std::unordered_map<size_t, uint32_t> placeholderCallPopsByInstruction;
  // --opt-report lines about lowering decisions (a spawned call that runs inline and why); null when not reported.
  std::vector<std::string> *loweringNotes = nullptr;
  // What each call site emitted per callee, for `--dump-stage inline-report` (IrModule::inlineReport).
  InlineExpansionCounter inlineExpansionCounter;
};

bool runLowerSetupStage(const LowerSetupStageInput &input,
                        LowerSetupStageState &stateOut,
                        std::string &errorOut);

// The `copy` and `move` parameters of a real-call body under the address ABI belong to the body, as they belong to an
// inlined body (docs/spec/value-lifecycle.md, Ownership): each struct parameter that needs destroying gets a drop flag,
// set here, and a drop entry in the innermost file scope (the body's, just pushed), so the body destroys it on every
// exit unless it moves the value on. The call site only binds them.
bool registerRealCallOwnedParameters(
    const HirDefinitionView &def,
    LocalMap &bodyLocals,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    // The sum definition of a struct path whose payloads need destroying, or null: an owned sum parameter (a spawned
    // call's) is destroyed by the body.
    const std::function<HirDefinitionPtr(const std::string &)> &findOwnedSumDefinition,
    const std::function<int32_t()> &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    std::vector<LowerSetupStageState::DropEntry> &dropEntries,
    std::vector<std::vector<int32_t>> &fileScopeStack,
    std::string &errorOut);

} // namespace primec::ir_lowerer
