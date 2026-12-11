#include "primec/semantics/PurityAssertions.h"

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

bool isNamespace(const Definition &definition) {
  return countTransforms(definition, "namespace") != 0;
}

} // namespace

bool isDeclaredPure(const Definition &definition) {
  return countTransforms(definition, "pure") != 0;
}

std::string pureTransformError(const Definition &definition) {
  if (!isDeclaredPure(definition)) {
    return std::string();
  }
  for (const Transform &transform : definition.transforms) {
    if (transform.name == "pure" &&
        (!transform.arguments.empty() || !transform.templateArgs.empty())) {
      return "pure transform does not accept arguments on " + definition.fullPath;
    }
  }
  if (countTransforms(definition, "pure") > 1) {
    return "duplicate pure transform on " + definition.fullPath;
  }
  if (isNamespace(definition)) {
    return "pure is not supported on a namespace yet: " + definition.fullPath;
  }
  if (isStructLikeDefinition(definition) || countTransforms(definition, "sum") != 0) {
    return "pure is only valid on functions and methods: " + definition.fullPath;
  }
  for (const Transform &transform : definition.transforms) {
    if (transform.name == "effects" && transform.templateArgs.empty() &&
        !transform.arguments.empty() &&
        !(transform.arguments.size() == 1 && transform.arguments.front() == "none")) {
      return "pure conflicts with effects(" + transform.arguments.front() + ") on " +
             definition.fullPath + ": a pure definition has no effects";
    }
  }
  return std::string();
}

std::optional<PureViolation> findPureViolation(const Program &program,
                                               const EffectDemandGraph &graph) {
  for (const Definition &definition : program.definitions) {
    if (!isDeclaredPure(definition)) {
      continue;
    }
    const auto level = program.purity.find(definition.fullPath);
    if (level == program.purity.end() || level->second.level == 0) {
      continue;
    }
    PureViolation violation;
    violation.line = definition.sourceLine;
    violation.column = definition.sourceColumn;
    if (const std::optional<PurityOffense> offense = explainImpurity(program, graph, definition)) {
      violation.message = "pure definition " + definition.fullPath + " " + offense->message;
      if (offense->line > 0) {
        violation.line = offense->line;
        violation.column = offense->column;
      }
    } else {
      violation.message = "pure definition " + definition.fullPath + " is " +
                          purityLevelName(static_cast<PurityLevel>(level->second.level)) +
                          ", made by " + level->second.cause;
    }
    return violation;
  }
  return std::nullopt;
}

} // namespace primec::semantics
