#pragma once

#include "primec/ast/Ast.h"
#include "primec/hir/Hir.h"

#include <cassert>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace primec::ir_lowerer {

class HirExprView;

// A transform as the view reads it: the text lives in the HIR symbol table or in the built node.
struct HirExprStrings {
  const std::vector<std::string> *built = nullptr;
  const std::vector<SymbolId> *symbols = nullptr;

  size_t size() const noexcept {
    return built != nullptr ? built->size() : symbols->size();
  }
  bool empty() const noexcept {
    return size() == 0;
  }
  const std::string &operator[](size_t index) const;
  const std::string &front() const {
    return (*this)[0];
  }
  const std::string &back() const {
    return (*this)[size() - 1];
  }
  class Iterator {
  public:
    const std::string &operator*() const {
      return (*owner_)[index_];
    }
    Iterator &operator++() {
      ++index_;
      return *this;
    }
    bool operator!=(const Iterator &other) const {
      return index_ != other.index_;
    }

  private:
    friend struct HirExprStrings;
    const HirExprStrings *owner_ = nullptr;
    size_t index_ = 0;
  };
  Iterator begin() const {
    Iterator it;
    it.owner_ = this;
    return it;
  }
  Iterator end() const {
    Iterator it;
    it.owner_ = this;
    it.index_ = size();
    return it;
  }
};

struct HirExprTransformView {
  const std::string &name;
  HirExprStrings templateArgs;
  HirExprStrings arguments;
};

// The expressions the lowering builds itself (rewrites, synthesized calls): the overlay owns them for as long as the
// lowering that built them needs their views.
class HirExprOverlay {
public:
  // Takes the built node; the view answers from it.
  HirExprView adopt(Expr built);

private:
  std::deque<Expr> nodes_;
};

enum class HirExprChildren : uint8_t { Args, BodyArguments };

class HirExprViewRange;

// The read API the lowerer uses on `Expr`. A view answers from the `Expr` it was made from (the lowering's own
// expression: the lowerer builds, rewrites and walks them), or, when made with `of` and the HIR in scope has a node for
// the expression's id, from that `HirAstNode`. The flag and number members keep the spelling of `Expr`'s members.
class HirExprView {
public:
  // A view of the expression itself: what a lowerer function gets for the `const Expr &` it took before.
  HirExprView(const Expr &expr);

  // A view of the node of the program the HIR knows by this expression's id, else of the expression itself.
  static HirExprView of(const Expr &expr);

  bool fromHir() const noexcept {
    return node_ != nullptr;
  }
  // The expression a view of an expression stands for, for the helpers that still take `Expr`. Not for a view of a
  // HIR node.
  const Expr &asExpr() const noexcept {
    requireBuilt();
    return *built_;
  }

  // Transitional: a view of an expression passes where the expression is still the parameter type.
  operator const Expr &() const noexcept {
    return asExpr();
  }

  Expr::Kind kind() const noexcept {
    return kind_;
  }
  bool isLiteral() const noexcept {
    return kind_ == Expr::Kind::Literal;
  }
  bool isBoolLiteral() const noexcept {
    return kind_ == Expr::Kind::BoolLiteral;
  }
  bool isFloatLiteral() const noexcept {
    return kind_ == Expr::Kind::FloatLiteral;
  }
  bool isStringLiteral() const noexcept {
    return kind_ == Expr::Kind::StringLiteral;
  }
  bool isCall() const noexcept {
    return kind_ == Expr::Kind::Call;
  }
  bool isName() const noexcept {
    return kind_ == Expr::Kind::Name;
  }

  const std::string &name() const;
  const std::string &namespacePrefix() const;
  const std::string &resolvedCallPath() const;
  // The name the call was written with before a rewrite renamed it, empty when none.
  const std::string &sourceName() const;
  uint64_t literalValue() const noexcept {
    return literalValue_;
  }
  const std::string &floatValue() const;
  const std::string &stringValue() const;
  const char *integerTypeName() const;
  uint64_t hirNodeId() const noexcept {
    return semanticNodeId != 0 ? semanticNodeId : rewrittenFromNodeId;
  }

  size_t argCount() const noexcept;
  HirExprView arg(size_t index) const;
  // The label of an argument, nullopt for none.
  std::optional<std::string> argName(size_t index) const;
  size_t bodyArgumentCount() const noexcept;
  HirExprView bodyArgument(size_t index) const;
  HirExprViewRange args() const;
  HirExprViewRange bodyArguments() const;
  size_t templateArgCount() const noexcept;
  const std::string &templateArg(size_t index) const;
  size_t transformCount() const noexcept;
  HirExprTransformView transform(size_t index) const;
  // The labels, the template arguments and the transforms as the AST holds them: only for a view of an expression
  // (the HIR spellings are `argName`, `templateArg` and `transform`).
  const std::vector<std::optional<std::string>> &argNames() const noexcept {
    requireBuilt();
    return built_->argNames();
  }
  const std::vector<std::string> &templateArgs() const noexcept {
    requireBuilt();
    return built_->templateArgs();
  }
  const std::vector<Transform> &transforms() const noexcept {
    requireBuilt();
    return built_->transforms();
  }

  // What `Expr` keeps in public members.
  uint64_t semanticNodeId = 0;
  uint64_t rewrittenFromNodeId = 0;
  int sourceLine = 0;
  int sourceColumn = 0;
  int intWidth = 32;
  int floatWidth = 32;
  bool isUnsigned = false;
  bool boolValue = false;
  bool sourceIsMethodCall = false;
  bool hasBodyArguments = false;
  bool isBinding = false;
  bool isBraceConstructor = false;
  bool isMethodCall = false;
  bool isFieldAccess = false;
  bool isLambda = false;
  bool isSpread = false;

private:
  friend class HirExprOverlay;
  HirExprView() = default;
  // The AST-typed accessors answer only for a view of an expression: a view of a HIR node has no `Expr` to give.
  void requireBuilt() const noexcept {
    if (built_ == nullptr) {
      std::abort();
    }
  }
  void takeFlags(const Expr &expr) noexcept;
  void takeFlags(const HirAstNode &node, uint64_t id) noexcept;
  size_t childCount(HirExprChildren which) const noexcept;
  HirExprView child(HirExprChildren which, size_t index) const;

  const HirAstNode *node_ = nullptr;
  const Expr *built_ = nullptr;
  Expr::Kind kind_ = Expr::Kind::Call;
  uint64_t literalValue_ = 0;
};

// A sequence of expressions as views: the arguments or body arguments of a view, or a list of statements.
class HirExprViewRange {
public:
  // A list of expressions (the statements of a body, the parameters of a definition).
  HirExprViewRange(const std::vector<Expr> &list)
      : list_(&list), data_(list.data()), count_(list.size()) {
  }
  // A braced list written at the call: it lives as long as the full expression the range is an argument of.
  HirExprViewRange(std::initializer_list<Expr> list) : data_(list.begin()), count_(list.size()) {
  }

  class Iterator {
  public:
    HirExprView operator*() const {
      return (*owner_)[index_];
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
    Iterator(const HirExprViewRange *owner, size_t index) : owner_(owner), index_(index) {
    }
    const HirExprViewRange *owner_;
    size_t index_;
  };

  size_t size() const noexcept {
    return count_;
  }
  bool empty() const noexcept {
    return count_ == 0;
  }
  HirExprView operator[](size_t index) const {
    if (data_ != nullptr) {
      return HirExprView(data_[index]);
    }
    return which_ == HirExprChildren::Args ? parent_->arg(index) : parent_->bodyArgument(index);
  }
  HirExprView front() const {
    return (*this)[0];
  }
  HirExprView back() const {
    return (*this)[count_ - 1];
  }
  // The list itself, for the helpers that still take `std::vector<Expr>`: a range of the arguments of a view of an
  // expression is a range of that expression's list; only a range of the arguments of a HIR node has none.
  const std::vector<Expr> &asList() const noexcept {
    if (list_ == nullptr) {
      std::abort();
    }
    return *list_;
  }
  operator const std::vector<Expr> &() const noexcept {
    return asList();
  }
  Iterator begin() const {
    return Iterator(this, 0);
  }
  Iterator end() const {
    return Iterator(this, count_);
  }

private:
  friend class HirExprView;
  HirExprViewRange(const HirExprView &parent, HirExprChildren which, size_t count)
      : parent_(parent), which_(which), count_(count) {
  }

  // A range keeps the view it reads (a view is small), so a range outlives the expression that made it.
  std::optional<HirExprView> parent_;
  HirExprChildren which_ = HirExprChildren::Args;
  const std::vector<Expr> *list_ = nullptr;
  const Expr *data_ = nullptr;
  size_t count_ = 0;
};

// The canonical callback aliases over expressions: one name per signature.
using ExprPredicateFn = std::function<bool(const HirExprView &)>;
using ExprStringFn = std::function<std::string(const HirExprView &)>;

} // namespace primec::ir_lowerer
