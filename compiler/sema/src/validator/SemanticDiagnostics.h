#pragma once

#include <functional>
#include <string>
#include <vector>

#include "validator/SemanticsValidationTypes.h"
#include "primec/ast/Ast.h"
#include "primec/semantics/SemanticValidationResult.h"

namespace primec::semantics {

struct TypeResolutionGraphNode;

class SemanticDiagnostics {
public:
  SemanticDiagnostics(std::string &error,
                      SemanticDiagnosticInfo *diagnosticInfo,
                      bool collectDiagnostics);

  std::string &error() {
    return error_;
  }
  const std::string &error() const {
    return error_;
  }
  void reset() {
    resultSink_.reset();
  }

  const Expr *currentExpr() const {
    return currentExprContext_;
  }
  const Definition *currentDefinition() const {
    return currentDefinitionContext_;
  }
  const Execution *currentExecution() const {
    return currentExecutionContext_;
  }
  void setCurrentExpr(const Expr *expr) {
    currentExprContext_ = expr;
  }
  void setCurrentDefinition(const Definition *def) {
    currentDefinitionContext_ = def;
  }
  void setCurrentExecution(const Execution *exec) {
    currentExecutionContext_ = exec;
  }
  void clearActiveContexts() {
    currentExprContext_ = nullptr;
    currentDefinitionContext_ = nullptr;
    currentExecutionContext_ = nullptr;
  }

  void capturePrimarySpanIfUnset(int line, int column);
  void captureRelatedSpan(int line, int column, const std::string &label);
  void captureExprContext(const Expr &expr);
  void captureDefinitionContext(const Definition &def);
  void captureExecutionContext(const Execution &exec);

  bool failExprDiagnostic(const Expr &expr, std::string message);
  bool failDefinitionDiagnostic(const Definition &def, std::string message);
  // A diagnostic about one part of a definition's signature (its return type): the primary span is that part, at
  // `line`:`column`, and the definition is the related span. A zero position falls back to the definition.
  bool failDefinitionDiagnosticAt(const Definition &def, int line, int column, std::string message);
  bool failExecutionDiagnostic(const Execution &exec, std::string message);
  bool failUncontextualizedDiagnostic(std::string message);
  // The shared fallback ladder of a diagnostic raised where the nearest context may be missing: the expression when
  // given, else the definition when given, else a diagnostic with no source context.
  bool failInContext(const Expr *expr, const Definition *def, std::string message);

  static bool definitionDiagnosticOrderLess(const Definition *left, const Definition *right);
  static void sortDefinitionsForDiagnosticOrder(std::vector<const Definition *> &definitions);
  static bool typeResolutionNodeDiagnosticOrderLess(const TypeResolutionGraphNode &left,
                                                    const TypeResolutionGraphNode &right);
  static void
  sortTypeResolutionNodesForDiagnosticOrder(std::vector<const TypeResolutionGraphNode *> &nodes);

  bool collectDuplicateDefinitionDiagnostics(const Program &program);
  static std::string formatLocalGeneratedStructEscapeDiagnostic(const Program &program,
                                                                const std::string &structPath);
  bool shouldCollectStructuredDiagnostics() const;
  void clearStructuredDiagnosticContext();
  // Runs a speculative check; a failure inside leaves neither its message nor its spans behind.
  bool runWithPreservedDiagnostic(const std::function<bool()> &fn) const;
  void moveCurrentStructuredDiagnosticTo(std::vector<SemanticDiagnosticRecord> &out);
  void rememberFirstCollectedDiagnosticMessage(const std::string &message);
  bool publishCurrentStructuredDiagnosticNow();
  bool finalizeCollectedStructuredDiagnostics(std::vector<SemanticDiagnosticRecord> &records);
  void setDiagnosticRecords(std::vector<SemanticDiagnosticRecord> records) {
    resultSink_.setRecords(std::move(records));
  }
  bool failDiagnosticMessage(std::string message) {
    return resultSink_.fail(std::move(message));
  }

  struct ExprContextScope {
    SemanticDiagnostics &diagnostics;
    const Expr *previous;
    const Expr &current;
    ExprContextScope(SemanticDiagnostics &diagnosticsIn, const Expr &exprIn)
        : diagnostics(diagnosticsIn), previous(diagnosticsIn.currentExprContext_), current(exprIn) {
      diagnostics.currentExprContext_ = &exprIn;
    }
    ~ExprContextScope() {
      if (!diagnostics.error_.empty()) {
        diagnostics.captureExprContext(current);
      }
      diagnostics.currentExprContext_ = previous;
    }
  };

  struct DefinitionContextScope {
    SemanticDiagnostics &diagnostics;
    const Definition *previous;
    const Definition &current;
    DefinitionContextScope(SemanticDiagnostics &diagnosticsIn, const Definition &defIn)
        : diagnostics(diagnosticsIn), previous(diagnosticsIn.currentDefinitionContext_),
          current(defIn) {
      diagnostics.currentDefinitionContext_ = &defIn;
    }
    ~DefinitionContextScope() {
      if (!diagnostics.error_.empty()) {
        diagnostics.captureDefinitionContext(current);
      }
      diagnostics.currentDefinitionContext_ = previous;
    }
  };

  struct ExecutionContextScope {
    SemanticDiagnostics &diagnostics;
    const Execution *previous;
    const Execution &current;
    ExecutionContextScope(SemanticDiagnostics &diagnosticsIn, const Execution &execIn)
        : diagnostics(diagnosticsIn), previous(diagnosticsIn.currentExecutionContext_),
          current(execIn) {
      diagnostics.currentExecutionContext_ = &execIn;
    }
    ~ExecutionContextScope() {
      if (!diagnostics.error_.empty()) {
        diagnostics.captureExecutionContext(current);
      }
      diagnostics.currentExecutionContext_ = previous;
    }
  };

  struct WorkerLocalDefinitionValidationScope {
    SemanticDiagnostics &diagnostics;
    ValidationState &currentState;
    DefinitionValidationSliceContext &context;
    const Definition *previousDefinition = nullptr;
    ValidationState previousValidationState;

    WorkerLocalDefinitionValidationScope(SemanticDiagnostics &diagnosticsIn,
                                         ValidationState &currentStateIn,
                                         DefinitionValidationSliceContext &contextIn)
        : diagnostics(diagnosticsIn), currentState(currentStateIn), context(contextIn),
          previousDefinition(diagnosticsIn.currentDefinitionContext_),
          previousValidationState(std::move(currentStateIn)) {
      diagnostics.currentDefinitionContext_ = context.definition;
      currentState = std::move(context.validationState);
    }

    ~WorkerLocalDefinitionValidationScope() {
      if (!diagnostics.error_.empty() && context.definition != nullptr) {
        diagnostics.captureDefinitionContext(*context.definition);
      }
      context.validationState = std::move(currentState);
      diagnostics.currentDefinitionContext_ = previousDefinition;
      currentState = std::move(previousValidationState);
    }
  };

private:
  std::string &error_;
  SemanticValidationResultSink resultSink_;
  const Expr *currentExprContext_ = nullptr;
  const Definition *currentDefinitionContext_ = nullptr;
  const Execution *currentExecutionContext_ = nullptr;
};

} // namespace primec::semantics
