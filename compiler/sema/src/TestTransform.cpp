#include "primec/semantics/TestTransform.h"

#include "helpers/SemanticsHelpers.h"

#include <algorithm>

namespace primec::semantics {

namespace {

size_t countTransforms(const Definition &definition, const char *name) {
  return static_cast<size_t>(std::count_if(
      definition.transforms.begin(), definition.transforms.end(), [&](const Transform &transform) {
        return transform.name == name;
      }));
}

} // namespace

bool isDeclaredTest(const Definition &definition) {
  return countTransforms(definition, "test") != 0;
}

std::string testTransformError(const Definition &definition) {
  if (!isDeclaredTest(definition)) {
    return std::string();
  }
  for (const Transform &transform : definition.transforms) {
    if (transform.name == "test" &&
        (!transform.arguments.empty() || !transform.templateArgs.empty())) {
      return "test transform does not accept arguments on " + definition.fullPath;
    }
  }
  if (countTransforms(definition, "test") > 1) {
    return "duplicate test transform on " + definition.fullPath;
  }
  if (countTransforms(definition, "namespace") != 0 || isStructLikeDefinition(definition) ||
      countTransforms(definition, "sum") != 0) {
    return "test is only valid on functions (a body of only bindings needs a return type): " +
           definition.fullPath;
  }
  if (!definition.parameters.empty()) {
    return "test definition takes no parameters: " + definition.fullPath;
  }
  if (!definition.templateArgs.empty()) {
    return "test definition cannot be generic: " + definition.fullPath;
  }
  return std::string();
}

} // namespace primec::semantics
