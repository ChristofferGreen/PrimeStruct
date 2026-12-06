#include "primec/ast/AstMemory.h"

#include <optional>
#include <string>
#include <vector>

namespace primec {
namespace {

template <typename T>
void releaseVectorStorage(std::vector<T> &values) {
  std::vector<T>().swap(values);
}

void releaseExprBodies(Expr &expr) {
  for (Expr &arg : expr.mutableArgsSpan()) {
    releaseExprBodies(arg);
  }
  for (Expr &bodyArg : expr.mutableBodyArgumentsSpan()) {
    releaseExprBodies(bodyArg);
  }
  for (Expr &initCapture : expr.mutableLambdaInitCapturesSpan()) {
    releaseExprBodies(initCapture);
  }
  expr.releasePayloadStorage();
}

void releaseDefinitionBody(Definition &definition) {
  for (Expr &parameter : definition.parameters) {
    releaseExprBodies(parameter);
  }
  for (Expr &statement : definition.statements) {
    releaseExprBodies(statement);
  }
  if (definition.returnExpr.has_value()) {
    releaseExprBodies(*definition.returnExpr);
    definition.returnExpr.reset();
  }
  releaseVectorStorage(definition.parameters);
  releaseVectorStorage(definition.statements);
}

void releaseExecutionBody(Execution &execution) {
  for (Expr &argument : execution.arguments) {
    releaseExprBodies(argument);
  }
  for (Expr &bodyArgument : execution.bodyArguments) {
    releaseExprBodies(bodyArgument);
  }
  releaseVectorStorage(execution.arguments);
  releaseVectorStorage(execution.argumentNames);
  releaseVectorStorage(execution.bodyArguments);
  releaseVectorStorage(execution.templateArgDetails);
  execution.hasBodyArguments = false;
}

void addStringEstimate(const std::string &value, ProgramHeapEstimateStats &stats) {
  stats.strings += 1;
  stats.dynamicBytes += static_cast<uint64_t>(value.capacity()) + 1u;
}

template <typename T>
void addVectorStorageEstimate(const std::vector<T> &values, ProgramHeapEstimateStats &stats) {
  stats.dynamicBytes += static_cast<uint64_t>(values.capacity()) * static_cast<uint64_t>(sizeof(T));
}

void addStringVectorEstimate(const std::vector<std::string> &values,
                             ProgramHeapEstimateStats &stats) {
  addVectorStorageEstimate(values, stats);
  for (const std::string &value : values) {
    addStringEstimate(value, stats);
  }
}

void accumulateTransformEstimate(const Transform &transform, ProgramHeapEstimateStats &stats) {
  stats.transforms += 1;
  addStringEstimate(transform.name, stats);
  addStringVectorEstimate(transform.templateArgs, stats);
  addVectorStorageEstimate(transform.templateArgDetails, stats);
  for (const TemplateArgument &arg : transform.templateArgDetails) {
    addStringEstimate(arg.text, stats);
  }
  addStringVectorEstimate(transform.arguments, stats);
  addVectorStorageEstimate(transform.requirementPredicates, stats);
  for (const Transform::RequirementPredicate &predicate : transform.requirementPredicates) {
    addStringEstimate(predicate.predicateName, stats);
    addStringEstimate(predicate.relationOperator, stats);
    addStringEstimate(predicate.sourceText, stats);
    addStringEstimate(predicate.evaluationDiagnostic, stats);
    addVectorStorageEstimate(predicate.operands, stats);
    for (const Transform::RequirementPredicateOperand &operand : predicate.operands) {
      addStringEstimate(operand.text, stats);
      addStringEstimate(operand.stableHandle, stats);
    }
  }
  addStringEstimate(transform.resolvedPath, stats);
}

void accumulateTransformVectorEstimate(const std::vector<Transform> &transforms,
                                       ProgramHeapEstimateStats &stats) {
  addVectorStorageEstimate(transforms, stats);
  for (const Transform &transform : transforms) {
    accumulateTransformEstimate(transform, stats);
  }
}

void accumulateExprEstimate(const Expr &expr, ProgramHeapEstimateStats &stats);

void accumulateExprVectorEstimate(const std::vector<Expr> &exprs, ProgramHeapEstimateStats &stats) {
  addVectorStorageEstimate(exprs, stats);
  for (const Expr &expr : exprs) {
    accumulateExprEstimate(expr, stats);
  }
}

void accumulateExprEstimate(const Expr &expr, ProgramHeapEstimateStats &stats) {
  stats.exprs += 1;
  switch (expr.kind()) {
  case Expr::Kind::Literal:
  case Expr::Kind::BoolLiteral:
    break;
  case Expr::Kind::FloatLiteral:
    addStringEstimate(expr.floatValue(), stats);
    break;
  case Expr::Kind::StringLiteral:
    addStringEstimate(expr.stringValue(), stats);
    break;
  case Expr::Kind::Name:
    if (const Expr::NamePayload *nameData = expr.namePayloadPtr(); nameData != nullptr) {
      addStringEstimate(nameData->name, stats);
      addStringEstimate(nameData->namespacePrefix, stats);
      if (nameData->cold) {
        stats.dynamicBytes += sizeof(ExprNameColdPayload);
        addStringEstimate(nameData->cold->sourceName, stats);
        accumulateTransformVectorEstimate(nameData->cold->transforms, stats);
      }
    }
    break;
  case Expr::Kind::Call:
    if (const Expr::CallPayload *callData = expr.callPayloadPtr(); callData != nullptr) {
      stats.dynamicBytes += sizeof(ExprCallPayload);
      addStringEstimate(callData->name, stats);
      addStringEstimate(callData->namespacePrefix, stats);
      addStringEstimate(callData->resolvedCallPath, stats);
      accumulateExprVectorEstimate(callData->args, stats);
      addVectorStorageEstimate(callData->argNames, stats);
      for (const std::optional<std::string> &argName : callData->argNames) {
        if (argName.has_value()) {
          addStringEstimate(*argName, stats);
        }
      }
      accumulateTransformVectorEstimate(callData->transforms, stats);
      if (callData->cold) {
        stats.dynamicBytes += sizeof(ExprCallColdPayload);
        addStringEstimate(callData->cold->sourceName, stats);
        accumulateExprVectorEstimate(callData->cold->bodyArguments, stats);
        addStringVectorEstimate(callData->cold->templateArgs, stats);
        addVectorStorageEstimate(callData->cold->templateArgDetails, stats);
        for (const TemplateArgument &templateArg : callData->cold->templateArgDetails) {
          addStringEstimate(templateArg.text, stats);
        }
        addStringVectorEstimate(callData->cold->lambdaCaptures, stats);
        accumulateExprVectorEstimate(callData->cold->lambdaInitCaptures, stats);
      }
    }
    break;
  }
}

} // namespace

ProgramHeapEstimateStats estimateProgramHeap(const Program &program) {
  ProgramHeapEstimateStats stats;
  addStringVectorEstimate(program.sourceImports, stats);
  addStringVectorEstimate(program.imports, stats);
  addVectorStorageEstimate(program.definitions, stats);
  for (const Definition &definition : program.definitions) {
    stats.definitions += 1;
    addStringEstimate(definition.name, stats);
    addStringEstimate(definition.fullPath, stats);
    addStringEstimate(definition.namespacePrefix, stats);
    accumulateTransformVectorEstimate(definition.transforms, stats);
    addStringVectorEstimate(definition.templateArgs, stats);
    addVectorStorageEstimate(definition.templateArgIsPack, stats);
    addVectorStorageEstimate(definition.templatePackBindings, stats);
    for (const TemplatePackBinding &binding : definition.templatePackBindings) {
      addStringEstimate(binding.parameterName, stats);
      addStringVectorEstimate(binding.arguments, stats);
    }
    accumulateExprVectorEstimate(definition.parameters, stats);
    accumulateExprVectorEstimate(definition.statements, stats);
    addVectorStorageEstimate(definition.sumVariants, stats);
    for (const SumVariant &variant : definition.sumVariants) {
      addStringEstimate(variant.name, stats);
      addStringEstimate(variant.payloadType, stats);
      addStringVectorEstimate(variant.payloadTemplateArgs, stats);
      addStringEstimate(variant.payloadTypeText, stats);
    }
    if (definition.returnExpr.has_value()) {
      accumulateExprEstimate(*definition.returnExpr, stats);
    }
    addStringEstimate(definition.instanceOfTemplate, stats);
    addStringVectorEstimate(definition.instanceTemplateArgs, stats);
    addStringEstimate(definition.instanceRequestedBy, stats);
  }
  addVectorStorageEstimate(program.executions, stats);
  for (const Execution &execution : program.executions) {
    stats.executions += 1;
    addStringEstimate(execution.name, stats);
    addStringEstimate(execution.fullPath, stats);
    addStringEstimate(execution.namespacePrefix, stats);
    accumulateTransformVectorEstimate(execution.transforms, stats);
    addStringVectorEstimate(execution.templateArgs, stats);
    addVectorStorageEstimate(execution.templateArgDetails, stats);
    for (const TemplateArgument &templateArg : execution.templateArgDetails) {
      addStringEstimate(templateArg.text, stats);
    }
    addVectorStorageEstimate(execution.templateArgIsPack, stats);
    accumulateExprVectorEstimate(execution.arguments, stats);
    addVectorStorageEstimate(execution.argumentNames, stats);
    for (const std::optional<std::string> &argumentName : execution.argumentNames) {
      if (argumentName.has_value()) {
        addStringEstimate(*argumentName, stats);
      }
    }
    accumulateExprVectorEstimate(execution.bodyArguments, stats);
  }
  addStringVectorEstimate(program.templateDefinitionPaths, stats);
  addStringVectorEstimate(program.operatorRewriteDemand, stats);
  for (const auto &[defPath, effects] : program.inferredEffects) {
    // Account for std::map node pointer overhead (3 pointers + color/padding = ~32 bytes).
    stats.dynamicBytes += 32u;
    addStringEstimate(defPath, stats);
    addStringVectorEstimate(effects, stats);
  }
  return stats;
}

void releaseLoweredAstBodies(Program &program) {
  for (Definition &definition : program.definitions) {
    releaseDefinitionBody(definition);
  }
  for (Execution &execution : program.executions) {
    releaseExecutionBody(execution);
  }
}

} // namespace primec
