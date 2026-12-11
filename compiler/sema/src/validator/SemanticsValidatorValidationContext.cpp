#include "typecheck/TypeCheckerInference.h"
#include "effects/EffectChecker.h"

#include <utility>

namespace primec::semantics {

bool TypeCheckerInference::makeDefinitionValidationContext(const Definition &def,
                                                           ValidationContext &out) {
  out = {};
  out.definitionPath = def.fullPath;
  for (const auto &transform : def.transforms) {
    if (transform.name == "compute") {
      out.definitionIsCompute = true;
    } else if (transform.name == "unsafe" || transform.name == "unsafe_api") {
      out.definitionIsUnsafe = true;
    } else if (transform.name == "return" && transform.templateArgs.size() == 1) {
      ResultTypeInfo resultInfo;
      if (resolveResultTypeFromTypeName(transform.templateArgs.front(), resultInfo)) {
        out.resultType = std::move(resultInfo);
      }
    }
  }
  out.activeEffects =
      effectChecker_.resolveEffects(def.transforms, def.fullPath == state_.entryPath);
  std::optional<OnErrorHandler> onErrorHandler;
  if (!parseOnErrorTransform(def.transforms, def.namespacePrefix, def.fullPath, onErrorHandler)) {
    return false;
  }
  out.onError = std::move(onErrorHandler);
  return true;
}

ValidationContext
TypeCheckerInference::makeExecutionValidationContext(const Execution &exec) const {
  ValidationContext context;
  context.definitionPath.clear();
  context.definitionIsCompute = false;
  context.definitionIsUnsafe = false;
  context.activeEffects = effectChecker_.resolveEffects(exec.transforms, false);
  return context;
}

ValidationContext
TypeCheckerInference::buildDefinitionValidationContext(const Definition &def) const {
  ValidationContext context;
  if (!const_cast<TypeCheckerInference *>(this)->makeDefinitionValidationContext(def, context)) {
    return {};
  }
  return context;
}

ValidationContext
TypeCheckerInference::buildExecutionValidationContext(const Execution &exec) const {
  return makeExecutionValidationContext(exec);
}

bool TypeCheckerInference::makeDefinitionValidationState(const Definition &def,
                                                         ValidationState &out) {
  out = {};
  return makeDefinitionValidationContext(def, out.context);
}

ValidationState TypeCheckerInference::makeExecutionValidationState(const Execution &exec) const {
  ValidationState state;
  state.context = makeExecutionValidationContext(exec);
  return state;
}

ValidationState TypeCheckerInference::buildDefinitionValidationState(const Definition &def) const {
  ValidationState state;
  if (!const_cast<TypeCheckerInference *>(this)->makeDefinitionValidationState(def, state)) {
    return {};
  }
  return state;
}

ValidationState TypeCheckerInference::buildExecutionValidationState(const Execution &exec) const {
  return makeExecutionValidationState(exec);
}

} // namespace primec::semantics
