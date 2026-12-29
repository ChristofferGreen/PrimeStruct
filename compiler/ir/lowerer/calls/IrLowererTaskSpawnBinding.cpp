#include "core/IrLowererFunctionEmitter.h"
#include "calls/IrLowererTaskSpawnBinding.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>
#include <string>
#include <vector>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "calls/IrLowererTaskSpawn.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

// `Task<T>` and `spawn` are spelled with or without a leading slash.
bool isTaskTransformName(std::string name) {
  if (!name.empty() && name.front() == '/') {
    name.erase(name.begin());
  }
  return trimTemplateTypeText(name) == "Task";
}

bool isTaskSpawnTransformName(std::string name) {
  if (!name.empty() && name.front() == '/') {
    name.erase(name.begin());
  }
  return trimTemplateTypeText(name) == "spawn";
}

// The result type `T` of a binding declared `Task<T>`.
bool extractTaskResultType(const HirExprView &bindingExpr, std::string &resultTypeOut) {
  resultTypeOut.clear();
  for (const HirExprTransformView transform : bindingExpr.transforms()) {
    if (!isTaskTransformName(transform.name) || transform.templateArgs.size() != 1 ||
        !transform.arguments.empty()) {
      continue;
    }
    resultTypeOut = trimTemplateTypeText(transform.templateArgs.front());
    return !resultTypeOut.empty();
  }
  return false;
}

HirBuiltExpr removeTaskSpawnTransform(HirBuiltExpr expr) {
  expr.mutableTransforms().erase(std::remove_if(expr.mutableTransforms().begin(),
                                                expr.mutableTransforms().end(),
                                                [&](const HirBuiltTransform &transform) {
                                                  return isTaskSpawnTransformName(transform.name);
                                                }),
                                 expr.transforms().end());
  return expr;
}

bool hasTaskSpawnTransform(const HirExprView &candidate) {
  for (const HirExprTransformView transform : candidate.transforms()) {
    if (isTaskSpawnTransformName(transform.name)) {
      return true;
    }
  }
  return false;
}

// The spawned call of an initializer written `spawn(call)`, `Task<T>(spawn: call)` or with the `spawn` transform.
bool extractTaskSpawnInitializer(const HirExprView &candidate, HirBuiltExpr &spawnedCallOut) {
  spawnedCallOut = {};
  if (candidate.kind() != HirExprKind::Call || candidate.isBinding) {
    return false;
  }
  if (hasTaskSpawnTransform(candidate)) {
    spawnedCallOut = removeTaskSpawnTransform(candidate.toExpr());
    return spawnedCallOut.kind() == HirExprKind::Call && !spawnedCallOut.isBinding;
  }
  if (candidate.isMethodCall || candidate.isFieldAccess || !isTaskTransformName(candidate.name()) ||
      candidate.templateArgs().size() != 1) {
    return false;
  }
  bool hasNamedArg = false;
  bool hasSpawnLabel = false;
  for (const auto &argName : candidate.argNames()) {
    if (!argName.has_value()) {
      continue;
    }
    hasNamedArg = true;
    if (isTaskSpawnTransformName(*argName) && !hasSpawnLabel) {
      hasSpawnLabel = true;
      continue;
    }
    return false;
  }
  if (hasNamedArg &&
      (!hasSpawnLabel || candidate.argNames().size() != 1 || candidate.args().size() != 1 ||
       candidate.hasBodyArguments || !candidate.bodyArguments().empty())) {
    return false;
  }
  HirExprPtr initializer = nullptr;
  if (candidate.args().size() == 1 && !candidate.hasBodyArguments &&
      candidate.bodyArguments().empty()) {
    initializer = HirExprPtr(candidate.args().front());
  } else if (candidate.args().empty() && candidate.hasBodyArguments &&
             candidate.bodyArguments().size() == 1) {
    initializer = HirExprPtr(candidate.bodyArguments().front());
  }
  if (initializer == nullptr || (!hasSpawnLabel && !hasTaskSpawnTransform(*initializer)) ||
      initializer->kind() != HirExprKind::Call || initializer->isBinding) {
    return false;
  }
  spawnedCallOut = removeTaskSpawnTransform(initializer->toExpr());
  return spawnedCallOut.kind() == HirExprKind::Call && !spawnedCallOut.isBinding;
}

// Rewrites the `Task<T>` transform of a binding to the plain result type `T`.
bool replaceTaskTransformWithResultType(HirBuiltExpr &bindingExpr, const std::string &resultType) {
  for (HirBuiltTransform &transform : bindingExpr.mutableTransformsSpan()) {
    if (!isTaskTransformName(transform.name) || transform.templateArgs.size() != 1 ||
        !transform.arguments.empty()) {
      continue;
    }
    std::string base;
    std::string argList;
    transform.arguments.clear();
    transform.templateArgs.clear();
    if (splitTemplateTypeName(resultType, base, argList)) {
      transform.name = trimTemplateTypeText(base);
      if (!argList.empty() && !splitTemplateArgs(argList, transform.templateArgs)) {
        transform.templateArgs.push_back(trimTemplateTypeText(argList));
      }
    } else {
      transform.name = trimTemplateTypeText(resultType);
    }
    return true;
  }
  return false;
}

// A vector argument crosses as a copy the spawner makes: a named vector, a field or element of one, a fresh vector,
// or `move` of a name. Another expression may only alias a vector, so the spawn stays inline.
bool vectorArgumentsCross(const std::vector<HirExprPtr> &taskArgs,
                          const TaskSpawnShape &taskShape,
                          const LocalMap &localsIn,
                          const TaskSpawnBindingServices &services,
                          std::string &inlineReason) {
  const auto &resolveDefinitionCall = services.resolveDefinitionCall;
  const auto &resolveMethodCallDefinition = services.resolveMethodCallDefinition;
  LowerSetupStageState &setupStage = services.setupStage;
  for (size_t argIndex = 0; argIndex < taskArgs.size() && argIndex < taskShape.parameters.size();
       ++argIndex) {
    const auto kind = taskShape.parameters[argIndex].kind;
    if (kind != ir_lowerer::TaskSpawnParameterShape::Kind::Vector &&
        kind != ir_lowerer::TaskSpawnParameterShape::Kind::OwnedVector) {
      continue;
    }
    HirExprPtr vectorArg = taskArgs[argIndex];
    const bool copyable =
        vectorArg != nullptr &&
        (vectorArg->kind() == HirExprKind::Name ||
         (vectorArg->kind() == HirExprKind::Call &&
          (vectorArg->isFieldAccess || ir_lowerer::isElementAccessCopySourceExpr(*vectorArg) ||
           ir_lowerer::isFreshBuiltinVectorExpr(
               *vectorArg,
               ir_lowerer::makeCallOrMethodResolver(
                   resolveDefinitionCall, resolveMethodCallDefinition, localsIn),
               &setupStage.inferredVectorResults) ||
           (isSimpleCallName(*vectorArg, "move") && vectorArg->args().size() == 1 &&
            vectorArg->args().front().kind() == HirExprKind::Name))));
    if (!copyable) {
      inlineReason = "its vector argument is not a name, a place or a fresh vector";
      return false;
    }
  }
  return true;
}

// A sum argument crosses as a hidden local of this scope that owns its payload: a copy of a named sum, the sum
// `move(name)` hands over, or a fresh value. Another place is not copied here, so the call stays inline.
bool sumArgumentsCross(const std::vector<HirExprPtr> &taskArgs,
                       const TaskSpawnShape &taskShape,
                       const LocalMap &localsIn,
                       const TaskSpawnBindingServices &services,
                       std::string &inlineReason) {
  const auto &isTemporaryStructCopySource = services.isTemporaryStructCopySource;
  SumHelpersContext &sumHelpers = services.sumHelpers;
  for (size_t argIndex = 0; argIndex < taskArgs.size() && argIndex < taskShape.parameters.size();
       ++argIndex) {
    const ir_lowerer::TaskSpawnParameterShape &parameter = taskShape.parameters[argIndex];
    HirExprPtr sumArg = taskArgs[argIndex];
    if (sumArg == nullptr || parameter.structPath.empty() ||
        sumHelpers.resolveSumDefinitionByPath(parameter.structPath) == nullptr) {
      continue;
    }
    const bool sumCopyable = sumArg->kind() == HirExprKind::Name ||
                             (isSimpleCallName(*sumArg, "move") && sumArg->args().size() == 1 &&
                              sumArg->args().front().kind() == HirExprKind::Name) ||
                             (sumArg->kind() == HirExprKind::Call && !sumArg->isFieldAccess &&
                              isTemporaryStructCopySource(*sumArg, localsIn));
    if (!sumCopyable) {
      inlineReason = "its sum argument is not a name, `move` of a name or a fresh value";
      return false;
    }
  }
  return true;
}

// Whether the spawn needs a heap block: a vector or struct argument, or a vector or struct result.
bool taskSpawnNeedsBlock(const TaskSpawnShape &taskShape) {
  const bool hasVectorArgument =
      std::any_of(taskShape.parameters.begin(),
                  taskShape.parameters.end(),
                  [](const ir_lowerer::TaskSpawnParameterShape &parameter) {
                    return parameter.kind == ir_lowerer::TaskSpawnParameterShape::Kind::Vector ||
                           parameter.kind == ir_lowerer::TaskSpawnParameterShape::Kind::OwnedVector;
                  });
  const bool usesTaskBlock =
      hasVectorArgument || taskShape.resultIsVector || !taskShape.resultStructPath.empty() ||
      std::any_of(taskShape.parameters.begin(),
                  taskShape.parameters.end(),
                  [](const ir_lowerer::TaskSpawnParameterShape &parameter) {
                    return parameter.kind != ir_lowerer::TaskSpawnParameterShape::Kind::Scalar;
                  });
  return usesTaskBlock;
}

// A spawn whose arguments and result are scalars: the arguments are the task's, and the binding holds the handle.
bool emitScalarTaskSpawn(const HirExprView &stmt,
                         LocalMap &localsIn,
                         const HirDefinitionView &calleeDef,
                         const std::vector<HirExprPtr> &taskArgs,
                         const std::string &taskResultType,
                         const TaskSpawnBindingServices &services) {
  HirDefinitionPtr spawnedCallee = HirDefinitionPtr(calleeDef);
  LowerSetupStageState &setupStage = services.setupStage;
  IrFunction &function = setupStage.function;
  int32_t &nextLocal = setupStage.nextLocal;
  const auto &emitExpr = services.emitExpr;
  for (HirExprPtr taskArg : taskArgs) {
    if (!emitExpr(*taskArg, localsIn)) {
      return false;
    }
  }
  const uint64_t reservation = ir_lowerer::reserveTaskSpawnTarget(setupStage, *spawnedCallee);
  setupStage.placeholderCallPopsByInstruction[IrLowererFunctionEmitter(function.instructions)
                                                  .currentPosition()] =
      static_cast<uint32_t>(taskArgs.size());
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::TaskSpawn, (uint64_t(1) << 32) | reservation);
  LocalInfo handleInfo;
  handleInfo.kind = LocalInfo::Kind::Value;
  handleInfo.isTaskHandle = true;
  handleInfo.valueKind = taskResultType == "void" ? LocalInfo::ValueKind::Unknown
                                                  : valueKindFromTypeName(taskResultType);
  handleInfo.index = nextLocal++;
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(handleInfo.index));
  localsIn.emplace(stmt.name(), handleInfo);
  return true;
}

// A spawn that crosses structs or vectors in a heap block (LowerSetupStageState::TaskSpawnSite): every argument is
// evaluated here first, a struct into a hidden binding of this scope that owns the copy (or the moved or temporary
// value), whose slots the block then aliases for the task to read.
bool emitTaskBlockSpawn(const HirExprView &stmt,
                        LocalMap &localsIn,
                        const HirDefinitionView &calleeDef,
                        const TaskSpawnShape &taskShape,
                        const std::vector<HirExprPtr> &taskArgs,
                        const std::string &taskResultType,
                        const TaskSpawnBindingServices &services) {
  HirDefinitionPtr spawnedCallee = HirDefinitionPtr(calleeDef);
  LowerSetupStageState &setupStage = services.setupStage;
  IrFunction &function = setupStage.function;
  int32_t &nextLocal = setupStage.nextLocal;
  auto &fileScopeStack = setupStage.fileScopeStack;
  const auto &defMap = setupStage.defMap;
  std::string &error = services.error;
  SumHelpersContext &sumHelpers = services.sumHelpers;
  const auto &emitExpr = services.emitExpr;
  const auto &emitStatement = services.emitStatement;
  const auto &allocTempLocal = services.allocTempLocal;
  const auto &resolveStructSlotLayout = services.resolveStructSlotLayout;
  LowerSetupStageState::TaskSpawnSite site;
  const int32_t siteIndex = static_cast<int32_t>(setupStage.taskSpawnSites.size());
  StructSlotLayoutInfo resultLayout;
  if (taskShape.resultIsVector) {
    // The task copies the vector's record into the block; the waiter takes it over.
    site.resultSlots = 5;
    site.resultIsVector = true;
  } else if (!taskShape.resultStructPath.empty()) {
    if (!resolveStructSlotLayout(taskShape.resultStructPath, resultLayout) ||
        resultLayout.totalSlots <= 0) {
      error = "internal error: no struct layout for the result of spawned task " +
              spawnedCallee->fullPath;
      return false;
    }
    site.resultSlots = resultLayout.totalSlots;
  }
  struct TaskArgument {
    int32_t local = -1;
    int32_t slots = 0;
    int32_t blockOffset = 0;
  };
  std::vector<TaskArgument> taskArguments(taskArgs.size());
  constexpr int32_t VectorRecordSlots = 5;
  int32_t blockSlots = site.resultSlots;
  for (size_t argIndex = 0; argIndex < taskArgs.size(); ++argIndex) {
    const ir_lowerer::TaskSpawnParameterShape &parameter = taskShape.parameters[argIndex];
    TaskArgument &argument = taskArguments[argIndex];
    if (parameter.kind == ir_lowerer::TaskSpawnParameterShape::Kind::Scalar) {
      if (!emitExpr(*taskArgs[argIndex], localsIn)) {
        return false;
      }
      argument.local = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(argument.local));
      continue;
    }
    const bool vectorArgument =
        parameter.kind == ir_lowerer::TaskSpawnParameterShape::Kind::Vector ||
        parameter.kind == ir_lowerer::TaskSpawnParameterShape::Kind::OwnedVector;
    if (vectorArgument) {
      // The record's address is the argument: a vector of this scope that owns a copy of the spawner's
      // (or the moved or fresh one), which the task reads while the spawner's flag is off, or, an owned
      // parameter, destroys.
      HirExprPtr typeParam = HirExprPtr(spawnedCallee->parameters[argIndex]);
      const std::optional<HirBuiltTransform> vectorType =
          ir_lowerer::taskParameterTypeTransform(*typeParam);
      if (!vectorType) {
        error = "internal error: no vector type for an argument of spawned task " +
                spawnedCallee->fullPath;
        return false;
      }
      HirBuiltExpr argumentBinding = stmt.toExpr();
      argumentBinding.setName("__task_argument_" + std::to_string(siteIndex) + "_" +
                              std::to_string(argIndex));
      argumentBinding.mutableTransforms().clear();
      argumentBinding.mutableTransforms().push_back(*vectorType);
      HirBuiltTransform argumentMut;
      argumentMut.name = "mut";
      argumentBinding.mutableTransforms().push_back(std::move(argumentMut));
      // `move(name)` is copied like the name: the spawner's vector is destroyed with its scope, and
      // the task owns the copy.
      const HirExprView vectorSource =
          isSimpleCallName(*taskArgs[argIndex], "move") && taskArgs[argIndex]->args().size() == 1
              ? taskArgs[argIndex]->args().front()
              : *taskArgs[argIndex];
      argumentBinding.mutableArgs().front() = vectorSource.toExpr();
      // The binding holds the argument: its type is the HIR type of that expression.
      argumentBinding.semanticNodeId = 0;
      argumentBinding.rewrittenFromNodeId = vectorSource.hirNodeId();
      if (!emitStatement(argumentBinding, localsIn)) {
        return false;
      }
      const auto argumentIt = localsIn.find(argumentBinding.name());
      if (argumentIt == localsIn.end() || argumentIt->second.kind != LocalInfo::Kind::Vector ||
          argumentIt->second.dropFlagLocal < 0) {
        error = "internal error: vector argument of spawned task " + spawnedCallee->fullPath +
                " is not an owning vector local";
        return false;
      }
      // The record (a frame local of this function, which another call stack cannot read) is copied into
      // the block; the task reads the copy, which holds the same buffer.
      argument.local = argumentIt->second.index;
      argument.slots = VectorRecordSlots;
      argument.blockOffset = blockSlots;
      blockSlots += VectorRecordSlots;
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(argumentIt->second.dropFlagLocal));
      if (parameter.kind == ir_lowerer::TaskSpawnParameterShape::Kind::Vector) {
        site.lentArgumentDropFlags.push_back(argumentIt->second.dropFlagLocal);
      }
      continue;
    }
    StructSlotLayoutInfo argumentLayout;
    if (!resolveStructSlotLayout(parameter.structPath, argumentLayout) ||
        argumentLayout.totalSlots <= 0) {
      error = "internal error: no struct layout for an argument of spawned task " +
              spawnedCallee->fullPath;
      return false;
    }
    HirBuiltExpr argumentBinding = stmt.toExpr();
    argumentBinding.setName("__task_argument_" + std::to_string(siteIndex) + "_" +
                            std::to_string(argIndex));
    argumentBinding.mutableTransforms().clear();
    HirBuiltTransform argumentType;
    argumentType.name = parameter.structPath;
    argumentBinding.mutableTransforms().push_back(std::move(argumentType));
    HirBuiltTransform argumentMut;
    argumentMut.name = "mut";
    argumentBinding.mutableTransforms().push_back(std::move(argumentMut));
    argumentBinding.mutableArgs().front() = taskArgs[argIndex]->toExpr();
    // The binding holds the argument: its type is the HIR type of that expression.
    argumentBinding.semanticNodeId = 0;
    argumentBinding.rewrittenFromNodeId = taskArgs[argIndex]->hirNodeId();
    if (!emitStatement(argumentBinding, localsIn)) {
      return false;
    }
    const auto argumentIt = localsIn.find(argumentBinding.name());
    if (argumentIt == localsIn.end() || argumentIt->second.structTypeName.empty()) {
      error = "internal error: struct argument of spawned task " + spawnedCallee->fullPath +
              " is not a struct local";
      return false;
    }
    if (taskArgs[argIndex]->kind() == HirExprKind::Name) {
      // A sum bound from a place shares the place's payload after the slot copy; the hidden local gets
      // one of its own (a struct's `Copy` helpers ran in the binding).
      const auto sourceIt = localsIn.find(taskArgs[argIndex]->name());
      if (HirDefinitionPtr argumentSum =
              sumHelpers.resolveSumDefinitionByPath(parameter.structPath);
          argumentSum != nullptr && sourceIt != localsIn.end() &&
          sumHelpers.sumPayloadsNeedDestroy(*argumentSum)) {
        if (!sumHelpers.emitActiveSumPayloadCopyFromSumPtrs(
                *argumentSum, argumentIt->second.index, sourceIt->second.index, localsIn)) {
          return false;
        }
        if (argumentIt->second.dropFlagLocal >= 0) {
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1);
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(argumentIt->second.dropFlagLocal));
        }
      }
    }
    argument.local = argumentIt->second.index;
    argument.slots = argumentLayout.totalSlots;
    argument.blockOffset = blockSlots;
    blockSlots += argument.slots;
    if (argumentIt->second.dropFlagLocal >= 0) {
      // While the task may read the value its owner must not destroy it; an owned (`copy` or `move`)
      // parameter is the task's to destroy.
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(argumentIt->second.dropFlagLocal));
      if (parameter.kind == ir_lowerer::TaskSpawnParameterShape::Kind::Struct) {
        site.lentArgumentDropFlags.push_back(argumentIt->second.dropFlagLocal);
      }
    }
  }
  site.blockLocal = allocTempLocal();
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::PushI32, static_cast<uint64_t>(blockSlots));
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::HeapAlloc, 0);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(site.blockLocal));
  const auto emitBlockAddress = [&](int32_t slotOffset) {
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(site.blockLocal));
    if (slotOffset != 0) {
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(slotOffset) * IrSlotBytes);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
    }
  };
  for (size_t argIndex = 0; argIndex < taskArguments.size(); ++argIndex) {
    const TaskArgument &argument = taskArguments[argIndex];
    if (argument.slots == 0) {
      continue;
    }
    const int32_t destPtrLocal = allocTempLocal();
    emitBlockAddress(argument.blockOffset);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
    if (!ir_lowerer::emitStructCopyFromPtrs(
            function.instructions, destPtrLocal, argument.local, argument.slots, [&]() {
              return allocTempLocal();
            })) {
      return false;
    }
  }
  for (const TaskArgument &argument : taskArguments) {
    if (argument.slots == 0) {
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(argument.local));
    } else {
      emitBlockAddress(argument.blockOffset);
    }
  }
  if (site.resultSlots > 0) {
    emitBlockAddress(0);
  }
  const uint64_t reservation = ir_lowerer::reserveTaskSpawnTarget(setupStage, *spawnedCallee);
  setupStage.placeholderCallPopsByInstruction[IrLowererFunctionEmitter(function.instructions)
                                                  .currentPosition()] =
      static_cast<uint32_t>(taskArguments.size()) + (site.resultSlots > 0 ? 1u : 0u);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::TaskSpawn, (uint64_t(1) << 32) | reservation);
  site.handleLocal = nextLocal++;
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(site.handleLocal));
  LocalInfo taskInfo;
  taskInfo.kind = LocalInfo::Kind::Value;
  taskInfo.taskSpawnSite = siteIndex;
  if (site.resultSlots == 0 || site.resultIsVector) {
    if (site.resultIsVector) {
      site.resultRecordLocal = nextLocal;
      nextLocal += 5;
      std::string vectorBase;
      std::string vectorElement;
      if (splitTemplateTypeName(taskResultType, vectorBase, vectorElement)) {
        taskInfo.taskResultVectorElementText = trimTemplateTypeText(vectorElement);
      }
    }
    taskInfo.isTaskHandle = true;
    taskInfo.valueKind = taskResultType == "void" ? LocalInfo::ValueKind::Unknown
                                                  : valueKindFromTypeName(taskResultType);
    taskInfo.index = site.handleLocal;
  } else {
    // The binding is the struct local the wait fills: a block of this frame, owned (and destroyed with
    // this scope) once the result is in it.
    const int32_t resultBase = nextLocal;
    nextLocal += site.resultSlots;
    taskInfo.index = nextLocal++;
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(resultBase));
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(taskInfo.index));
    taskInfo.structTypeName = taskShape.resultStructPath;
    taskInfo.structSlotCount = site.resultSlots;
    if (!fileScopeStack.empty() &&
        ir_lowerer::structNeedsDestroyHelpers(
            taskInfo.structTypeName,
            [&](const std::string &path) {
              return ir_lowerer::findStackDestroyHelper(defMap, path);
            },
            [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
              return resolveStructSlotLayout(path, layoutOut);
            })) {
      taskInfo.dropFlagLocal = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(taskInfo.dropFlagLocal));
      setupStage.dropEntries.push_back(
          {taskInfo.index, taskInfo.dropFlagLocal, taskInfo.structTypeName});
      fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
    }
  }
  setupStage.taskSpawnSites.push_back(std::move(site));
  localsIn.emplace(stmt.name(), taskInfo);
  return true;
}

} // namespace

std::optional<bool> tryLowerTaskSpawnBinding(const HirExprView &stmt,
                                             const HirExprView &bindingTypeExpr,
                                             const HirExprView &init,
                                             LocalMap &localsIn,
                                             const TaskSpawnBindingServices &services) {
  LowerSetupStageState &setupStage = services.setupStage;
  IrFunction &function = setupStage.function;
  int32_t &nextLocal = setupStage.nextLocal;
  const auto &structNames = setupStage.structNames;
  std::string &error = services.error;
  const auto &resolveDefinitionCall = services.resolveDefinitionCall;
  const auto &emitStatement = services.emitStatement;
  std::string taskResultType;
  HirBuiltExpr spawnedTaskCall;
  if (!extractTaskResultType(bindingTypeExpr, taskResultType) ||
      !extractTaskSpawnInitializer(init, spawnedTaskCall)) {
    return std::nullopt;
  }
  if (setupStage.tasksRunOnScheduler) {
    // The runtime runs the spawned call as a task when a real call takes its shape: the arguments are evaluated
    // here and become the task's, and the binding holds the handle (docs/spec/vm-design.md, Tasks).
    HirDefinitionPtr spawnedCallee = resolveDefinitionCall(spawnedTaskCall);
    std::string inlineReason = "it is not a definition";
    ir_lowerer::TaskSpawnShape taskShape;
    HirParameterList taskParams;
    std::vector<HirExprPtr> taskArgs;
    std::vector<HirExprPtr> taskPackedArgs;
    size_t taskPackedParamIndex = 0;
    bool spawnAsTask =
        spawnedCallee != nullptr &&
        ir_lowerer::taskSpawnRunsOnScheduler(*spawnedCallee, setupStage, taskShape, inlineReason);
    if (spawnAsTask) {
      if (!ir_lowerer::buildInlineCallOrderedArguments(spawnedTaskCall,
                                                       *spawnedCallee,
                                                       structNames,
                                                       localsIn,
                                                       taskParams,
                                                       taskArgs,
                                                       taskPackedArgs,
                                                       taskPackedParamIndex,
                                                       error)) {
        return false;
      }
    }
    if (spawnAsTask &&
        !vectorArgumentsCross(taskArgs, taskShape, localsIn, services, inlineReason)) {
      spawnAsTask = false;
    }
    if (spawnAsTask && !sumArgumentsCross(taskArgs, taskShape, localsIn, services, inlineReason)) {
      spawnAsTask = false;
    }
    if (spawnAsTask) {
      if (!taskPackedArgs.empty() || taskArgs.size() != spawnedCallee->parameters.size() ||
          taskArgs.size() != taskShape.parameters.size()) {
        error = "internal error: unexpected arguments for spawned task " + spawnedCallee->fullPath;
        return false;
      }
      for (HirExprPtr taskArg : taskArgs) {
        if (taskArg == nullptr) {
          error = "internal error: missing argument for spawned task " + spawnedCallee->fullPath;
          return false;
        }
      }
      if (!taskSpawnNeedsBlock(taskShape)) {
        return emitScalarTaskSpawn(
            stmt, localsIn, *spawnedCallee, taskArgs, taskResultType, services);
      }
      return emitTaskBlockSpawn(
          stmt, localsIn, *spawnedCallee, taskShape, taskArgs, taskResultType, services);
    }
    if (setupStage.loweringNotes != nullptr) {
      setupStage.loweringNotes->push_back(
          "spawn of " +
          (spawnedCallee != nullptr ? spawnedCallee->fullPath : spawnedTaskCall.name()) +
          " runs inline: " + inlineReason);
    }
  }
  if (taskResultType == "void") {
    // Run inline, a `Task<void>` spawn is its call as a statement; the binding holds 0, which its wait
    // statement reads and drops.
    if (!emitStatement(spawnedTaskCall, localsIn)) {
      return false;
    }
    LocalInfo doneInfo;
    doneInfo.kind = LocalInfo::Kind::Value;
    doneInfo.index = nextLocal++;
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(doneInfo.index));
    localsIn.emplace(stmt.name(), doneInfo);
    return true;
  }
  HirBuiltExpr loweredTaskResultStmt = stmt.toExpr();
  loweredTaskResultStmt.mutableTransforms() = bindingTypeExpr.transforms().toVector();
  // The local holds the result of the spawned call: its type is the HIR type of that call.
  loweredTaskResultStmt.rewrittenFromNodeId = spawnedTaskCall.hirNodeId();
  loweredTaskResultStmt.mutableArgs().front() = std::move(spawnedTaskCall);
  loweredTaskResultStmt.semanticNodeId = 0;
  if (!replaceTaskTransformWithResultType(loweredTaskResultStmt, taskResultType)) {
    error = "task binding missing result type on " + stmt.name();
    return false;
  }
  return emitStatement(loweredTaskResultStmt, localsIn);
}

} // namespace primec::ir_lowerer
