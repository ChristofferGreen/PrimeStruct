#include "inference/IrLowererHirValueKind.h"

#include <string>

#include "inference/IrLowererSetupTypeHelpers.h"

namespace primec::ir_lowerer {

namespace {

using ValueKind = LocalInfo::ValueKind;

// The facts of an expression the rules read: its module, type text and payload.
struct ExprView {
  const HirModule &module;
  const HirExpr &expr;
  std::string_view typeText;
};

std::string_view typeBase(std::string_view text) {
  const size_t open = text.find('<');
  return open == std::string_view::npos ? text : text.substr(0, open);
}

std::string_view typeArgument(std::string_view text) {
  const size_t open = text.find('<');
  const size_t close = text.rfind('>');
  if (open == std::string_view::npos || close == std::string_view::npos || close <= open) {
    return {};
  }
  return text.substr(open + 1, close - open - 1);
}

bool isPointerType(std::string_view text) { return typeBase(text) == "Pointer"; }
bool isReferenceType(std::string_view text) { return typeBase(text) == "Reference"; }

bool isCollectionType(std::string_view text) {
  std::string_view base = typeBase(text);
  const size_t slash = base.rfind('/');
  if (slash != std::string_view::npos) {
    base = base.substr(slash + 1);
  }
  return base == "vector" || base == "array" || base == "map" || base == "Map" || base == "soa";
}

// A `Reference<vector<T>>`, `Reference<soa<T>>`, ...: a borrow of a collection.
bool isCollectionOrBorrowOfCollection(std::string_view text) {
  return isCollectionType(text) || (isReferenceType(text) && isCollectionType(typeArgument(text)));
}

// The number of arguments of the outer angle brackets of `text`, counting commas at depth one.
size_t templateArgCount(std::string_view text) {
  const size_t open = text.find('<');
  if (open == std::string_view::npos) {
    return 0;
  }
  size_t depth = 0;
  size_t count = 1;
  for (size_t i = open; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '<') {
      ++depth;
    } else if (c == '>') {
      if (--depth == 0) {
        break;
      }
    } else if (c == ',' && depth == 1) {
      ++count;
    }
  }
  return count;
}

std::string_view builtinLeaf(const ExprView &view) {
  const auto *builtin = std::get_if<HirBuiltinCallExpr>(&view.expr.payload);
  if (builtin == nullptr) {
    return {};
  }
  const std::string_view name = view.module.symbols.resolve(builtin->builtinNameId);
  const size_t slash = name.rfind('/');
  return slash == std::string_view::npos ? name : name.substr(slash + 1);
}

bool isMethodCallPayload(const ExprView &view) {
  if (const auto *builtin = std::get_if<HirBuiltinCallExpr>(&view.expr.payload)) {
    return builtin->isMethodCall;
  }
  if (const auto *call = std::get_if<HirCallExpr>(&view.expr.payload)) {
    return call->isMethodCall;
  }
  return false;
}

enum class StructShape { NotAStruct, PlainScalars, OwnsHandle };

bool hasLifecycleHelper(const HirModule &module, std::string_view structPath) {
  for (const char *helper : {"/Create", "/Destroy", "/Copy", "/Move"}) {
    if (module.lookupDef(std::string(structPath) + helper) != InvalidDefId) {
      return true;
    }
  }
  return false;
}

// A struct whose fields are all scalars and that has no lifecycle helper is plain data, a slot group; any other struct
// is passed as one handle slot.
StructShape structShapeOf(const ExprView &view) {
  const HirModule &module = view.module;
  if (view.typeText.empty() || view.typeText.front() != '/') {
    return StructShape::NotAStruct;
  }
  const HirStruct *structDef = module.findStruct(module.lookupDef(view.typeText));
  if (structDef == nullptr) {
    return StructShape::NotAStruct;
  }
  ValueKind fieldKind = ValueKind::Unknown;
  for (const HirStructField &field : structDef->fields) {
    if (field.isStatic) {
      continue;
    }
    const ValueKind kind = valueKindFromTypeName(std::string(module.types.canonicalText(field.typeId)));
    if (kind == ValueKind::Unknown || (fieldKind != ValueKind::Unknown && kind != fieldKind)) {
      return StructShape::OwnsHandle;
    }
    fieldKind = kind;
  }
  return hasLifecycleHelper(module, view.typeText) ? StructShape::OwnsHandle : StructShape::PlainScalars;
}

std::optional<HirValueKindAnswer> fileErrorWhyRule(const ExprView &view) {
  if (builtinLeaf(view) != "why" || isMethodCallPayload(view)) {
    return std::nullopt;
  }
  return HirValueKindAnswer{ValueKind::Unknown, HirValueKindRule::FileErrorWhy};
}

std::optional<HirValueKindAnswer> scalarTypeRule(const ExprView &view) {
  const ValueKind kind = valueKindFromTypeName(std::string(view.typeText));
  if (kind == ValueKind::Unknown) {
    return std::nullopt;
  }
  return HirValueKindAnswer{kind, HirValueKindRule::ScalarType};
}

std::optional<HirValueKindAnswer> resultRule(const ExprView &view) {
  if (typeBase(view.typeText) != "Result") {
    return std::nullopt;
  }
  if (templateArgCount(view.typeText) == 1) {
    return HirValueKindAnswer{ValueKind::Int32, HirValueKindRule::ResultStatus};
  }
  const bool fromDefinition = std::holds_alternative<HirCallExpr>(view.expr.payload);
  return HirValueKindAnswer{fromDefinition ? ValueKind::Int64 : ValueKind::Unknown, HirValueKindRule::ResultValue};
}

std::optional<HirValueKindAnswer> elementAccessRule(const ExprView &view) {
  const std::string_view leaf = builtinLeaf(view);
  if ((leaf != "at" && leaf != "at_unsafe") || (!isPointerType(view.typeText) && !isReferenceType(view.typeText))) {
    return std::nullopt;
  }
  const ValueKind element = valueKindFromTypeName(std::string(typeArgument(view.typeText)));
  return HirValueKindAnswer{element, HirValueKindRule::ElementAccess};
}

std::optional<HirValueKindAnswer> fieldRule(const ExprView &view) {
  if (!std::holds_alternative<HirFieldAccessExpr>(view.expr.payload)) {
    return std::nullopt;
  }
  if (isPointerType(view.typeText) || isReferenceType(view.typeText)) {
    return HirValueKindAnswer{ValueKind::Int64, HirValueKindRule::HandleField};
  }
  return HirValueKindAnswer{ValueKind::Unknown, HirValueKindRule::AggregateField};
}

std::optional<HirValueKindAnswer> builtinAggregateRule(const ExprView &view) {
  if (!std::holds_alternative<HirBuiltinCallExpr>(view.expr.payload)) {
    return std::nullopt;
  }
  return HirValueKindAnswer{ValueKind::Unknown, HirValueKindRule::BuiltinAggregate};
}

// `at`/`at_unsafe` of a vector, array or map whose element is a struct: the element is read as the struct is built or
// returned, one handle slot for a struct that owns a handle and a slot group with no kind for plain data.
std::optional<HirValueKindAnswer> structElementRule(const ExprView &view) {
  const std::string_view leaf = builtinLeaf(view);
  if (leaf != "at" && leaf != "at_unsafe") {
    return std::nullopt;
  }
  switch (structShapeOf(view)) {
  case StructShape::NotAStruct:
    return std::nullopt;
  case StructShape::PlainScalars:
    return HirValueKindAnswer{ValueKind::Unknown, HirValueKindRule::StructElement};
  case StructShape::OwnsHandle:
    return HirValueKindAnswer{ValueKind::Int64, HirValueKindRule::StructElement};
  }
  return std::nullopt;
}

std::optional<HirValueKindAnswer> collectionReturnRule(const ExprView &view) {
  if (!std::holds_alternative<HirCallExpr>(view.expr.payload) || !isCollectionOrBorrowOfCollection(view.typeText)) {
    return std::nullopt;
  }
  return HirValueKindAnswer{ValueKind::Unknown, HirValueKindRule::CollectionReturn};
}

bool isCallShaped(const HirExpr::Payload &payload) {
  return std::holds_alternative<HirCallExpr>(payload) ||
         std::holds_alternative<HirBuiltinCallExpr>(payload) ||
         std::holds_alternative<HirConstructExpr>(payload) ||
         std::holds_alternative<HirBlockExpr>(payload) ||
         std::holds_alternative<HirIfExpr>(payload);
}

bool isValueCarrier(const HirExpr::Payload &payload) {
  return std::holds_alternative<HirCallExpr>(payload) || std::holds_alternative<HirConstructExpr>(payload) ||
         std::holds_alternative<HirBlockExpr>(payload) || std::holds_alternative<HirIfExpr>(payload);
}

std::optional<HirValueKindAnswer> plainStructValueRule(const ExprView &view) {
  if (!std::holds_alternative<HirConstructExpr>(view.expr.payload) ||
      structShapeOf(view) != StructShape::PlainScalars) {
    return std::nullopt;
  }
  return HirValueKindAnswer{ValueKind::Unknown, HirValueKindRule::PlainStructValue};
}

std::optional<HirValueKindAnswer> handleValueRule(const ExprView &view) {
  if (!isValueCarrier(view.expr.payload)) {
    return std::nullopt;
  }
  return HirValueKindAnswer{ValueKind::Int64, HirValueKindRule::HandleValue};
}

using RuleFn = std::optional<HirValueKindAnswer> (*)(const ExprView &);

// The stage rules in the order the lowerer's inference reaches them.
constexpr RuleFn Rules[] = {
    fileErrorWhyRule,
    scalarTypeRule,
    resultRule,
    elementAccessRule,
    fieldRule,
    structElementRule,
    builtinAggregateRule,
    collectionReturnRule,
    plainStructValueRule,
    handleValueRule,
};

} // namespace

std::string_view hirValueKindRuleName(HirValueKindRule rule) {
  switch (rule) {
  case HirValueKindRule::FileErrorWhy:
    return "FileErrorWhy";
  case HirValueKindRule::ScalarType:
    return "ScalarType";
  case HirValueKindRule::ResultStatus:
    return "ResultStatus";
  case HirValueKindRule::ResultValue:
    return "ResultValue";
  case HirValueKindRule::ElementAccess:
    return "ElementAccess";
  case HirValueKindRule::StructElement:
    return "StructElement";
  case HirValueKindRule::BuiltinAggregate:
    return "BuiltinAggregate";
  case HirValueKindRule::HandleField:
    return "HandleField";
  case HirValueKindRule::AggregateField:
    return "AggregateField";
  case HirValueKindRule::CollectionReturn:
    return "CollectionReturn";
  case HirValueKindRule::PlainStructValue:
    return "PlainStructValue";
  case HirValueKindRule::HandleValue:
    return "HandleValue";
  }
  return "";
}

std::optional<HirValueKindAnswer> valueKindOfHirExpr(const HirIndex &index, const HirExpr &expr) {
  const ExprView view{index.module(), expr, index.module().types.canonicalText(expr.typeId)};
  for (const RuleFn rule : Rules) {
    if (const auto answer = rule(view)) {
      return answer;
    }
  }
  return std::nullopt;
}

std::optional<HirValueKindAnswer> structValueKindOfHirExpr(const HirIndex &index,
                                                           uint64_t semanticNodeId) {
  const HirExpr *expr = index.findExpr(semanticNodeId);
  if (expr == nullptr || !isCallShaped(expr->payload)) {
    return std::nullopt;
  }
  const ExprView view{index.module(), *expr, index.module().types.canonicalText(expr->typeId)};
  if (structShapeOf(view) == StructShape::NotAStruct) {
    return std::nullopt;
  }
  return valueKindOfHirExpr(index, *expr);
}

std::optional<HirValueKindAnswer> pointerBlockKindOfHirExpr(const HirIndex &index,
                                                            uint64_t semanticNodeId) {
  const HirExpr *expr = index.findExpr(semanticNodeId);
  if (expr == nullptr || (!std::holds_alternative<HirBlockExpr>(expr->payload) &&
                          !std::holds_alternative<HirIfExpr>(expr->payload))) {
    return std::nullopt;
  }
  const std::string_view typeText = index.module().types.canonicalText(expr->typeId);
  if (!isPointerType(typeText) && !isReferenceType(typeText)) {
    return std::nullopt;
  }
  return valueKindOfHirExpr(index, *expr);
}

std::optional<HirValueKindAnswer> valueKindOfHirExpr(const HirIndex &index, uint64_t semanticNodeId) {
  const HirExpr *expr = index.findExpr(semanticNodeId);
  if (expr == nullptr) {
    return std::nullopt;
  }
  return valueKindOfHirExpr(index, *expr);
}

} // namespace primec::ir_lowerer
