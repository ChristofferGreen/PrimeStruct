#pragma once

#include "primec/ast/Ast.h"
#include "primec/ast/AstCallPathHelpers.h"
#include "primec/hir/Hir.h"

#include <cassert>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <optional>
#include <memory>
#include <string>
#include <vector>

namespace primec::ir_lowerer {

// The kinds an expression has and the leaf types the lowerer reads out of a definition, spelled for lowerer files that
// do not include the syntax tree.
using HirExprKind = Expr::Kind;
using HirSumVariant = SumVariant;
// A node the lowerer builds itself (a rewritten or synthetic expression) before it reads it through a view.
using HirBuiltExpr = Expr;
using HirBuiltTransform = Transform;
using HirBuiltDefinition = Definition;

class HirExprView;

// A transform as the view reads it: the text lives in the HIR symbol table or in the built node.
struct HirExprStrings {
  const std::vector<std::string> *built = nullptr;
  const std::vector<SymbolId> *symbols = nullptr;

  HirExprStrings() = default;
  HirExprStrings(const std::vector<std::string> *builtList, const std::vector<SymbolId> *symbolList)
      : built(builtList), symbols(symbolList) {
  }
  // Text written in the program, in a list.
  HirExprStrings(const std::vector<std::string> &list) : built(&list) {
  }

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
  std::vector<std::string> toVector() const {
    std::vector<std::string> out;
    out.reserve(size());
    for (size_t i = 0; i < size(); ++i) {
      out.push_back((*this)[i]);
    }
    return out;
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

  Transform toTransform() const {
    Transform out;
    out.name = name;
    out.templateArgs = templateArgs.toVector();
    out.arguments = arguments.toVector();
    return out;
  }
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

// How many expression views the lowerer made, by where they answer from: the syntax tree, or the HIR's AST nodes. A
// debugging aid (`PRIMEC_HIR_VIEW_COUNTS=1` prints it after a lowering); the lane that moves the lowerer off the syntax
// tree is done in a directory when its views come from the HIR.
struct HirViewReadCounts {
  uint64_t astExprViews = 0;
  uint64_t hirExprViews = 0;
  uint64_t astDefinitionViews = 0;
  // Views of an expression the lowerer made itself (it has no node id, so no node of the program could answer for it).
  uint64_t builtExprViews = 0;
  // Children of a built expression whose id named a node the child no longer matched (a rewrite kept the id).
  uint64_t rejectedBuiltChildren = 0;
};
HirViewReadCounts hirViewReadCounts();
void resetHirViewReadCounts();
void countAstDefinitionView() noexcept;
// With `PRIMEC_HIR_VIEW_SITES=1` the lowerer also records the function each AST view was made in; this lists them,
// most views first, as `symbol count` lines.
std::vector<std::string> hirAstViewSites(size_t limit);

class HirParameterList;

enum class HirExprChildren : uint8_t { Args, BodyArguments };

class HirExprViewRange;
class HirExprPtr;
class HirExprTransforms;
class HirExprLabels;

// The read API the lowerer uses on `Expr`. A view answers from the `Expr` it was made from (the lowering's own
// expression: the lowerer builds, rewrites and walks them), or, when made with `of` and the HIR in scope has a node for
// the expression's id, from that `HirAstNode`. The flag and number members keep the spelling of `Expr`'s members.
class HirExprView {
public:
  // A view of the expression itself: what a lowerer function gets for the `const Expr &` it took before.
  HirExprView(const Expr &expr);

  // A view of the node of the program the HIR knows by this expression's id, else of the expression itself.
  static HirExprView of(const Expr &expr);
  // `of` for a child of a lowerer-built expression: the HIR node when the child still is that node, else the
  // expression itself (a rewrite changed it but kept its id).
  static HirExprView ofBuiltChild(const Expr &expr);
  bool stillMatchesNode(const Expr &expr) const;

  bool fromHir() const noexcept {
    return node_ != nullptr;
  }
  // Both views stand for the same expression (the node itself, not an equal one).
  bool sameNode(const HirExprView &other) const noexcept {
    return node_ != nullptr ? node_ == other.node_
                            : (other.node_ == nullptr && built_ == other.built_);
  }
  // A copy of the expression for a lowering step that rewrites it: built from the HIR node of a view of a HIR node.
  Expr toExpr() const;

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
  // How many labels the view lists (zero when none is written, else one per argument).
  size_t argNameCount() const noexcept;
  size_t templateArgCount() const noexcept;
  const std::string &templateArg(size_t index) const;
  size_t transformCount() const noexcept;
  HirExprTransformView transform(size_t index) const;
  HirExprStrings templateArgs() const noexcept;
  HirExprTransforms transforms() const noexcept;
  HirExprLabels argNames() const noexcept;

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
  void takeFlags(const Expr &expr) noexcept;
  void takeFlags(const HirAstNode &node, uint64_t id) noexcept;
  size_t childCount(HirExprChildren which) const noexcept;
  HirExprView child(HirExprChildren which, size_t index) const;

  const HirAstNode *node_ = nullptr;
  const Expr *built_ = nullptr;
  Expr::Kind kind_ = Expr::Kind::Call;
  uint64_t literalValue_ = 0;
};

// The transforms of a view, as views.
class HirExprTransforms {
public:
  // The transforms of a definition or of any list of them.
  HirExprTransforms(const std::vector<Transform> &list) : list_(&list) {
  }
  size_t size() const noexcept;
  bool empty() const noexcept {
    return size() == 0;
  }
  HirExprTransformView operator[](size_t index) const;
  HirExprTransformView front() const {
    return (*this)[0];
  }
  std::vector<Transform> toVector() const;
  // A transform of this name is written.
  bool anyNamed(const std::string &name) const;
  class Iterator {
  public:
    HirExprTransformView operator*() const {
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
    friend class HirExprTransforms;
    Iterator(const HirExprTransforms *owner, size_t index) : owner_(owner), index_(index) {
    }
    const HirExprTransforms *owner_;
    size_t index_;
  };
  Iterator begin() const {
    return Iterator(this, 0);
  }
  Iterator end() const {
    return Iterator(this, size());
  }

private:
  friend class HirExprView;
  explicit HirExprTransforms(const HirExprView &owner) : owner_(owner) {
  }
  std::optional<HirExprView> owner_;
  const std::vector<Transform> *list_ = nullptr;
};

// The argument labels of a view (nullopt for an argument without one).
class HirExprLabels {
public:
  HirExprLabels(const std::vector<std::optional<std::string>> &list) : list_(&list) {
  }
  size_t size() const noexcept;
  bool empty() const noexcept {
    return size() == 0;
  }
  std::optional<std::string> operator[](size_t index) const;
  std::optional<std::string> front() const {
    return (*this)[0];
  }
  class Iterator {
  public:
    std::optional<std::string> operator*() const {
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
    friend class HirExprLabels;
    Iterator(const HirExprLabels *owner, size_t index) : owner_(owner), index_(index) {
    }
    const HirExprLabels *owner_;
    size_t index_;
  };
  Iterator begin() const {
    return Iterator(this, 0);
  }
  Iterator end() const {
    return Iterator(this, size());
  }

private:
  friend class HirExprView;
  explicit HirExprLabels(const HirExprView &owner) : owner_(owner) {
  }
  std::optional<HirExprView> owner_;
  const std::vector<std::optional<std::string>> *list_ = nullptr;
};

// A sequence of expressions as views: the arguments or body arguments of a view, or a list of statements.
class HirExprViewRange {
public:
  // A list of expressions (the statements of a body, the parameters of a definition).
  HirExprViewRange(const std::vector<Expr> &list) : data_(list.data()), count_(list.size()) {
  }
  // The expressions of the program itself (the statements and parameters of a definition): each answers from the HIR
  // node the HIR knows it by, as `HirExprView::of` does.
  // The arguments of a lowerer-built expression: children that still carry a node id answer from the HIR.
  static HirExprViewRange ofBuiltChildren(const std::vector<Expr> &list) {
    HirExprViewRange range = ofProgram(list);
    range.builtChildren_ = true;
    return range;
  }
  static HirExprViewRange ofProgram(const std::vector<Expr> &list) {
    HirExprViewRange range(list);
    range.program_ = true;
    return range;
  }
  // A list of views that are already made (the parameters of a call).
  static HirExprViewRange ofViews(const HirExprView *views, size_t count) {
    HirExprViewRange range;
    range.views_ = views;
    range.count_ = count;
    return range;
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
    if (views_ != nullptr) {
      return views_[index];
    }
    if (data_ != nullptr) {
      if (builtChildren_) {
        return HirExprView::ofBuiltChild(data_[index]);
      }
      return program_ ? HirExprView::of(data_[index]) : HirExprView(data_[index]);
    }
    return which_ == HirExprChildren::Args ? parent_->arg(index) : parent_->bodyArgument(index);
  }
  std::vector<Expr> toVector() const;
  HirExprView front() const {
    return (*this)[0];
  }
  HirExprView back() const {
    return (*this)[count_ - 1];
  }
  Iterator begin() const {
    return Iterator(this, 0);
  }
  Iterator end() const {
    return Iterator(this, count_);
  }

private:
  friend class HirExprView;
  HirExprViewRange() = default;
  HirExprViewRange(const HirExprView &parent, HirExprChildren which, size_t count)
      : parent_(parent), which_(which), count_(count) {
  }

  // A range keeps the view it reads (a view is small), so a range outlives the expression that made it.
  std::optional<HirExprView> parent_;
  HirExprChildren which_ = HirExprChildren::Args;
  const Expr *data_ = nullptr;
  const HirExprView *views_ = nullptr;
  size_t count_ = 0;
  bool program_ = false;
  bool builtChildren_ = false;
};

// A view that may be absent, with the shape of the `const Expr *` it replaces: `->` and `*` read the view, `==` compares
// the nodes themselves.
class HirExprPtr {
public:
  HirExprPtr() = default;
  HirExprPtr(std::nullptr_t) {
  }
  HirExprPtr(const HirExprView &view) : view_(view) {
  }
  HirExprPtr(const Expr *expr) {
    if (expr != nullptr) {
      view_.emplace(*expr);
    }
  }
  // The expression of the program itself, read from the HIR node the HIR knows it by.
  static HirExprPtr ofProgram(const Expr &expr) {
    return HirExprPtr(HirExprView::of(expr));
  }
  explicit operator bool() const noexcept {
    return view_.has_value();
  }
  bool has_value() const noexcept {
    return view_.has_value();
  }
  const HirExprView *operator->() const noexcept {
    return &*view_;
  }
  const HirExprView &operator*() const noexcept {
    return *view_;
  }
  friend bool operator==(const HirExprPtr &left, const HirExprPtr &right) noexcept {
    if (!left || !right) {
      return !left && !right;
    }
    return left->sameNode(*right);
  }
  friend bool operator!=(const HirExprPtr &left, const HirExprPtr &right) noexcept {
    return !(left == right);
  }

private:
  std::optional<HirExprView> view_;
};

// The view of a name-only call (see `syntheticNamedCall`): reads as a `const HirExprView &` for as long as this value
// (or, inside a lowering run, the run) lives.
class SyntheticNamedCall {
public:
  SyntheticNamedCall(const HirExprView *view, std::shared_ptr<const void> owner)
      : view_(view), owner_(std::move(owner)) {
  }
  operator const HirExprView &() const noexcept {
    return *view_;
  }
  const HirExprView &view() const noexcept {
    return *view_;
  }

private:
  const HirExprView *view_;
  std::shared_ptr<const void> owner_;
};

// A call that only carries a name (and a namespace prefix): what a lowering step asks "does a definition of this
// name exist" with. It depends on the text alone (no node id, no pointer into a module). Inside a lowering run
// (`HirLoweringScope`) one is kept per distinct text until the run ends and a lookup makes no new view; with no scope
// alive the value owns a fresh node.
SyntheticNamedCall syntheticNamedCall(const std::string &name,
                                      const std::string &namespacePrefix = {});

// A built expression that depends on a text alone, kept for the lowering run under that key (`make` runs once per
// key). Null with no `HirLoweringScope` alive: the caller then owns the expression itself.
const HirExprView *scopedBuiltView(const std::string &key, const std::function<Expr()> &make);

// The AST helpers of the syntax component that read a call or a field, over a view.
inline std::string normalizedCallName(const HirExprView &expr) {
  std::string normalized = expr.name();
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  return normalized;
}

inline bool isCanonicalCollectionHelperCall(const HirExprView &expr,
                                            std::string_view collectionPath,
                                            std::string_view helperName,
                                            size_t argumentCount) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty() ||
      expr.args().size() != argumentCount) {
    return false;
  }
  const std::string normalized = normalizedCallName(expr);
  const std::string fullPath = std::string(collectionPath) + "/" + std::string(helperName);
  if (normalized.rfind(fullPath, 0) == 0) {
    return true;
  }
  if (normalized != helperName) {
    return false;
  }
  const std::string collectionPathWithSlash = "/" + std::string(collectionPath);
  return expr.namespacePrefix() == collectionPathWithSlash ||
         expr.namespacePrefix() == collectionPath;
}

inline bool isUnstoredConstructionField(const HirExprView &field) {
  for (size_t i = 0; i < field.transformCount(); ++i) {
    if (field.transform(i).name == "ctor_only") {
      return true;
    }
  }
  return false;
}

// The canonical callback aliases over expressions: one name per signature.
using ExprPredicateFn = std::function<bool(const HirExprView &)>;
using ExprStringFn = std::function<std::string(const HirExprView &)>;

// The parameters a call binds: views of the callee's own parameters, and of the parameters the lowerer adds (the `this`
// of a struct helper), which the list owns. Copies of a list share what it owns.
class HirParameterList {
public:
  HirParameterList() = default;
  // A braced list written at the call: it lives as long as the full expression the list is an argument of.
  HirParameterList(std::initializer_list<Expr> list) {
    views_.reserve(list.size());
    for (const Expr &param : list) {
      views_.push_back(HirExprView(param));
    }
  }
  // The parameters of an expression list that outlives this list.
  HirParameterList(const std::vector<Expr> &list) {
    views_.reserve(list.size());
    for (const Expr &param : list) {
      views_.push_back(HirExprView(param));
    }
  }

  void clear() {
    views_.clear();
    owned_.reset();
  }
  void reserve(size_t count) {
    views_.reserve(count);
  }
  void push_back(const HirExprView &view) {
    views_.push_back(view);
  }
  // Takes a parameter the lowerer built.
  void pushBuilt(Expr built) {
    if (owned_ == nullptr) {
      owned_ = std::make_shared<HirExprOverlay>();
    }
    views_.push_back(owned_->adopt(std::move(built)));
  }
  // Takes the parameters of a definition.
  void assign(const HirExprViewRange &range) {
    clear();
    views_.reserve(range.size());
    for (const HirExprView param : range) {
      views_.push_back(param);
    }
  }
  size_t size() const noexcept {
    return views_.size();
  }
  bool empty() const noexcept {
    return views_.empty();
  }
  const HirExprView &operator[](size_t index) const {
    return views_[index];
  }
  // The parameters as a range, for the functions that walk one.
  operator HirExprViewRange() const {
    return HirExprViewRange::ofViews(views_.data(), views_.size());
  }
  std::vector<HirExprView>::const_iterator begin() const {
    return views_.begin();
  }
  std::vector<HirExprView>::const_iterator end() const {
    return views_.end();
  }

private:
  std::vector<HirExprView> views_;
  std::shared_ptr<HirExprOverlay> owned_;
};

// A call that a chain of rewrites may replace: it reads as the original until a rewrite fires, so a call no rewrite
// matches is never copied out of the HIR. A replacement is the lowerer's own, built expression.
class HirRewriteChain {
public:
  explicit HirRewriteChain(const HirExprView &original) : view_(original) {
  }
  HirRewriteChain(const HirRewriteChain &) = delete;
  HirRewriteChain &operator=(const HirRewriteChain &) = delete;

  const HirExprView &view() const noexcept {
    return view_;
  }
  void replace(Expr rewritten) {
    built_ = std::make_unique<Expr>(std::move(rewritten));
    view_ = HirExprView(*built_);
  }

private:
  HirExprView view_;
  std::unique_ptr<Expr> built_;
};

} // namespace primec::ir_lowerer
