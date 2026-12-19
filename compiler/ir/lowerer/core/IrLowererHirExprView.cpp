#include "core/IrLowererHirExprView.h"

#include "core/IrLowererHirAstFacts.h"

namespace primec::ir_lowerer {

namespace {

HirAstNodeKind kindOf(Expr::Kind kind) {
  switch (kind) {
  case Expr::Kind::Literal:
    return HirAstNodeKind::Literal;
  case Expr::Kind::BoolLiteral:
    return HirAstNodeKind::BoolLiteral;
  case Expr::Kind::FloatLiteral:
    return HirAstNodeKind::FloatLiteral;
  case Expr::Kind::StringLiteral:
    return HirAstNodeKind::StringLiteral;
  case Expr::Kind::Name:
    return HirAstNodeKind::Name;
  case Expr::Kind::Call:
    return HirAstNodeKind::Call;
  }
  return HirAstNodeKind::Call;
}

} // namespace

HirExprView HirExprOverlay::adopt(Expr built) {
  nodes_.push_back(std::move(built));
  HirExprView view;
  view.built_ = &nodes_.back();
  return view;
}

HirExprView HirExprView::of(const Expr &expr) {
  HirExprView view;
  if (expr.semanticNodeId != 0) {
    if (const HirAstNode *node = hirAstNode(expr.semanticNodeId)) {
      view.node_ = node;
      view.nodeId_ = expr.semanticNodeId;
      return view;
    }
  }
  view.built_ = &expr;
  return view;
}

HirAstNodeKind HirExprView::kind() const noexcept {
  return node_ != nullptr ? node_->kind : kindOf(built_->kind());
}

std::string_view HirExprView::name() const {
  return node_ != nullptr ? hirAstText(node_->nameId) : std::string_view(built_->name());
}

std::string_view HirExprView::namespacePrefix() const {
  return node_ != nullptr ? hirAstText(node_->namespacePrefixId) : std::string_view(built_->namespacePrefix());
}

std::string_view HirExprView::resolvedCallPath() const {
  return node_ != nullptr ? hirAstText(node_->resolvedCallPathId) : std::string_view(built_->resolvedCallPath());
}

std::string_view HirExprView::sourceName() const {
  return node_ != nullptr ? hirAstText(node_->sourceNameId) : std::string_view(built_->sourceName());
}

uint64_t HirExprView::literalValue() const noexcept {
  if (node_ != nullptr) {
    return node_->kind == HirAstNodeKind::Literal ? node_->literalValue : 0;
  }
  return built_->literalValue();
}

bool HirExprView::boolValue() const noexcept {
  if (node_ != nullptr) {
    return node_->kind == HirAstNodeKind::BoolLiteral && node_->literalValue != 0;
  }
  return built_->boolValue;
}

std::string_view HirExprView::floatValue() const {
  if (node_ != nullptr) {
    return node_->kind == HirAstNodeKind::FloatLiteral ? hirAstText(node_->literalTextId) : std::string_view{};
  }
  return built_->floatValue();
}

std::string_view HirExprView::stringValue() const {
  if (node_ != nullptr) {
    return node_->kind == HirAstNodeKind::StringLiteral ? hirAstText(node_->literalTextId) : std::string_view{};
  }
  return built_->stringValue();
}

int HirExprView::intWidth() const noexcept {
  return node_ != nullptr ? node_->intWidth : built_->intWidth;
}

int HirExprView::floatWidth() const noexcept {
  return node_ != nullptr ? node_->floatWidth : built_->floatWidth;
}

bool HirExprView::isUnsigned() const noexcept {
  return node_ != nullptr ? node_->isUnsigned : built_->isUnsigned;
}

const char *HirExprView::integerTypeName() const {
  if (isUnsigned()) {
    switch (intWidth()) {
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
  switch (intWidth()) {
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

bool HirExprView::isBinding() const noexcept {
  return node_ != nullptr ? node_->isBinding : built_->isBinding;
}
bool HirExprView::isBraceConstructor() const noexcept {
  return node_ != nullptr ? node_->isBraceConstructor : built_->isBraceConstructor;
}
bool HirExprView::isMethodCall() const noexcept {
  return node_ != nullptr ? node_->isMethodCall : built_->isMethodCall;
}
bool HirExprView::isFieldAccess() const noexcept {
  return node_ != nullptr ? node_->isFieldAccess : built_->isFieldAccess;
}
bool HirExprView::isLambda() const noexcept {
  return node_ != nullptr ? node_->isLambda : built_->isLambda;
}
bool HirExprView::isSpread() const noexcept {
  return node_ != nullptr ? node_->isSpread : built_->isSpread;
}
bool HirExprView::hasBodyArguments() const noexcept {
  return node_ != nullptr ? node_->hasBodyArguments : built_->hasBodyArguments;
}

uint64_t HirExprView::semanticNodeId() const noexcept {
  return node_ != nullptr ? nodeId_ : built_->semanticNodeId;
}
uint64_t HirExprView::hirNodeId() const noexcept {
  return node_ != nullptr ? nodeId_ : built_->hirNodeId();
}
int HirExprView::sourceLine() const noexcept {
  return node_ != nullptr ? node_->sourceLine : built_->sourceLine;
}
int HirExprView::sourceColumn() const noexcept {
  return node_ != nullptr ? node_->sourceColumn : built_->sourceColumn;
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
    view.nodeId_ = id;
    return view;
  }
  return of(which == HirExprChildren::Args ? built_->args()[index] : built_->bodyArguments()[index]);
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
  return HirExprViewRange(*this, HirExprChildren::Args, argCount());
}
HirExprViewRange HirExprView::bodyArguments() const {
  return HirExprViewRange(*this, HirExprChildren::BodyArguments, bodyArgumentCount());
}

std::optional<std::string_view> HirExprView::argName(size_t index) const {
  if (node_ != nullptr) {
    if (index >= node_->argNameIds.size() || node_->argNameIds[index] == InvalidSymbolId) {
      return std::nullopt;
    }
    return hirAstText(node_->argNameIds[index]);
  }
  const auto &names = built_->argNames();
  if (index >= names.size() || !names[index].has_value()) {
    return std::nullopt;
  }
  return std::string_view(*names[index]);
}

size_t HirExprView::templateArgCount() const noexcept {
  return node_ != nullptr ? node_->templateArgIds.size() : built_->templateArgs().size();
}

std::string_view HirExprView::templateArg(size_t index) const {
  return node_ != nullptr ? hirAstText(node_->templateArgIds[index]) : std::string_view(built_->templateArgs()[index]);
}

size_t HirExprView::transformCount() const noexcept {
  return node_ != nullptr ? node_->transforms.size() : built_->transforms().size();
}

HirExprTransformView HirExprView::transform(size_t index) const {
  HirExprTransformView out;
  if (node_ != nullptr) {
    const HirAstTransform &fact = node_->transforms[index];
    out.name = hirAstText(fact.nameId);
    for (const SymbolId id : fact.templateArgIds) {
      out.templateArgs.push_back(hirAstText(id));
    }
    for (const SymbolId id : fact.argumentIds) {
      out.arguments.push_back(hirAstText(id));
    }
    return out;
  }
  const Transform &transform = built_->transforms()[index];
  out.name = transform.name;
  for (const std::string &arg : transform.templateArgs) {
    out.templateArgs.push_back(arg);
  }
  for (const std::string &arg : transform.arguments) {
    out.arguments.push_back(arg);
  }
  return out;
}

} // namespace primec::ir_lowerer
