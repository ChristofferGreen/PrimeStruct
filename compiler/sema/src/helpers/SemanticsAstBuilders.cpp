#include "helpers/SemanticsAstBuilders.h"

#include "primec/support/TypeText.h"

#include <optional>
#include <utility>

namespace primec::semantics {
namespace {

// Splits `Base<A, B>` into the base name and its top-level template arguments; any other spelling is the name.
void splitTypeSpelling(const std::string &typeName, std::string &nameOut, std::vector<std::string> &templateArgsOut) {
  std::string typeBase;
  std::string typeArgText;
  if (splitTemplateTypeName(typeName, typeBase, typeArgText) && !typeBase.empty() && !typeArgText.empty()) {
    nameOut = typeBase;
    std::vector<std::string> typeArgs;
    if (splitTopLevelTemplateArgs(typeArgText, typeArgs)) {
      templateArgsOut = std::move(typeArgs);
    } else {
      templateArgsOut.push_back(typeArgText);
    }
  } else {
    nameOut = typeName;
  }
}

std::string escapeStringLiteral(const std::string &text) {
  std::string escaped;
  escaped.reserve(text.size() + 8);
  escaped.push_back('"');
  for (char c : text) {
    if (c == '"' || c == '\\') {
      escaped.push_back('\\');
    }
    escaped.push_back(c);
  }
  escaped += "\"utf8";
  return escaped;
}

void appendPublicTransform(std::vector<Transform> &transforms) {
  Transform visibilityTransform;
  visibilityTransform.name = "public";
  transforms.push_back(std::move(visibilityTransform));
}

} // namespace

void appendPublicVisibility(Definition &helper) {
  appendPublicTransform(helper.transforms);
}

void appendNoEffects(Definition &helper) {
  Transform effects;
  effects.name = "effects";
  helper.transforms.push_back(std::move(effects));
}

void appendPublicVisibility(Expr &binding) {
  appendPublicTransform(binding.mutableTransforms());
}

Expr makeTypeBinding(const std::string &bindingName,
                     const std::string &typeName,
                     const std::string &namespacePrefix,
                     bool isMutable) {
  Expr binding;
  binding.setKind(Expr::Kind::Call);
  binding.isBinding = true;
  binding.setName(bindingName);
  binding.setNamespacePrefix(namespacePrefix);
  Transform typeTransform;
  splitTypeSpelling(typeName, typeTransform.name, typeTransform.templateArgs);
  binding.mutableTransforms().push_back(std::move(typeTransform));
  if (isMutable) {
    Transform mutTransform;
    mutTransform.name = "mut";
    binding.mutableTransforms().push_back(std::move(mutTransform));
  }
  return binding;
}

Expr makeNameExpr(const std::string &name) {
  Expr expr;
  expr.setKind(Expr::Kind::Name);
  expr.setName(name);
  return expr;
}

Expr makeBoolLiteralExpr(bool value) {
  Expr expr;
  expr.setKind(Expr::Kind::BoolLiteral);
  expr.boolValue = value;
  return expr;
}

Expr makeI32LiteralExpr(uint64_t value) {
  Expr expr;
  expr.setKind(Expr::Kind::Literal);
  expr.setLiteralValue(value);
  expr.intWidth = 32;
  expr.isUnsigned = false;
  return expr;
}

Expr makeU64LiteralExpr(uint64_t value) {
  Expr expr;
  expr.setKind(Expr::Kind::Literal);
  expr.setLiteralValue(value);
  expr.intWidth = 64;
  expr.isUnsigned = true;
  return expr;
}

Expr makeStringLiteralExpr(const std::string &value) {
  Expr expr;
  expr.setKind(Expr::Kind::StringLiteral);
  expr.setStringValue(escapeStringLiteral(value));
  return expr;
}

Expr makeReturnStatementExpr(Expr valueExpr) {
  Expr returnCall;
  returnCall.setKind(Expr::Kind::Call);
  returnCall.setName("return");
  returnCall.mutableArgs().push_back(std::move(valueExpr));
  returnCall.mutableArgNames().push_back(std::nullopt);
  return returnCall;
}

Expr makeBinaryCallExpr(const std::string &name, Expr left, Expr right) {
  Expr call;
  call.setKind(Expr::Kind::Call);
  call.setName(name);
  call.mutableArgs().push_back(std::move(left));
  call.mutableArgNames().push_back(std::nullopt);
  call.mutableArgs().push_back(std::move(right));
  call.mutableArgNames().push_back(std::nullopt);
  return call;
}

Expr makeBraceConstructorCall(const std::string &typeName) {
  Expr call;
  call.setKind(Expr::Kind::Call);
  call.isBraceConstructor = true;
  splitTypeSpelling(typeName, call.mutableName(), call.mutableTemplateArgs());
  return call;
}

Expr makeFieldAccessExpr(const std::string &receiverName, const std::string &fieldName) {
  Expr fieldAccess;
  fieldAccess.setKind(Expr::Kind::Call);
  fieldAccess.isFieldAccess = true;
  fieldAccess.setName(fieldName);
  fieldAccess.mutableArgs().push_back(makeNameExpr(receiverName));
  fieldAccess.mutableArgNames().push_back(std::nullopt);
  return fieldAccess;
}

Expr makeFieldComparisonExpr(const std::string &comparisonName,
                             const std::string &leftReceiverName,
                             const std::string &rightReceiverName,
                             const std::string &fieldName) {
  return makeBinaryCallExpr(comparisonName,
                            makeFieldAccessExpr(leftReceiverName, fieldName),
                            makeFieldAccessExpr(rightReceiverName, fieldName));
}

Expr makeEnvelopeExpr(const std::string &name, std::vector<Expr> bodyArguments) {
  Expr envelope;
  envelope.setKind(Expr::Kind::Call);
  envelope.setName(name);
  envelope.hasBodyArguments = true;
  envelope.mutableBodyArguments() = std::move(bodyArguments);
  return envelope;
}

Expr makeIfStatementExpr(Expr conditionExpr, Expr thenEnvelopeExpr, Expr elseEnvelopeExpr) {
  Expr ifCall;
  ifCall.setKind(Expr::Kind::Call);
  ifCall.setName("if");
  ifCall.mutableArgs().push_back(std::move(conditionExpr));
  ifCall.mutableArgNames().push_back(std::nullopt);
  ifCall.mutableArgs().push_back(std::move(thenEnvelopeExpr));
  ifCall.mutableArgNames().push_back(std::nullopt);
  ifCall.mutableArgs().push_back(std::move(elseEnvelopeExpr));
  ifCall.mutableArgNames().push_back(std::nullopt);
  return ifCall;
}

Expr makeOkResultExpr() {
  Expr okResultCall;
  okResultCall.setKind(Expr::Kind::Call);
  okResultCall.isMethodCall = true;
  okResultCall.setName("ok");
  okResultCall.mutableArgs().push_back(makeNameExpr("Result"));
  okResultCall.mutableArgNames().push_back(std::nullopt);
  return okResultCall;
}

} // namespace primec::semantics
