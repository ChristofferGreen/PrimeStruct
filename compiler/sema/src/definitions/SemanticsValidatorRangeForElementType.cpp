#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/TypeCheckerInference.h"

#include "rewrites/SemanticsRangeForLoops.h"

namespace primec::semantics {

// The element type check of a range `for` (docs/spec/host-and-core-library.md, Range `for`): the rewritten
// index loop carries the declared element type, and it must be the type of `items[index]`.

namespace {

bool isScalarElementKind(ReturnKind kind) {
  switch (kind) {
  case ReturnKind::Int:
  case ReturnKind::Int64:
  case ReturnKind::UInt64:
  case ReturnKind::UInt8:
  case ReturnKind::Int8:
  case ReturnKind::Int16:
  case ReturnKind::UInt16:
  case ReturnKind::UInt32:
  case ReturnKind::Float32:
  case ReturnKind::Float64:
  case ReturnKind::Bool:
  case ReturnKind::String:
    return true;
  default:
    return false;
  }
}

const Transform *findRangeForElementFact(const Expr &loop) {
  for (const Transform &transform : loop.transforms()) {
    if (transform.name == RangeForElementTransformName && transform.templateArgs.size() == 1 &&
        transform.arguments.size() == 2) {
      return &transform;
    }
  }
  return nullptr;
}

// `items[index]` rebuilt from the loop condition `less_than(index, items.count())`.
bool buildElementRead(const Expr &loop, Expr &readOut) {
  if (loop.args().size() != 4) {
    return false;
  }
  const Expr &condition = loop.args()[1];
  if (condition.kind() != Expr::Kind::Call || condition.args().size() != 2 ||
      condition.args()[0].kind() != Expr::Kind::Name) {
    return false;
  }
  const Expr &count = condition.args()[1];
  if (count.kind() != Expr::Kind::Call || count.args().size() != 1) {
    return false;
  }
  readOut = Expr(Expr::Kind::Call);
  readOut.setName("at");
  readOut.setNamespacePrefix(loop.namespacePrefix());
  readOut.sourceLine = loop.sourceLine;
  readOut.sourceColumn = loop.sourceColumn;
  readOut.mutableArgs() = {count.args()[0], condition.args()[0]};
  readOut.mutableArgNames().resize(2);
  return true;
}

} // namespace

bool TypeCheckerStatements::validateRangeForElementType(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &loop) {
  const Transform *fact = findRangeForElementFact(loop);
  if (fact == nullptr) {
    return true;
  }
  Expr read;
  if (!buildElementRead(loop, read)) {
    return true;
  }
  // A struct with an `opAt` member (the bytes of a `String`) is indexed through it; template monomorphization has
  // already turned the body's reads into that call.
  const std::string structPath = inference_.inferStructReturnPath(read.args()[0], params, locals);
  if (!structPath.empty() && state_.defMap.count(structPath + "/opAt") > 0) {
    read.setName("opAt");
    read.isMethodCall = true;
  }
  const std::string &declared = fact->templateArgs.front();
  const ReturnKind declaredKind = returnKindForTypeName(normalizeBindingTypeName(declared));
  const ReturnKind elementKind = inference_.inferExprReturnKind(read, params, locals);
  std::string elementType;
  if (isScalarElementKind(elementKind)) {
    if (elementKind == declaredKind) {
      return true;
    }
    elementType = typeNameForReturnKind(elementKind);
  } else {
    BindingInfo element;
    if (!inference_.inferBindingTypeFromInitializer(read, params, locals, element) ||
        element.typeName.empty()) {
      return true;
    }
    elementType = element.typeName;
    if (!element.typeTemplateArg.empty()) {
      elementType += "<" + element.typeTemplateArg + ">";
    }
    if (!isScalarElementKind(declaredKind) &&
        inference_.errorTypesMatch(declared, elementType, loop.namespacePrefix())) {
      return true;
    }
    if (isScalarElementKind(declaredKind) &&
        returnKindForTypeName(normalizeBindingTypeName(element.typeName)) == declaredKind) {
      return true;
    }
  }
  return diagnostics_.failExprDiagnostic(loop,
                                         "range for element `" + fact->arguments[0] +
                                             "` has type " + declared + ", but the elements of " +
                                             (fact->arguments[1] == "the collection"
                                                  ? fact->arguments[1]
                                                  : "`" + fact->arguments[1] + "`") +
                                             " are " + elementType);
}

} // namespace primec::semantics
