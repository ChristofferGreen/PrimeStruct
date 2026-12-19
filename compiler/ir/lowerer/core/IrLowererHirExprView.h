#pragma once

#include "primec/ast/Ast.h"
#include "primec/hir/Hir.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>
#include <vector>

namespace primec::ir_lowerer {

class HirExprView;

// A transform as the view reads it: the text points into the HIR symbol table or into the built node.
struct HirExprTransformView {
  std::string_view name;
  std::vector<std::string_view> templateArgs;
  std::vector<std::string_view> arguments;
};

// The expressions the lowering builds itself (rewrites, synthesized calls): they carry no `semanticNodeId`, so the HIR
// has no node for them. The overlay owns them for as long as the lowering that built them needs their views.
class HirExprOverlay {
public:
  // Takes the built node; the view answers from it (its children that have a HIR node answer from the HIR).
  HirExprView adopt(Expr built);

private:
  std::deque<Expr> nodes_;
};

enum class HirExprChildren : uint8_t { Args, BodyArguments };

class HirExprViewRange;

// The read API the lowerer uses on `Expr`, answered from the `HirAstNode` of the HIR in scope (by `semanticNodeId`), or,
// for a node the lowering built (`semanticNodeId == 0`), from that node held by an overlay.
class HirExprView {
public:
  // The view of a node of the program: by its node id when the HIR in scope has the node, else the node itself
  // (which must outlive the view).
  static HirExprView of(const Expr &expr);

  bool isNull() const noexcept {
    return node_ == nullptr && built_ == nullptr;
  }
  // True when the HIR answers (rather than a built node).
  bool fromHir() const noexcept {
    return node_ != nullptr;
  }

  HirAstNodeKind kind() const noexcept;
  bool isLiteral() const noexcept {
    return kind() == HirAstNodeKind::Literal;
  }
  bool isBoolLiteral() const noexcept {
    return kind() == HirAstNodeKind::BoolLiteral;
  }
  bool isFloatLiteral() const noexcept {
    return kind() == HirAstNodeKind::FloatLiteral;
  }
  bool isStringLiteral() const noexcept {
    return kind() == HirAstNodeKind::StringLiteral;
  }
  bool isCall() const noexcept {
    return kind() == HirAstNodeKind::Call;
  }
  bool isName() const noexcept {
    return kind() == HirAstNodeKind::Name;
  }

  std::string_view name() const;
  std::string_view namespacePrefix() const;
  std::string_view resolvedCallPath() const;
  // The name the call was written with before a rewrite renamed it, empty when none.
  std::string_view sourceName() const;
  uint64_t literalValue() const noexcept;
  bool boolValue() const noexcept;
  std::string_view floatValue() const;
  std::string_view stringValue() const;
  int intWidth() const noexcept;
  int floatWidth() const noexcept;
  bool isUnsigned() const noexcept;
  const char *integerTypeName() const;

  bool isBinding() const noexcept;
  bool isBraceConstructor() const noexcept;
  bool isMethodCall() const noexcept;
  bool isFieldAccess() const noexcept;
  bool isLambda() const noexcept;
  bool isSpread() const noexcept;
  bool hasBodyArguments() const noexcept;

  // The node id the program gave this node (0 for a built node), and the id the HIR knows it by.
  uint64_t semanticNodeId() const noexcept;
  uint64_t hirNodeId() const noexcept;
  int sourceLine() const noexcept;
  int sourceColumn() const noexcept;

  size_t argCount() const noexcept;
  HirExprView arg(size_t index) const;
  // The label of an argument, nullopt for none.
  std::optional<std::string_view> argName(size_t index) const;
  size_t bodyArgumentCount() const noexcept;
  HirExprView bodyArgument(size_t index) const;
  HirExprViewRange args() const;
  HirExprViewRange bodyArguments() const;

  size_t templateArgCount() const noexcept;
  std::string_view templateArg(size_t index) const;
  size_t transformCount() const noexcept;
  HirExprTransformView transform(size_t index) const;

private:
  friend class HirExprOverlay;
  HirExprView() = default;
  size_t childCount(HirExprChildren which) const noexcept;
  HirExprView child(HirExprChildren which, size_t index) const;

  const HirAstNode *node_ = nullptr;
  uint64_t nodeId_ = 0;
  const Expr *built_ = nullptr;
};

// The arguments (or body arguments) of a view, as views.
class HirExprViewRange {
public:
  class Iterator {
  public:
    HirExprView operator*() const {
      return which_ == HirExprChildren::Args ? parent_.arg(index_) : parent_.bodyArgument(index_);
    }
    Iterator &operator++() {
      ++index_;
      return *this;
    }
    bool operator!=(const Iterator &other) const {
      return index_ != other.index_;
    }

  private:
    friend class HirExprViewRange;
    Iterator(HirExprView parent, HirExprChildren which, size_t index)
        : parent_(parent), which_(which), index_(index) {}
    HirExprView parent_;
    HirExprChildren which_;
    size_t index_;
  };

  size_t size() const noexcept {
    return count_;
  }
  bool empty() const noexcept {
    return count_ == 0;
  }
  HirExprView operator[](size_t index) const {
    return which_ == HirExprChildren::Args ? parent_.arg(index) : parent_.bodyArgument(index);
  }
  Iterator begin() const {
    return Iterator(parent_, which_, 0);
  }
  Iterator end() const {
    return Iterator(parent_, which_, count_);
  }

private:
  friend class HirExprView;
  HirExprViewRange(HirExprView parent, HirExprChildren which, size_t count)
      : parent_(parent), which_(which), count_(count) {}

  HirExprView parent_;
  HirExprChildren which_;
  size_t count_;
};

} // namespace primec::ir_lowerer
