#include "core/IrLowererHirExprView.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <dlfcn.h>
#include <mutex>
#include <unordered_map>

#include "core/IrLowererHirAstFacts.h"
#include "primec/support/BenchmarkSink.h"

namespace primec::ir_lowerer {

namespace {

std::atomic<uint64_t> AstExprViews{0};
std::atomic<uint64_t> HirExprViews{0};
std::atomic<uint64_t> AstDefinitionViews{0};
std::atomic<uint64_t> BuiltExprViews{0};

bool recordsViewSites() {
  static const bool enabled = std::getenv("PRIMEC_HIR_VIEW_SITES") != nullptr;
  return enabled;
}
std::mutex &viewSiteMutex() {
  static std::mutex mutex;
  return mutex;
}
std::unordered_map<const void *, uint64_t> &viewSites() {
  static std::unordered_map<const void *, uint64_t> sites;
  return sites;
}

} // namespace

HirViewReadCounts hirViewReadCounts() {
  return {AstExprViews.load(std::memory_order_relaxed),
          HirExprViews.load(std::memory_order_relaxed),
          AstDefinitionViews.load(std::memory_order_relaxed),
          BuiltExprViews.load(std::memory_order_relaxed)};
}

void resetHirViewReadCounts() {
  AstExprViews.store(0, std::memory_order_relaxed);
  HirExprViews.store(0, std::memory_order_relaxed);
  AstDefinitionViews.store(0, std::memory_order_relaxed);
  BuiltExprViews.store(0, std::memory_order_relaxed);
}

std::vector<std::string> hirAstViewSites(size_t limit) {
  std::vector<std::pair<uint64_t, std::string>> rows;
  {
    std::lock_guard<std::mutex> lock(viewSiteMutex());
    for (const auto &[address, count] : viewSites()) {
      Dl_info info{};
      const bool known = dladdr(address, &info) != 0 && info.dli_sname != nullptr;
      rows.emplace_back(count, known ? info.dli_sname : "?");
    }
  }
  std::sort(
      rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  std::vector<std::string> lines;
  for (size_t i = 0; i < rows.size() && i < limit; ++i) {
    lines.push_back(rows[i].second + " " + std::to_string(rows[i].first));
  }
  return lines;
}

void countAstDefinitionView() noexcept {
  AstDefinitionViews.fetch_add(1, std::memory_order_relaxed);
}

namespace {

Expr::Kind kindOf(HirAstNodeKind kind) {
  switch (kind) {
  case HirAstNodeKind::Literal:
    return Expr::Kind::Literal;
  case HirAstNodeKind::BoolLiteral:
    return Expr::Kind::BoolLiteral;
  case HirAstNodeKind::FloatLiteral:
    return Expr::Kind::FloatLiteral;
  case HirAstNodeKind::StringLiteral:
    return Expr::Kind::StringLiteral;
  case HirAstNodeKind::Name:
    return Expr::Kind::Name;
  case HirAstNodeKind::Call:
    return Expr::Kind::Call;
  }
  return Expr::Kind::Call;
}

const std::string &emptyText() {
  static const std::string Empty;
  return Empty;
}

} // namespace

const std::string &HirExprStrings::operator[](size_t index) const {
  return built != nullptr ? (*built)[index] : hirAstTextRef((*symbols)[index]);
}

HirExprView HirExprOverlay::adopt(Expr built) {
  nodes_.push_back(std::move(built));
  return HirExprView(nodes_.back());
}

void HirExprView::takeFlags(const Expr &expr) noexcept {
  kind_ = expr.kind();
  literalValue_ = expr.literalValue();
  semanticNodeId = expr.semanticNodeId;
  rewrittenFromNodeId = expr.rewrittenFromNodeId;
  sourceLine = expr.sourceLine;
  sourceColumn = expr.sourceColumn;
  intWidth = expr.intWidth;
  floatWidth = expr.floatWidth;
  isUnsigned = expr.isUnsigned;
  boolValue = expr.boolValue;
  sourceIsMethodCall = expr.sourceIsMethodCall;
  hasBodyArguments = expr.hasBodyArguments;
  isBinding = expr.isBinding;
  isBraceConstructor = expr.isBraceConstructor;
  isMethodCall = expr.isMethodCall;
  isFieldAccess = expr.isFieldAccess;
  isLambda = expr.isLambda;
  isSpread = expr.isSpread;
}

void HirExprView::takeFlags(const HirAstNode &node, uint64_t id) noexcept {
  kind_ = kindOf(node.kind);
  literalValue_ = node.kind == HirAstNodeKind::Literal ? node.literalValue : 0;
  semanticNodeId = id;
  sourceLine = node.sourceLine;
  sourceColumn = node.sourceColumn;
  intWidth = node.intWidth;
  floatWidth = node.floatWidth;
  isUnsigned = node.isUnsigned;
  boolValue = node.kind == HirAstNodeKind::BoolLiteral && node.literalValue != 0;
  hasBodyArguments = node.hasBodyArguments;
  isBinding = node.isBinding;
  isBraceConstructor = node.isBraceConstructor;
  isMethodCall = node.isMethodCall;
  sourceIsMethodCall = node.sourceIsMethodCall;
  isFieldAccess = node.isFieldAccess;
  isLambda = node.isLambda;
  isSpread = node.isSpread;
}

HirExprView::HirExprView(const Expr &expr) : built_(&expr) {
  if (expr.semanticNodeId == 0) {
    BuiltExprViews.fetch_add(1, std::memory_order_relaxed);
  } else {
    AstExprViews.fetch_add(1, std::memory_order_relaxed);
    if (recordsViewSites()) {
      std::lock_guard<std::mutex> lock(viewSiteMutex());
      ++viewSites()[__builtin_return_address(0)];
    }
  }
  takeFlags(expr);
}

HirExprView HirExprView::of(const Expr &expr) {
  if (expr.semanticNodeId != 0) {
    if (const HirAstNode *node = hirAstNode(expr.semanticNodeId)) {
      HirExprView view;
      view.node_ = node;
      HirExprViews.fetch_add(1, std::memory_order_relaxed);
      view.takeFlags(*node, expr.semanticNodeId);
      return view;
    }
  }
  return HirExprView(expr);
}

HirExprView HirExprView::ofBuiltChild(const Expr &expr) {
  HirExprView view = of(expr);
  static const bool checks = std::getenv("PRIMEC_HIR_CHECK_BUILT") != nullptr;
  if (checks && view.fromHir()) {
    const bool sameLiteral =
        !(expr.kind() == Expr::Kind::Literal || expr.kind() == Expr::Kind::BoolLiteral) ||
        view.literalValue() == expr.literalValue();
    if (view.kind() != expr.kind() || view.name() != expr.name() ||
        view.namespacePrefix() != expr.namespacePrefix() || view.argCount() != expr.args().size() ||
        view.bodyArgumentCount() != expr.bodyArguments().size() ||
        view.isBinding != expr.isBinding || !sameLiteral) {
      primec::support::emitBenchmarkLine(
          "hir_check_built mismatch node=" + std::to_string(expr.semanticNodeId) +
          " built=" + expr.name() + " hir=" + view.name());
      std::abort();
    }
  }
  return view;
}

Expr HirExprView::toExpr() const {
  if (node_ == nullptr) {
    return *built_;
  }
  Expr out;
  out.setKind(kind_);
  switch (kind_) {
  case Expr::Kind::Literal:
    out.setLiteralValue(literalValue_);
    break;
  case Expr::Kind::FloatLiteral:
    out.setFloatValue(floatValue());
    break;
  case Expr::Kind::StringLiteral:
    out.setStringValue(stringValue());
    break;
  default:
    break;
  }
  out.boolValue = boolValue;
  // A literal keeps no name: setting one would turn it into a name.
  if (kind_ == Expr::Kind::Name || kind_ == Expr::Kind::Call) {
    out.setName(name());
    out.setNamespacePrefix(namespacePrefix());
    out.setResolvedCallPath(resolvedCallPath());
    out.setSourceName(sourceName());
  }
  out.semanticNodeId = semanticNodeId;
  out.sourceLine = sourceLine;
  out.sourceColumn = sourceColumn;
  out.intWidth = intWidth;
  out.floatWidth = floatWidth;
  out.isUnsigned = isUnsigned;
  out.sourceIsMethodCall = sourceIsMethodCall;
  out.hasBodyArguments = hasBodyArguments;
  out.isBinding = isBinding;
  out.isBraceConstructor = isBraceConstructor;
  out.isMethodCall = isMethodCall;
  out.isFieldAccess = isFieldAccess;
  out.isLambda = isLambda;
  out.isSpread = isSpread;
  for (size_t i = 0; i < argCount(); ++i) {
    out.mutableArgs().push_back(arg(i).toExpr());
    out.mutableArgNames().push_back(argName(i));
  }
  for (size_t i = 0; i < bodyArgumentCount(); ++i) {
    out.mutableBodyArguments().push_back(bodyArgument(i).toExpr());
  }
  for (size_t i = 0; i < templateArgCount(); ++i) {
    out.mutableTemplateArgs().push_back(templateArg(i));
  }
  for (size_t i = 0; i < transformCount(); ++i) {
    const HirExprTransformView seen = transform(i);
    Transform transform;
    transform.name = seen.name;
    for (const std::string &text : seen.templateArgs) {
      transform.templateArgs.push_back(text);
    }
    for (const std::string &text : seen.arguments) {
      transform.arguments.push_back(text);
    }
    out.mutableTransforms().push_back(std::move(transform));
  }
  return out;
}

const std::string &HirExprView::name() const {
  return node_ != nullptr ? hirAstTextRef(node_->nameId) : built_->name();
}

const std::string &HirExprView::namespacePrefix() const {
  return node_ != nullptr ? hirAstTextRef(node_->namespacePrefixId) : built_->namespacePrefix();
}

const std::string &HirExprView::resolvedCallPath() const {
  return node_ != nullptr ? hirAstTextRef(node_->resolvedCallPathId) : built_->resolvedCallPath();
}

const std::string &HirExprView::sourceName() const {
  return node_ != nullptr ? hirAstTextRef(node_->sourceNameId) : built_->sourceName();
}

const std::string &HirExprView::floatValue() const {
  if (node_ != nullptr) {
    return node_->kind == HirAstNodeKind::FloatLiteral ? hirAstTextRef(node_->literalTextId)
                                                       : emptyText();
  }
  return built_->floatValue();
}

const std::string &HirExprView::stringValue() const {
  if (node_ != nullptr) {
    return node_->kind == HirAstNodeKind::StringLiteral ? hirAstTextRef(node_->literalTextId)
                                                        : emptyText();
  }
  return built_->stringValue();
}

const char *HirExprView::integerTypeName() const {
  if (isUnsigned) {
    switch (intWidth) {
    case 8:
      return "u8";
    case 16:
      return "u16";
    case 32:
      return "u32";
    default:
      return "u64";
    }
  }
  switch (intWidth) {
  case 8:
    return "i8";
  case 16:
    return "i16";
  case 64:
    return "i64";
  default:
    return "i32";
  }
}

size_t HirExprView::childCount(HirExprChildren which) const noexcept {
  if (node_ != nullptr) {
    return which == HirExprChildren::Args ? node_->argNodeIds.size() : node_->bodyArgumentNodeIds.size();
  }
  return which == HirExprChildren::Args ? built_->args().size() : built_->bodyArguments().size();
}

HirExprView HirExprView::child(HirExprChildren which, size_t index) const {
  if (node_ != nullptr) {
    const uint64_t id = which == HirExprChildren::Args ? node_->argNodeIds[index] : node_->bodyArgumentNodeIds[index];
    HirExprView view;
    view.node_ = hirAstNode(id);
    HirExprViews.fetch_add(1, std::memory_order_relaxed);
    assert(view.node_ != nullptr);
    view.takeFlags(*view.node_, id);
    return view;
  }
  // A child that still carries its semantic node id reads from that node: a copy of a call keeps the ids of its
  // children, so reading them does not count as a read of the syntax tree.
  return HirExprView::of(which == HirExprChildren::Args ? built_->args()[index]
                                                        : built_->bodyArguments()[index]);
}

size_t HirExprView::argCount() const noexcept {
  return childCount(HirExprChildren::Args);
}
HirExprView HirExprView::arg(size_t index) const {
  return child(HirExprChildren::Args, index);
}
size_t HirExprView::bodyArgumentCount() const noexcept {
  return childCount(HirExprChildren::BodyArguments);
}
HirExprView HirExprView::bodyArgument(size_t index) const {
  return child(HirExprChildren::BodyArguments, index);
}
HirExprViewRange HirExprView::args() const {
  if (node_ == nullptr) {
    return HirExprViewRange::ofBuiltChildren(built_->args());
  }
  return HirExprViewRange(*this, HirExprChildren::Args, argCount());
}
HirExprViewRange HirExprView::bodyArguments() const {
  if (node_ == nullptr) {
    return HirExprViewRange::ofBuiltChildren(built_->bodyArguments());
  }
  return HirExprViewRange(*this, HirExprChildren::BodyArguments, bodyArgumentCount());
}

std::optional<std::string> HirExprView::argName(size_t index) const {
  if (node_ != nullptr) {
    if (index >= node_->argNameIds.size() || node_->argNameIds[index] == InvalidSymbolId) {
      return std::nullopt;
    }
    return hirAstTextRef(node_->argNameIds[index]);
  }
  const auto &names = built_->argNames();
  if (index >= names.size()) {
    return std::nullopt;
  }
  return names[index];
}

size_t HirExprView::argNameCount() const noexcept {
  return node_ != nullptr ? node_->argNameIds.size() : built_->argNames().size();
}

size_t HirExprView::templateArgCount() const noexcept {
  return node_ != nullptr ? node_->templateArgIds.size() : built_->templateArgs().size();
}

const std::string &HirExprView::templateArg(size_t index) const {
  return node_ != nullptr ? hirAstTextRef(node_->templateArgIds[index])
                          : built_->templateArgs()[index];
}

HirExprStrings HirExprView::templateArgs() const noexcept {
  if (node_ != nullptr) {
    return HirExprStrings{nullptr, &node_->templateArgIds};
  }
  return HirExprStrings{&built_->templateArgs(), nullptr};
}

HirExprTransforms HirExprView::transforms() const noexcept {
  return HirExprTransforms(*this);
}

HirExprLabels HirExprView::argNames() const noexcept {
  return HirExprLabels(*this);
}

size_t HirExprTransforms::size() const noexcept {
  return list_ != nullptr ? list_->size() : owner_->transformCount();
}

std::vector<Expr> HirExprViewRange::toVector() const {
  std::vector<Expr> out;
  out.reserve(size());
  for (const HirExprView expr : *this) {
    out.push_back(expr.toExpr());
  }
  return out;
}

bool HirExprTransforms::anyNamed(const std::string &name) const {
  for (const HirExprTransformView transform : *this) {
    if (transform.name == name) {
      return true;
    }
  }
  return false;
}

std::vector<Transform> HirExprTransforms::toVector() const {
  std::vector<Transform> out;
  out.reserve(size());
  for (const HirExprTransformView seen : *this) {
    out.push_back(seen.toTransform());
  }
  return out;
}

HirExprTransformView HirExprTransforms::operator[](size_t index) const {
  if (list_ != nullptr) {
    const Transform &transform = (*list_)[index];
    return HirExprTransformView{transform.name,
                                HirExprStrings{&transform.templateArgs, nullptr},
                                HirExprStrings{&transform.arguments, nullptr}};
  }
  return owner_->transform(index);
}

size_t HirExprLabels::size() const noexcept {
  return list_ != nullptr ? list_->size() : owner_->argNameCount();
}

std::optional<std::string> HirExprLabels::operator[](size_t index) const {
  if (list_ != nullptr) {
    return (*list_)[index];
  }
  return owner_->argName(index);
}

size_t HirExprView::transformCount() const noexcept {
  return node_ != nullptr ? node_->transforms.size() : built_->transforms().size();
}

HirExprTransformView HirExprView::transform(size_t index) const {
  if (node_ != nullptr) {
    const HirAstTransform &fact = node_->transforms[index];
    return HirExprTransformView{hirAstTextRef(fact.nameId),
                                HirExprStrings{nullptr, &fact.templateArgIds},
                                HirExprStrings{nullptr, &fact.argumentIds}};
  }
  const Transform &transform = built_->transforms()[index];
  return HirExprTransformView{transform.name,
                              HirExprStrings{&transform.templateArgs, nullptr},
                              HirExprStrings{&transform.arguments, nullptr}};
}

} // namespace primec::ir_lowerer
