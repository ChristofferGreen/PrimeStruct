#include "validator/SemanticDiagnostics.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/semantics/TypeResolutionGraph.h"

#include <algorithm>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::semantics {

namespace {

int diagnosticOrderCoordinate(int value) {
  return value > 0 ? value : std::numeric_limits<int>::max();
}

std::string diagnosticOwningPath(const std::string &path) {
  const size_t lastSlash = path.find_last_of('/');
  if (lastSlash == std::string::npos || lastSlash == 0) {
    return {};
  }
  return path.substr(0, lastSlash);
}

bool isExplicitStdNamespacedVectorHelperCall(const Expr &expr,
                                             const char *helperName) {
  const std::string absolutePath =
      canonicalVectorCompatibilityHelperPathOrFallback(helperName);
  std::string relativePath = absolutePath;
  if (!relativePath.empty() && relativePath.front() == '/') {
    relativePath.erase(relativePath.begin());
  }
  if (expr.name() == absolutePath || expr.name() == relativePath) {
    return true;
  }
  std::string normalizedNamespace = expr.namespacePrefix();
  if (!normalizedNamespace.empty() && normalizedNamespace.front() == '/') {
    normalizedNamespace.erase(normalizedNamespace.begin());
  }
  std::string vectorNamespace = canonicalVectorCompatibilityPrefixOrFallback();
  if (!vectorNamespace.empty() && vectorNamespace.front() == '/') {
    vectorNamespace.erase(vectorNamespace.begin());
  }
  return normalizedNamespace == vectorNamespace && expr.name() == helperName;
}

} // namespace

SemanticDiagnostics::SemanticDiagnostics(std::string &error,
                                         SemanticDiagnosticInfo *diagnosticInfo,
                                         bool collectDiagnostics)
    : error_(error), resultSink_(error, diagnosticInfo, collectDiagnostics) {
  resultSink_.reset();
}

void SemanticDiagnostics::capturePrimarySpanIfUnset(int line, int column) {
  resultSink_.capturePrimarySpanIfUnset(line, column);
}

void SemanticDiagnostics::captureRelatedSpan(int line, int column, const std::string &label) {
  resultSink_.addRelatedSpan(line, column, label);
}

void SemanticDiagnostics::captureExprContext(const Expr &expr) {
  capturePrimarySpanIfUnset(expr.sourceLine, expr.sourceColumn);
  if (currentDefinitionContext_ != nullptr) {
    captureRelatedSpan(currentDefinitionContext_->sourceLine,
                       currentDefinitionContext_->sourceColumn,
                       "definition: " + currentDefinitionContext_->fullPath);
  }
  if (currentExecutionContext_ != nullptr) {
    captureRelatedSpan(currentExecutionContext_->sourceLine,
                       currentExecutionContext_->sourceColumn,
                       "execution: " + currentExecutionContext_->fullPath);
  }
}

void SemanticDiagnostics::captureDefinitionContext(const Definition &def) {
  capturePrimarySpanIfUnset(def.sourceLine, def.sourceColumn);
  captureRelatedSpan(def.sourceLine, def.sourceColumn, "definition: " + def.fullPath);
}

void SemanticDiagnostics::captureExecutionContext(const Execution &exec) {
  capturePrimarySpanIfUnset(exec.sourceLine, exec.sourceColumn);
  captureRelatedSpan(exec.sourceLine, exec.sourceColumn, "execution: " + exec.fullPath);
}

bool SemanticDiagnostics::failExprDiagnostic(const Expr &expr, std::string message) {
  const std::string unknownVectorCountTarget =
      "unknown call target: " + canonicalVectorCompatibilityHelperPathOrFallback("count");
  const std::string unknownVectorCapacityTarget =
      "unknown call target: " + canonicalVectorCompatibilityHelperPathOrFallback("capacity");
  if (message.rfind(unknownVectorCountTarget, 0) == 0 && expr.args().size() != 1 &&
      !isExplicitStdNamespacedVectorHelperCall(expr, "count")) {
    message = hasNamedArguments(expr.argNames()) ? "named arguments not supported for builtin calls"
                                                 : "argument count mismatch for builtin count";
  } else if (message.rfind(unknownVectorCapacityTarget, 0) == 0 && expr.args().size() != 1 &&
             !isExplicitStdNamespacedVectorHelperCall(expr, "capacity")) {
    message = hasNamedArguments(expr.argNames()) ? "named arguments not supported for builtin calls"
                                                 : "argument count mismatch for builtin capacity";
  } else if (message ==
                 "unknown call target: " + canonicalVectorCompatibilityHelperPathOrFallback("at") ||
             message == "unknown call target: " +
                            canonicalVectorCompatibilityHelperPathOrFallback("at_unsafe")) {
    // The element read of a builtin `vector<T>` is a stdlib helper, for a local and a parameter alike.
    message += " (indexing a vector needs import /std/collections/*)";
  }
  // A failure the validator already dropped (an inference that failed, cleared `error_` and went another way) leaves
  // the spans its scopes captured. The primary span is only set when none is set, so a new failure, which starts
  // with an empty `error_`, would report that old position: it starts from nothing.
  if (error_.empty()) {
    clearStructuredDiagnosticContext();
  }
  captureExprContext(expr);
  return resultSink_.fail(std::move(message));
}

bool SemanticDiagnostics::failDefinitionDiagnostic(const Definition &def, std::string message) {
  if (error_.empty()) {
    clearStructuredDiagnosticContext();
  }
  captureDefinitionContext(def);
  return resultSink_.fail(std::move(message));
}

bool SemanticDiagnostics::failDefinitionDiagnosticAt(const Definition &def,
                                                     int line,
                                                     int column,
                                                     std::string message) {
  if (error_.empty()) {
    clearStructuredDiagnosticContext();
  }
  if (line > 0 && column > 0) {
    capturePrimarySpanIfUnset(line, column);
  }
  captureDefinitionContext(def);
  return resultSink_.fail(std::move(message));
}

bool SemanticDiagnostics::failExecutionDiagnostic(const Execution &exec, std::string message) {
  if (error_.empty()) {
    clearStructuredDiagnosticContext();
  }
  captureExecutionContext(exec);
  return resultSink_.fail(std::move(message));
}

bool SemanticDiagnostics::definitionDiagnosticOrderLess(const Definition *left,
                                                        const Definition *right) {
  const std::string leftOwningPath = diagnosticOwningPath(left->fullPath);
  const std::string rightOwningPath = diagnosticOwningPath(right->fullPath);
  if (leftOwningPath != rightOwningPath) {
    return leftOwningPath < rightOwningPath;
  }
  const int leftLine = diagnosticOrderCoordinate(left->sourceLine);
  const int rightLine = diagnosticOrderCoordinate(right->sourceLine);
  if (leftLine != rightLine) {
    return leftLine < rightLine;
  }
  const int leftColumn = diagnosticOrderCoordinate(left->sourceColumn);
  const int rightColumn = diagnosticOrderCoordinate(right->sourceColumn);
  if (leftColumn != rightColumn) {
    return leftColumn < rightColumn;
  }
  return left->fullPath < right->fullPath;
}

void SemanticDiagnostics::sortDefinitionsForDiagnosticOrder(
    std::vector<const Definition *> &definitions) {
  std::stable_sort(definitions.begin(), definitions.end(), [](const Definition *left,
                                                              const Definition *right) {
    return definitionDiagnosticOrderLess(left, right);
  });
}

bool SemanticDiagnostics::typeResolutionNodeDiagnosticOrderLess(
    const TypeResolutionGraphNode &left, const TypeResolutionGraphNode &right) {
  if (left.scopePath != right.scopePath) {
    return left.scopePath < right.scopePath;
  }
  const int leftLine = diagnosticOrderCoordinate(left.sourceLine);
  const int rightLine = diagnosticOrderCoordinate(right.sourceLine);
  if (leftLine != rightLine) {
    return leftLine < rightLine;
  }
  const int leftColumn = diagnosticOrderCoordinate(left.sourceColumn);
  const int rightColumn = diagnosticOrderCoordinate(right.sourceColumn);
  if (leftColumn != rightColumn) {
    return leftColumn < rightColumn;
  }
  if (left.resolvedPath != right.resolvedPath) {
    return left.resolvedPath < right.resolvedPath;
  }
  if (left.kind != right.kind) {
    return static_cast<int>(left.kind) < static_cast<int>(right.kind);
  }
  if (left.id != right.id) {
    return left.id < right.id;
  }
  return left.label < right.label;
}

void SemanticDiagnostics::sortTypeResolutionNodesForDiagnosticOrder(
    std::vector<const TypeResolutionGraphNode *> &nodes) {
  std::stable_sort(nodes.begin(),
                   nodes.end(),
                   [](const TypeResolutionGraphNode *left,
                      const TypeResolutionGraphNode *right) {
                     return typeResolutionNodeDiagnosticOrderLess(*left, *right);
                   });
}

bool SemanticDiagnostics::collectDuplicateDefinitionDiagnostics(const Program &program) {
  std::unordered_map<std::string, std::vector<const Definition *>> definitionsByPath;
  definitionsByPath.reserve(program.definitions.size());
  for (const auto &def : program.definitions) {
    definitionsByPath[def.fullPath].push_back(&def);
  }

  struct DuplicateGroup {
    std::string path;
    std::vector<const Definition *> definitions;
  };
  std::vector<DuplicateGroup> duplicateGroups;
  duplicateGroups.reserve(definitionsByPath.size());
  for (auto &entry : definitionsByPath) {
    if (entry.second.size() <= 1) {
      continue;
    }
    auto &defs = entry.second;
    sortDefinitionsForDiagnosticOrder(defs);
    duplicateGroups.push_back(DuplicateGroup{entry.first, defs});
  }
  if (duplicateGroups.empty()) {
    return true;
  }

  std::stable_sort(duplicateGroups.begin(),
                   duplicateGroups.end(),
                   [](const DuplicateGroup &left, const DuplicateGroup &right) {
                     const Definition *leftDef = left.definitions.front();
                     const Definition *rightDef = right.definitions.front();
                     if (definitionDiagnosticOrderLess(leftDef, rightDef)) {
                       return true;
                     }
                     if (definitionDiagnosticOrderLess(rightDef, leftDef)) {
                       return false;
                     }
                     return left.path < right.path;
                   });

  if (shouldCollectStructuredDiagnostics()) {
    std::vector<DiagnosticSinkRecord> records;
    records.reserve(duplicateGroups.size());
    for (const auto &group : duplicateGroups) {
      DiagnosticSinkRecord record;
      record.message = "duplicate definition: " + group.path;
      const Definition *primary = group.definitions.front();
      if (primary->sourceLine > 0 && primary->sourceColumn > 0) {
        record.primarySpan.line = primary->sourceLine;
        record.primarySpan.column = primary->sourceColumn;
        record.primarySpan.endLine = primary->sourceLine;
        record.primarySpan.endColumn = primary->sourceColumn;
        record.hasPrimarySpan = true;
      }
      for (const Definition *def : group.definitions) {
        if (def->sourceLine <= 0 || def->sourceColumn <= 0) {
          continue;
        }
        const std::string label = "definition: " + def->fullPath;
        bool duplicateSpan = false;
        for (const auto &existing : record.relatedSpans) {
          if (existing.span.line == def->sourceLine && existing.span.column == def->sourceColumn &&
              existing.label == label) {
            duplicateSpan = true;
            break;
          }
        }
        if (duplicateSpan) {
          continue;
        }
        DiagnosticRelatedSpan span;
        span.span.line = def->sourceLine;
        span.span.column = def->sourceColumn;
        span.span.endLine = def->sourceLine;
        span.span.endColumn = def->sourceColumn;
        span.label = label;
        record.relatedSpans.push_back(std::move(span));
      }
      records.push_back(std::move(record));
    }
    resultSink_.setRecords(std::move(records));
  }

  return failUncontextualizedDiagnostic("duplicate definition: " +
                                        duplicateGroups.front().path);
}

bool SemanticDiagnostics::shouldCollectStructuredDiagnostics() const {
  return resultSink_.shouldCollectStructuredDiagnostics();
}

void SemanticDiagnostics::clearStructuredDiagnosticContext() {
  resultSink_.clearContext();
}

bool SemanticDiagnostics::runWithPreservedDiagnostic(const std::function<bool()> &fn) const {
  auto *self = const_cast<SemanticDiagnostics *>(this);
  const std::string previousError = self->error_;
  DiagnosticSinkContext previousContext = self->resultSink_.saveContext();
  self->error_.clear();
  const bool ok = fn();
  self->error_ = previousError;
  self->resultSink_.restoreContext(std::move(previousContext));
  return ok;
}

void SemanticDiagnostics::moveCurrentStructuredDiagnosticTo(
    std::vector<SemanticDiagnosticRecord> &out) {
  resultSink_.moveCurrentDiagnosticTo(out);
}

void SemanticDiagnostics::rememberFirstCollectedDiagnosticMessage(const std::string &message) {
  resultSink_.rememberFirstCollectedMessage(message);
}

bool SemanticDiagnostics::failUncontextualizedDiagnostic(std::string message) {
  return resultSink_.fail(std::move(message));
}

bool SemanticDiagnostics::failInContext(const Expr *expr,
                                        const Definition *def,
                                        std::string message) {
  if (expr != nullptr) {
    return failExprDiagnostic(*expr, std::move(message));
  }
  if (def != nullptr) {
    return failDefinitionDiagnostic(*def, std::move(message));
  }
  return failUncontextualizedDiagnostic(std::move(message));
}

bool SemanticDiagnostics::publishCurrentStructuredDiagnosticNow() {
  return resultSink_.publishCurrentDiagnosticNow();
}

bool SemanticDiagnostics::finalizeCollectedStructuredDiagnostics(
    std::vector<SemanticDiagnosticRecord> &records) {
  return resultSink_.finalizeCollectedDiagnostics(records);
}

std::string
SemanticDiagnostics::formatLocalGeneratedStructEscapeDiagnostic(const Program &program,
                                                                const std::string &structPath) {
  auto sourcePointText = [](int line, int column) {
    return std::to_string(line) + ":" + std::to_string(column);
  };

  const Definition *structDef = nullptr;
  for (const auto &def : program.definitions) {
    if (def.fullPath == structPath) {
      structDef = &def;
      break;
    }
  }

  std::string message = "local generated struct cannot escape return type: " + structPath;
  if (structDef == nullptr) {
    return message;
  }

  const std::size_t branchMarker = structPath.find("__ct_if_");
  std::string selectedBranch;
  if (branchMarker != std::string::npos) {
    const std::size_t branchStart = branchMarker + std::string("__ct_if_").size();
    const std::size_t branchEnd = structPath.find('_', branchStart);
    if (branchEnd != std::string::npos && branchEnd > branchStart) {
      selectedBranch = structPath.substr(branchStart, branchEnd - branchStart);
      message += " (selected compile-time branch: ";
      message += selectedBranch;
    } else {
      message += " (selected compile-time branch";
    }
  } else {
    if (structDef->sourceLine > 0 && structDef->sourceColumn > 0) {
      message += " (local type defined at ";
      message += sourcePointText(structDef->sourceLine, structDef->sourceColumn);
    } else {
      message += " (local type definition source unknown";
    }
  }

  if (branchMarker != std::string::npos) {
    if (structDef->sourceLine > 0 && structDef->sourceColumn > 0) {
      message += "; local type defined at ";
      message += sourcePointText(structDef->sourceLine, structDef->sourceColumn);
    } else {
      message += "; local type definition source unknown";
    }
  }

  message += "\ngenerated type path: ";
  message += structPath;
  if (!selectedBranch.empty()) {
    message += "\nselected compile-time branch: ";
    message += selectedBranch;
  }
  if (structDef->sourceLine > 0 && structDef->sourceColumn > 0) {
    message += "\nlocal generated type source: ";
    message += sourcePointText(structDef->sourceLine, structDef->sourceColumn);
  }

  const Definition *parentDef = nullptr;
  for (const auto &def : program.definitions) {
    if (def.fullPath == structDef->namespacePrefix) {
      parentDef = &def;
      break;
    }
  }
  if (parentDef == nullptr) {
    message += ")";
    return message;
  }

  struct TypeLocalFact {
    std::string name;
    int line = 0;
    int column = 0;
  };
  std::vector<TypeLocalFact> typeLocals;
  for (const auto &stmt : parentDef->statements) {
    if (stmt.sourceLine == structDef->sourceLine && stmt.sourceColumn == structDef->sourceColumn) {
      break;
    }
    if (!isCompileTimeTypeBinding(stmt)) {
      continue;
    }
    typeLocals.push_back({stmt.name(), stmt.sourceLine, stmt.sourceColumn});
  }

  auto referencesTypeLocal = [](const Transform &transform, const TypeLocalFact &fact) {
    auto nameMatches = [](const std::string &candidate, const std::string &name) {
      if (candidate == name) {
        return true;
      }
      const std::string suffix = "/" + name;
      return candidate.size() >= suffix.size() &&
             candidate.compare(candidate.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    if (nameMatches(transform.name, fact.name)) {
      return true;
    }
    for (const auto &arg : transform.templateArgs) {
      if (nameMatches(arg, fact.name)) {
        return true;
      }
    }
    return false;
  };

  std::vector<TypeLocalFact> referencedFacts;
  for (const auto &field : structDef->statements) {
    for (const auto &transform : field.transforms()) {
      if (isBindingAuxTransformName(transform.name)) {
        continue;
      }
      for (const auto &fact : typeLocals) {
        if (!referencesTypeLocal(transform, fact)) {
          continue;
        }
        const bool alreadyRecorded =
            std::any_of(referencedFacts.begin(),
                        referencedFacts.end(),
                        [&](const TypeLocalFact &existing) { return existing.name == fact.name; });
        if (!alreadyRecorded) {
          referencedFacts.push_back(fact);
        }
      }
    }
  }

  if (!referencedFacts.empty()) {
    message += "; type facts: ";
    for (std::size_t i = 0; i < referencedFacts.size(); ++i) {
      if (i > 0) {
        message += ", ";
      }
      message += referencedFacts[i].name;
      if (referencedFacts[i].line > 0 && referencedFacts[i].column > 0) {
        message += " at ";
        message += sourcePointText(referencedFacts[i].line, referencedFacts[i].column);
      }
    }
    message += "\nlocal type fact provenance:";
    for (const auto &fact : referencedFacts) {
      message += "\n- ";
      message += fact.name;
      if (fact.line > 0 && fact.column > 0) {
        message += " at ";
        message += sourcePointText(fact.line, fact.column);
      } else {
        message += " at source unknown";
      }
    }
  }
  message += "\nhint: keep branch-local generated structs inside the selected "
             "ct_if branch or return a top-level type.";
  message += ")";
  return message;
}

} // namespace primec::semantics
