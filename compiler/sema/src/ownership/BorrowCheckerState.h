#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "primec/ast/Ast.h"

namespace primec::semantics {

struct BorrowLivenessRange {
  const std::vector<Expr> *statements = nullptr;
  size_t startIndex = 0;
};

struct MoveArgumentSite {
  const Expr *node = nullptr;
  int line = 0;
  int column = 0;

  bool matches(const Expr &expr) const {
    return &expr == node || (line > 0 && expr.sourceLine == line && expr.sourceColumn == column);
  }
};

struct TaskHandleState {
  std::string resultType;
  bool live = false;
  bool waited = false;
  int waitLine = 0;
  int waitColumn = 0;
};

// Who owns what a `pick` arm's payload binding stands for (docs/spec/value-lifecycle.md).
enum class PickPayloadOwner { Untracked, Binding, Lent };

struct BorrowCheckerState {
  std::unordered_set<std::string> movedBindings;
  std::unordered_map<std::string, MoveArgumentSite> moveArgumentSites;
  std::unordered_set<std::string> lentPickPayloadBinders;
  std::unordered_set<std::string> endedReferenceBorrows;
  std::vector<BorrowLivenessRange> tailLivenessRanges;
  const Expr *currentBorrowStatement = nullptr;
  std::unordered_map<std::string, TaskHandleState> taskHandles;
  int taskHandleRecordingSuppressionDepth = 0;
};

struct MovedScope {
  BorrowCheckerState &state;
  std::unordered_set<std::string> previous;

  MovedScope(BorrowCheckerState &stateIn, std::unordered_set<std::string> nextIn)
      : state(stateIn), previous(std::move(stateIn.movedBindings)) {
    state.movedBindings = std::move(nextIn);
  }

  ~MovedScope() {
    state.movedBindings = std::move(previous);
  }
};

struct BorrowEndScope {
  BorrowCheckerState &state;
  std::unordered_set<std::string> previous;

  BorrowEndScope(BorrowCheckerState &stateIn, std::unordered_set<std::string> nextIn)
      : state(stateIn), previous(std::move(stateIn.endedReferenceBorrows)) {
    state.endedReferenceBorrows = std::move(nextIn);
  }

  ~BorrowEndScope() {
    state.endedReferenceBorrows = std::move(previous);
  }
};

struct SuppressTaskHandleRecordingScope {
  BorrowCheckerState &state;

  explicit SuppressTaskHandleRecordingScope(BorrowCheckerState &stateIn) : state(stateIn) {
    ++state.taskHandleRecordingSuppressionDepth;
  }

  ~SuppressTaskHandleRecordingScope() {
    --state.taskHandleRecordingSuppressionDepth;
  }
};

struct BorrowContinuationScope {
  BorrowCheckerState &state;
  size_t previousRangeCount = 0;
  const Expr *previousStatement = nullptr;

  BorrowContinuationScope(BorrowCheckerState &stateIn, const Expr *statementIn)
      : state(stateIn), previousRangeCount(stateIn.tailLivenessRanges.size()),
        previousStatement(stateIn.currentBorrowStatement) {
    state.currentBorrowStatement = statementIn;
  }

  void push(const std::vector<Expr> *statements, size_t startIndex) {
    if (statements != nullptr && startIndex < statements->size()) {
      state.tailLivenessRanges.push_back(BorrowLivenessRange{statements, startIndex});
    }
  }

  ~BorrowContinuationScope() {
    state.tailLivenessRanges.resize(previousRangeCount);
    state.currentBorrowStatement = previousStatement;
  }
};

inline void forgetMovedBindingInState(const std::string &name, BorrowCheckerState &state) {
  state.movedBindings.erase(name);
  state.moveArgumentSites.erase(name);
}

} // namespace primec::semantics
