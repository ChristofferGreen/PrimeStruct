#include "ProveGen.h"

#include <algorithm>

namespace primec::prove {

namespace {

bool isI32Literal(const Expr &expr) {
  return expr.isLiteral() && expr.intWidth == 32 && !expr.isUnsigned;
}

bool hasTemplateArg(const Expr &expr) {
  return !expr.templateArgs().empty();
}

// The builtin a path such as `/std/math/min` names.
std::string builtinName(const Expr &expr) {
  const std::string &name = expr.name();
  constexpr const char *MathPrefix = "/std/math/";
  if (name.rfind(MathPrefix, 0) == 0) {
    return name.substr(std::string(MathPrefix).size());
  }
  return name;
}

} // namespace

SVal Generator::eval(const Expr &expr, const SType *hint) {
  if (failed_) {
    return SVal{};
  }
  switch (expr.kind()) {
  case Expr::Kind::Literal:
    return evalLiteral(expr, hint);
  case Expr::Kind::BoolLiteral:
    return boolVal(expr.boolValue ? "true" : "false");
  case Expr::Kind::Name:
    return evalName(expr);
  case Expr::Kind::Call:
    return evalCall(expr, hint);
  default:
    fail(&expr, "this literal has no SMT meaning yet: " + describe(expr));
    return SVal{};
  }
}

SVal Generator::evalLiteral(const Expr &expr, const SType *hint) {
  SType type;
  type.kind = SType::Kind::Int;
  if (isI32Literal(expr) && hint != nullptr && hint->kind == SType::Kind::Int) {
    type = *hint;
  } else {
    type.width = expr.intWidth;
    type.isSigned = !expr.isUnsigned;
  }
  return scalar(type, bvLiteral(expr.literalValue(), type.width));
}

SVal Generator::evalName(const Expr &expr) {
  if (inOld_ > 0 && quantifierVars_.count(expr.name()) == 0) {
    const std::map<std::string, SVal> &entry = oldEnv_ != nullptr ? *oldEnv_ : entryParams_;
    const auto oldFound = entry.find(expr.name());
    if (oldFound != entry.end()) {
      return oldFound->second;
    }
  }
  const auto found = st_.env.find(expr.name());
  if (found == st_.env.end()) {
    fail(&expr, "unknown name in a proof: " + expr.name());
    return SVal{};
  }
  return found->second;
}

bool Generator::checkSameType(const SVal &a, const SVal &b, const Expr &at) {
  if (failed_) {
    return false;
  }
  if (a.type.kind != b.type.kind ||
      (a.type.kind == SType::Kind::Int &&
       (a.type.width != b.type.width || a.type.isSigned != b.type.isSigned)) ||
      (a.type.kind == SType::Kind::Sum && a.type.name != b.type.name)) {
    fail(&at, "operands of different types in " + describe(at));
    return false;
  }
  return true;
}

std::string
Generator::compareTerm(const std::string &op, const SVal &a, const SVal &b, const Expr &at) {
  if (!checkSameType(a, b, at)) {
    return "false";
  }
  const bool isEq = op == "equal" || op == "not_equal";
  std::string eq;
  if (a.type.kind == SType::Kind::Struct) {
    if (!isEq) {
      fail(&at, "structs can only be compared with == and !=: " + describe(at));
      return "false";
    }
    eq = "true";
    for (size_t i = 0; i < a.parts.size(); ++i) {
      eq = conjoin(eq, "(= " + a.parts[i].term + " " + b.parts[i].term + ")");
    }
  } else if (a.type.kind == SType::Kind::Seq || a.type.kind == SType::Kind::Unit) {
    fail(&at, "vectors and arrays cannot be compared in a proof yet: " + describe(at));
    return "false";
  } else {
    eq = "(= " + a.term + " " + b.term + ")";
  }
  if (op == "equal") {
    return eq;
  }
  if (op == "not_equal") {
    return "(not " + eq + ")";
  }
  if (a.type.kind != SType::Kind::Int) {
    fail(&at, "only integers are ordered: " + describe(at));
    return "false";
  }
  const std::string prefix = a.type.isSigned ? "bvs" : "bvu";
  const std::string name = op == "less_than"      ? "lt"
                           : op == "less_equal"   ? "le"
                           : op == "greater_than" ? "gt"
                                                  : "ge";
  return "(" + prefix + name + " " + a.term + " " + b.term + ")";
}

SVal Generator::evalBinary(const Expr &expr, const SType *hint) {
  const std::string name = builtinName(expr);
  const bool isComparison = name == "equal" || name == "not_equal" || name == "less_than" ||
                            name == "less_equal" || name == "greater_than" ||
                            name == "greater_equal";
  const SType *operandHint = isComparison ? nullptr : hint;
  const Expr &left = expr.args()[0];
  const Expr &right = expr.args()[1];
  SVal a;
  SVal b;
  if (isI32Literal(left) && !isI32Literal(right)) {
    b = eval(right, operandHint);
    a = eval(left, &b.type);
  } else {
    a = eval(left, operandHint);
    // A shift count is an integer of its own type; it takes the operand's type only as a literal.
    b = eval(right, &a.type);
  }
  if (failed_) {
    return SVal{};
  }
  if (isComparison) {
    return boolVal(compareTerm(name, a, b, expr));
  }
  if (a.type.kind != SType::Kind::Int || !checkSameType(a, b, expr)) {
    fail(&expr, "arithmetic needs integers of one type: " + describe(expr));
    return SVal{};
  }
  const bool isSigned = a.type.isSigned;
  const int width = a.type.width;
  std::string term;
  if (name == "plus") {
    term = "(bvadd " + a.term + " " + b.term + ")";
  } else if (name == "minus") {
    term = "(bvsub " + a.term + " " + b.term + ")";
  } else if (name == "multiply") {
    term = "(bvmul " + a.term + " " + b.term + ")";
  } else if (name == "divide" || name == "modulo") {
    const bool constantNonZero = b.term.rfind("(_ bv", 0) == 0 && b.term != bvLiteral(0, width);
    check("divisor",
          "divisor of " + describe(expr) + " is not zero",
          constantNonZero ? "true" : "(not (= " + b.term + " " + bvLiteral(0, width) + "))",
          expr.sourceLine,
          expr.sourceColumn,
          true);
    const char *op = name == "divide" ? (isSigned ? "(bvsdiv " : "(bvudiv ")
                                      : (isSigned ? "(bvsrem " : "(bvurem ");
    term = std::string(op) + a.term + " " + b.term + ")";
  } else if (name == "bit_and") {
    term = "(bvand " + a.term + " " + b.term + ")";
  } else if (name == "bit_or") {
    term = "(bvor " + a.term + " " + b.term + ")";
  } else if (name == "bit_xor") {
    term = "(bvxor " + a.term + " " + b.term + ")";
  } else if (name == "shl" || name == "shr") {
    // The count is taken modulo the bit width (docs/spec/host-and-core-library.md), which is a power of two.
    const std::string count =
        "(bvand " + b.term + " " + bvLiteral(static_cast<uint64_t>(width - 1), width) + ")";
    const std::string op = name == "shl" ? "bvshl" : (isSigned ? "bvashr" : "bvlshr");
    term = "(" + op + " " + a.term + " " + count + ")";
  } else {
    fail(&expr, "operator not supported in a proof yet: " + name);
    return SVal{};
  }
  return scalar(a.type, term);
}

SVal Generator::evalLogic(const Expr &expr) {
  const std::string name = builtinName(expr);
  if (name == "not") {
    const SVal a = eval(expr.args()[0], nullptr);
    if (failed_ || a.type.kind != SType::Kind::Bool) {
      fail(&expr, "not needs a bool: " + describe(expr));
      return SVal{};
    }
    return boolVal("(not " + a.term + ")");
  }
  const SVal a = eval(expr.args()[0], nullptr);
  if (failed_ || a.type.kind != SType::Kind::Bool) {
    fail(&expr, name + " needs bools: " + describe(expr));
    return SVal{};
  }
  // `b` is evaluated only where `a` lets it run: a bounds check in it is guarded by `a`.
  guards_.push_back(name == "and" ? a.term : "(not " + a.term + ")");
  const SVal b = eval(expr.args()[1], nullptr);
  guards_.pop_back();
  if (failed_ || b.type.kind != SType::Kind::Bool) {
    fail(&expr, name + " needs bools: " + describe(expr));
    return SVal{};
  }
  if (name == "and") {
    return boolVal("(and " + a.term + " " + b.term + ")");
  }
  if (name == "or") {
    return boolVal("(or " + a.term + " " + b.term + ")");
  }
  return boolVal("(=> " + a.term + " " + b.term + ")");
}

std::string Generator::indexTerm(const SVal &index, const Expr &at) {
  if (index.type.kind != SType::Kind::Int) {
    fail(&at, "an index must be an integer: " + describe(at));
    return "";
  }
  const int width = index.type.width;
  if (width == 32) {
    return index.term;
  }
  if (width < 32) {
    const std::string kind = index.type.isSigned ? "sign_extend " : "zero_extend ";
    return "((_ " + kind + std::to_string(32 - width) + ") " + index.term + ")";
  }
  return "((_ extract 31 0) " + index.term + ")";
}

// The goal that `index` is a valid position of `sequence`.
std::string Generator::inBounds(const SVal &sequence, const SVal &index, const Expr &at) {
  const int width = index.type.width;
  if (index.type.kind != SType::Kind::Int) {
    fail(&at, "an index must be an integer: " + describe(at));
    return "false";
  }
  std::string length = sequence.len;
  if (width > 32) {
    length = "((_ zero_extend " + std::to_string(width - 32) + ") " + sequence.len + ")";
  } else if (width < 32) {
    // A narrow index is widened to 32 bits, and compared there.
    return "(and (bvsle " + bvLiteral(0, 32) + " " + indexTerm(index, at) + ") (bvslt " +
           indexTerm(index, at) + " " + sequence.len + "))";
  }
  if (index.type.isSigned) {
    return "(and (bvsle " + bvLiteral(0, width) + " " + index.term + ") (bvslt " + index.term +
           " " + length + "))";
  }
  return "(bvult " + index.term + " " + length + ")";
}

SVal Generator::evalAt(const Expr &expr) {
  if (expr.args().size() != 2) {
    fail(&expr, "at takes a collection and an index: " + describe(expr));
    return SVal{};
  }
  const SVal sequence = eval(expr.args()[0], nullptr);
  SType i32;
  i32.kind = SType::Kind::Int;
  const SVal index = eval(expr.args()[1], &i32);
  if (failed_) {
    return SVal{};
  }
  if (sequence.type.kind != SType::Kind::Seq) {
    fail(&expr, "only vectors and arrays can be indexed in a proof: " + describe(expr));
    return SVal{};
  }
  check("bounds",
        "index of " + describe(expr) + " is in bounds",
        inBounds(sequence, index, expr),
        expr.sourceLine,
        expr.sourceColumn,
        true);
  const std::string position = indexTerm(index, expr);
  if (failed_) {
    return SVal{};
  }
  return scalar(*sequence.type.elem, "(select " + sequence.term + " " + position + ")");
}

SVal Generator::evalConvert(const Expr &expr) {
  if (expr.templateArgs().size() != 1 || expr.args().size() != 1) {
    fail(&expr, "convert takes one value and a target type: " + describe(expr));
    return SVal{};
  }
  SType target;
  if (!resolveType(expr.templateArgs()[0], {}, expr.namespacePrefix(), target) ||
      target.kind == SType::Kind::Struct || target.kind == SType::Kind::Seq) {
    fail(&expr, "convert to this type is not supported in a proof: " + expr.templateArgs()[0]);
    return SVal{};
  }
  const SVal value = eval(expr.args()[0], nullptr);
  if (failed_) {
    return SVal{};
  }
  if (target.kind == SType::Kind::Int && value.type.kind == SType::Kind::Int) {
    const int from = value.type.width;
    const int to = target.width;
    if (to > from) {
      const std::string kind = value.type.isSigned ? "sign_extend " : "zero_extend ";
      return scalar(target, "((_ " + kind + std::to_string(to - from) + ") " + value.term + ")");
    }
    if (to < from) {
      return scalar(target, "((_ extract " + std::to_string(to - 1) + " 0) " + value.term + ")");
    }
    return scalar(target, value.term);
  }
  if (target.kind == SType::Kind::Int && value.type.kind == SType::Kind::Bool) {
    return scalar(target,
                  "(ite " + value.term + " " + bvLiteral(1, target.width) + " " +
                      bvLiteral(0, target.width) + ")");
  }
  if (target.kind == SType::Kind::Bool && value.type.kind == SType::Kind::Int) {
    return boolVal("(not (= " + value.term + " " + bvLiteral(0, value.type.width) + "))");
  }
  fail(&expr, "this conversion is not supported in a proof: " + describe(expr));
  return SVal{};
}

SVal Generator::evalFieldAccess(const Expr &expr) {
  if (expr.args().size() != 1) {
    fail(&expr, "unsupported field access: " + describe(expr));
    return SVal{};
  }
  const Expr &base = expr.args()[0];
  if (base.isName() && st_.env.find(base.name()) == st_.env.end()) {
    // `Color.Red`: a value of an enum.
    const Definition *def = findDefinition(base.name(), base.namespacePrefix());
    if (def != nullptr && std::any_of(def->transforms.begin(),
                                      def->transforms.end(),
                                      [](const Transform &t) { return t.name == "enum"; })) {
      SType type;
      if (resolveType(def->fullPath, {}, "", type)) {
        for (size_t i = 0; i < def->statements.size(); ++i) {
          if (def->statements[i].name() == expr.name()) {
            return scalar(type, bvLiteral(i, 32));
          }
        }
      }
    }
    fail(&expr, "unknown enum value: " + describe(expr));
    return SVal{};
  }
  const SVal value = eval(base, nullptr);
  if (failed_) {
    return SVal{};
  }
  if (value.type.kind == SType::Kind::Struct) {
    for (size_t i = 0; i < value.type.fields.size(); ++i) {
      if (value.type.fields[i].first == expr.name()) {
        return value.parts[i];
      }
    }
  }
  fail(&expr, "unknown field: " + describe(expr));
  return SVal{};
}

SVal Generator::evalConstruct(const Expr &expr, const SType &type) {
  std::vector<const Expr *> values;
  std::vector<std::optional<std::string>> labels;
  const std::vector<Expr> &args = expr.args();
  if (args.size() == 1 && args[0].isCall() && args[0].name() == "block" &&
      args[0].hasBodyArguments && args[0].args().empty()) {
    for (const Expr &value : args[0].bodyArguments()) {
      values.push_back(&value);
      labels.emplace_back(std::nullopt);
    }
  } else {
    for (size_t i = 0; i < args.size(); ++i) {
      values.push_back(&args[i]);
      labels.push_back(i < expr.argNames().size() ? expr.argNames()[i] : std::nullopt);
    }
  }
  SVal result;
  result.type = type;
  result.parts.resize(type.fields.size());
  std::vector<bool> given(type.fields.size(), false);
  size_t positional = 0;
  for (size_t i = 0; i < values.size(); ++i) {
    size_t slot = type.fields.size();
    if (labels[i].has_value()) {
      for (size_t f = 0; f < type.fields.size(); ++f) {
        if (type.fields[f].first == *labels[i]) {
          slot = f;
        }
      }
    } else {
      slot = positional++;
    }
    if (slot >= type.fields.size()) {
      fail(&expr, "too many values for " + type.name);
      return SVal{};
    }
    result.parts[slot] = eval(*values[i], &type.fields[slot].second);
    given[slot] = true;
  }
  for (size_t f = 0; f < type.fields.size(); ++f) {
    if (!given[f]) {
      result.parts[f] = zeroVal(type.fields[f].first, type.fields[f].second);
    }
  }
  if (!failed_) {
    checkStructInvariant(
        result, "construction of " + type.name, expr.sourceLine, expr.sourceColumn);
  }
  return failed_ ? SVal{} : result;
}

SVal Generator::evalConstructSum(const Expr &expr, const SType &type) {
  ensureDatatype(type);
  const std::vector<Expr> &args = expr.args();
  if (args.empty()) {
    if (!type.variants.empty() && type.variants.front().payload == nullptr) {
      return buildSumValue(type, type.variants.front(), nullptr);
    }
    fail(&expr, "default construction of " + type.name + " requires the first variant to be unit");
    return SVal{};
  }
  if (args.size() == 1 && !expr.argNames().empty() && expr.argNames()[0].has_value()) {
    const std::string &variantName = *expr.argNames()[0];
    for (const SumVariantType &variant : type.variants) {
      if (variant.name == variantName) {
        if (variant.payload == nullptr) {
          fail(&expr, "unit variant " + variantName + " does not take a payload");
          return SVal{};
        }
        const SVal payload = eval(args[0], variant.payload.get());
        return failed_ ? SVal{} : buildSumValue(type, variant, &payload);
      }
    }
    fail(&expr, "unknown variant " + variantName + " of " + type.name);
    return SVal{};
  }
  if (args.size() == 1 && args[0].isName() && st_.env.find(args[0].name()) == st_.env.end()) {
    for (const SumVariantType &variant : type.variants) {
      if (variant.name == args[0].name() && variant.payload == nullptr) {
        return buildSumValue(type, variant, nullptr);
      }
    }
  }
  if (args.size() == 1) {
    const SVal value = eval(args[0], nullptr);
    if (failed_) {
      return SVal{};
    }
    if (value.type.kind == SType::Kind::Sum && value.type.name == type.name) {
      return value;
    }
    const SumVariantType *match = nullptr;
    for (const SumVariantType &variant : type.variants) {
      if (variant.payload == nullptr) {
        continue;
      }
      const bool same =
          variant.payload->kind == value.type.kind &&
          (value.type.kind != SType::Kind::Int ||
           (variant.payload->width == value.type.width &&
            variant.payload->isSigned == value.type.isSigned)) &&
          (value.type.kind != SType::Kind::Struct || variant.payload->name == value.type.name) &&
          (value.type.kind != SType::Kind::Enum || variant.payload->name == value.type.name) &&
          (value.type.kind != SType::Kind::Sum || variant.payload->name == value.type.name);
      if (same) {
        if (match != nullptr) {
          fail(&expr, "ambiguous variant construction for " + type.name);
          return SVal{};
        }
        match = &variant;
      }
    }
    if (match != nullptr) {
      return buildSumValue(type, *match, &value);
    }
  }
  fail(&expr, "unsupported sum construction: " + describe(expr));
  return SVal{};
}

SVal Generator::evalPick(const Expr &expr, const SType *hint) {
  if (expr.args().size() != 1 || !expr.hasBodyArguments || expr.bodyArguments().empty()) {
    fail(&expr, "pick requires a sum value and variant arms: " + describe(expr));
    return SVal{};
  }
  const SVal subject = eval(expr.args()[0], nullptr);
  if (failed_ || subject.type.kind != SType::Kind::Sum) {
    fail(&expr, "pick subject must be a sum value: " + describe(expr));
    return SVal{};
  }
  ensureDatatype(subject.type);
  const std::string subjectTerm = define("pick_s", sortOf(subject.type), subject.term);
  SVal boundSubject = subject;
  boundSubject.term = subjectTerm;
  std::vector<SVal> armValues;
  std::vector<std::string> armGuards;
  const SType *armHint = hint;
  for (size_t i = 0; i < expr.bodyArguments().size(); ++i) {
    const Expr &arm = expr.bodyArguments()[i];
    if (!arm.isCall()) {
      fail(&arm, "a pick expression arm must be a variant arm: " + describe(arm));
      return SVal{};
    }
    const SumVariantType *variant = nullptr;
    for (const SumVariantType &v : subject.type.variants) {
      if (v.name == arm.name()) {
        variant = &v;
        break;
      }
    }
    if (variant == nullptr) {
      fail(&arm, "unknown pick variant: " + arm.name());
      return SVal{};
    }
    const Expr *bodyExpr = nullptr;
    if (arm.hasBodyArguments && arm.bodyArguments().size() == 1) {
      bodyExpr = &arm.bodyArguments()[0];
    } else if (variant->payload == nullptr && !arm.hasBodyArguments && arm.args().size() == 1) {
      const Expr &init = arm.args()[0];
      if (init.isCall() && init.name() == "block" && init.hasBodyArguments && init.args().empty()) {
        if (init.bodyArguments().size() == 1) {
          bodyExpr = &init.bodyArguments()[0];
        }
      } else {
        bodyExpr = &init;
      }
    }
    if (bodyExpr == nullptr) {
      fail(&arm, "a pick expression arm must have one expression: " + describe(arm));
      return SVal{};
    }
    const std::string tester =
        "((_ is " + sumCtorName(subject.type, variant->name) + ") " + subjectTerm + ")";
    std::optional<SVal> shadowed;
    std::string binderName;
    if (variant->payload != nullptr) {
      if (arm.args().size() != 1 || !arm.args()[0].isName()) {
        fail(&arm, "payload variant arm requires a binder: " + arm.name());
        return SVal{};
      }
      binderName = arm.args()[0].name();
      const auto found = st_.env.find(binderName);
      if (found != st_.env.end()) {
        shadowed = found->second;
      }
      st_.env[binderName] = extractSumPayload(boundSubject, *variant);
    }
    guards_.push_back(tester);
    const SVal armVal = eval(*bodyExpr, armHint);
    guards_.pop_back();
    if (!binderName.empty()) {
      if (shadowed.has_value()) {
        st_.env[binderName] = *shadowed;
      } else {
        st_.env.erase(binderName);
      }
    }
    if (failed_) {
      return SVal{};
    }
    if (armValues.empty()) {
      armHint = &armVal.type;
    } else if (!checkSameType(armValues.front(), armVal, expr)) {
      return SVal{};
    }
    armValues.push_back(armVal);
    armGuards.push_back(tester);
  }
  std::vector<std::pair<std::string, const SVal *>> choices;
  for (size_t i = 0; i < armValues.size(); ++i) {
    choices.emplace_back(i + 1 == armValues.size() ? "true" : armGuards[i], &armValues[i]);
  }
  return mergeVals(choices, "pick_value");
}

SVal Generator::evalSequence(const Expr &expr) {
  SType elem;
  if (expr.templateArgs().size() != 1 ||
      !resolveType(expr.templateArgs()[0], {}, expr.namespacePrefix(), elem) ||
      !(elem.kind == SType::Kind::Int || elem.kind == SType::Kind::Bool ||
        elem.kind == SType::Kind::Enum)) {
    fail(&expr, "this collection is not supported in a proof: " + describe(expr));
    return SVal{};
  }
  SVal result;
  result.type.kind = SType::Kind::Seq;
  result.type.elem = std::make_shared<const SType>(elem);
  result.term = declare("seq", sortOf(result.type));
  result.len = bvLiteral(expr.args().size(), 32);
  for (size_t i = 0; i < expr.args().size(); ++i) {
    const SVal element = eval(expr.args()[i], &elem);
    if (failed_) {
      return SVal{};
    }
    text_ +=
        "(assert (= (select " + result.term + " " + bvLiteral(i, 32) + ") " + element.term + "))\n";
  }
  return result;
}

SVal Generator::evalIfValue(const Expr &expr, const SType *hint) {
  if (expr.args().size() != 3 || expr.args()[1].bodyArguments().size() != 1 ||
      expr.args()[2].bodyArguments().size() != 1) {
    fail(&expr,
         "an if that gives a value must have one expression in each branch: " + describe(expr));
    return SVal{};
  }
  const SVal condition = eval(expr.args()[0], nullptr);
  if (failed_ || condition.type.kind != SType::Kind::Bool) {
    fail(&expr, "an if needs a bool condition: " + describe(expr));
    return SVal{};
  }
  guards_.push_back(condition.term);
  const SVal whenTrue = eval(expr.args()[1].bodyArguments()[0], hint);
  guards_.pop_back();
  guards_.push_back("(not " + condition.term + ")");
  const SVal whenFalse = eval(expr.args()[2].bodyArguments()[0], &whenTrue.type);
  guards_.pop_back();
  if (failed_ || !checkSameType(whenTrue, whenFalse, expr)) {
    return SVal{};
  }
  std::vector<std::pair<std::string, const SVal *>> choices = {{condition.term, &whenTrue},
                                                               {"true", &whenFalse}};
  return mergeVals(choices, "if_value");
}

SVal Generator::evalQuantifier(const Expr &expr) {
  if (expr.args().size() != 3 || !expr.args()[0].isName() || expr.bodyArguments().size() != 1) {
    fail(&expr, "a quantifier takes a range and a predicate: " + describe(expr));
    return SVal{};
  }
  const std::string variable = expr.args()[0].name();
  SVal low;
  SVal high;
  if (isI32Literal(expr.args()[1]) && !isI32Literal(expr.args()[2])) {
    high = eval(expr.args()[2], nullptr);
    low = eval(expr.args()[1], &high.type);
  } else {
    low = eval(expr.args()[1], nullptr);
    high = eval(expr.args()[2], &low.type);
  }
  if (failed_ || low.type.kind != SType::Kind::Int || !checkSameType(low, high, expr)) {
    fail(&expr, "a quantifier range needs integers of one type: " + describe(expr));
    return SVal{};
  }
  const std::string bound = uniqueName("q_" + variable);
  const auto saved = st_.env.find(variable);
  const std::optional<SVal> shadowed =
      saved == st_.env.end() ? std::nullopt : std::optional<SVal>(saved->second);
  st_.env[variable] = scalar(low.type, bound);
  const bool insertedQuantifierVar = quantifierVars_.insert(variable).second;
  ++inPredicate_;
  const SVal predicate = eval(expr.bodyArguments()[0], nullptr);
  --inPredicate_;
  if (insertedQuantifierVar) {
    quantifierVars_.erase(variable);
  }
  if (shadowed.has_value()) {
    st_.env[variable] = *shadowed;
  } else {
    st_.env.erase(variable);
  }
  if (failed_ || predicate.type.kind != SType::Kind::Bool) {
    fail(&expr, "a quantifier predicate must be a bool: " + describe(expr));
    return SVal{};
  }
  const std::string cmpLow = low.type.isSigned ? "bvsle" : "bvule";
  const std::string cmpHigh = low.type.isSigned ? "bvslt" : "bvult";
  const std::string range = "(and (" + cmpLow + " " + low.term + " " + bound + ") (" + cmpHigh +
                            " " + bound + " " + high.term + "))";
  const std::string binder = "((" + bound + " " + sortOf(low.type) + "))";
  if (expr.name() == "forall") {
    return boolVal("(forall " + binder + " (=> " + range + " " + predicate.term + "))");
  }
  return boolVal("(exists " + binder + " (and " + range + " " + predicate.term + "))");
}

SVal Generator::evalMinMaxAbs(const Expr &expr, const SType *hint) {
  const std::string name = builtinName(expr);
  if (name == "abs") {
    const SVal a = eval(expr.args()[0], hint);
    if (failed_ || a.type.kind != SType::Kind::Int || !a.type.isSigned) {
      fail(&expr, "abs needs a signed integer: " + describe(expr));
      return SVal{};
    }
    return scalar(a.type,
                  "(ite (bvslt " + a.term + " " + bvLiteral(0, a.type.width) + ") (bvneg " +
                      a.term + ") " + a.term + ")");
  }
  SVal a;
  SVal b;
  if (isI32Literal(expr.args()[0]) && !isI32Literal(expr.args()[1])) {
    b = eval(expr.args()[1], hint);
    a = eval(expr.args()[0], &b.type);
  } else {
    a = eval(expr.args()[0], hint);
    b = eval(expr.args()[1], &a.type);
  }
  if (failed_ || a.type.kind != SType::Kind::Int || !checkSameType(a, b, expr)) {
    fail(&expr, name + " needs integers of one type: " + describe(expr));
    return SVal{};
  }
  const std::string less =
      std::string(a.type.isSigned ? "(bvslt " : "(bvult ") + a.term + " " + b.term + ")";
  return scalar(a.type,
                name == "min" ? "(ite " + less + " " + a.term + " " + b.term + ")"
                              : "(ite " + less + " " + b.term + " " + a.term + ")");
}

SVal Generator::evalUserCall(const Expr &expr, const Definition &callee, const SVal *receiver) {
  const bool isRecursive = (&callee == current_);
  const size_t argOffset = (receiver != nullptr && expr.isMethodCall) ? 1 : 0;
  if (callee.parameters.size() + argOffset != expr.args().size() ||
      std::any_of(expr.argNames().begin(), expr.argNames().end(), [](const auto &n) {
        return n.has_value();
      })) {
    fail(&expr, "only a call with positional arguments is supported in a proof: " + describe(expr));
    return SVal{};
  }
  SType returnType;
  bool found = false;
  (void)transformType(callee.transforms, callee.namespacePrefix, returnType, found, true);
  for (const Transform &transform : callee.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        !resolveType(transform.templateArgs[0], {}, callee.namespacePrefix, returnType)) {
      fail(&expr, "the result type of " + callee.fullPath + " is not supported in a proof");
      return SVal{};
    }
  }
  std::map<std::string, SVal> calleeEntryEnv;
  std::map<std::string, SVal> calleeExitEnv;
  if (receiver != nullptr) {
    calleeEntryEnv["this"] = *receiver;
    calleeExitEnv["this"] = *receiver;
  }
  struct MutRefUpdate {
    const Expr *place = nullptr;
    SVal outVal;
  };
  std::vector<MutRefUpdate> mutUpdates;
  for (size_t i = 0; i < callee.parameters.size(); ++i) {
    SType parameterType;
    bool parameterFound = false;
    if (!transformType(callee.parameters[i].transforms(),
                       callee.namespacePrefix,
                       parameterType,
                       parameterFound) ||
        !parameterFound) {
      fail(&expr,
           "a parameter of " + callee.fullPath + " has a type that is not supported in a proof");
      return SVal{};
    }
    const bool isMutRef = isMutRefParameter(callee.parameters[i]);
    const Expr &rawArg = expr.args()[i + argOffset];
    const Expr &argExpr = isMutRef ? unwrapLocation(rawArg) : rawArg;
    const std::string &paramName = callee.parameters[i].name();
    SVal inVal = eval(argExpr, &parameterType);
    if (!failed_ && !parameterType.refinements.empty()) {
      inVal.type.refinements = parameterType.refinements;
      checkRefinement(inVal,
                      "require",
                      "argument " + paramName + " of " + callee.fullPath,
                      rawArg.sourceLine,
                      rawArg.sourceColumn,
                      true);
    }
    calleeEntryEnv[paramName] = inVal;
    calleeExitEnv[paramName] = inVal;
    if (isMutRef) {
      SVal outVal;
      {
        const RoleScope role(role_, roleSource_, "callee_result", callee.fullPath);
        outVal = freshVal(paramName + "_out", parameterType);
      }
      calleeExitEnv[paramName] = outVal;
      mutUpdates.push_back(MutRefUpdate{&argExpr, outVal});
    }
  }
  if (failed_) {
    return SVal{};
  }
  const std::map<std::string, SVal> callerEnv = st_.env;
  const std::string callerPrefix = prefix_;
  const std::map<std::string, SVal> *savedOldEnv = oldEnv_;
  st_.env = calleeEntryEnv;
  prefix_ = callee.namespacePrefix;
  std::vector<std::pair<Clause, std::string>> requires_;
  std::vector<Clause> ensures;
  std::vector<ModifiesTarget> calleeModifies;
  const bool calleeHasModifies = parseModifies(callee, calleeModifies);
  for (const Transform &transform : callee.transforms) {
    for (const std::string &argument : transform.arguments) {
      if (transform.name != "require" && transform.name != "ensure") {
        continue;
      }
      Clause clause;
      if (!parseClause(argument, transform, callee.namespacePrefix, clause)) {
        break;
      }
      if (transform.name == "require") {
        requires_.emplace_back(std::move(clause), argument);
      } else {
        ensures.push_back(std::move(clause));
      }
    }
  }
  std::vector<std::pair<std::string, std::string>> goals;
  std::vector<SVal> recursiveAfter;
  ++inPredicate_;
  for (const auto &requirement : requires_) {
    const SVal goal = eval(requirement.first.expr, nullptr);
    goals.emplace_back(goal.term, requirement.second);
  }
  if (isRecursive && !currentDecreases_.empty()) {
    for (const Clause &clause : currentDecreases_) {
      const SVal after = eval(clause.expr, nullptr);
      if (failed_ || after.type.kind != SType::Kind::Int) {
        fail(nullptr, "a decreases term must be an integer: " + clause.text);
        break;
      }
      recursiveAfter.push_back(after);
    }
  }
  SVal result;
  {
    const RoleScope role(role_, roleSource_, "callee_result", callee.fullPath);
    result = freshVal("result_" + callee.name, returnType);
  }
  if (returnType.kind != SType::Kind::Unit) {
    calleeExitEnv["result"] = result;
  }
  st_.env = calleeExitEnv;
  oldEnv_ = &calleeEntryEnv;
  std::vector<std::string> facts;
  for (const Clause &ensure : ensures) {
    facts.push_back(eval(ensure.expr, nullptr).term);
  }
  if (calleeHasModifies) {
    for (size_t i = 0; i < callee.parameters.size(); ++i) {
      if (!isMutRefParameter(callee.parameters[i])) {
        continue;
      }
      const std::string &paramName = callee.parameters[i].name();
      const std::string frame = frameConditionTerm(
          paramName, calleeEntryEnv[paramName], calleeExitEnv[paramName], calleeModifies);
      if (frame != "true") {
        facts.push_back(frame);
      }
    }
  }
  --inPredicate_;
  oldEnv_ = savedOldEnv;
  st_.env = callerEnv;
  prefix_ = callerPrefix;
  if (failed_) {
    return SVal{};
  }
  for (const auto &goal : goals) {
    check("require",
          "precondition of " + callee.fullPath + ": " + goal.second,
          goal.first,
          expr.sourceLine,
          expr.sourceColumn,
          true);
  }
  if (isRecursive) {
    if (currentDecreases_.empty()) {
      check("termination",
            "the recursive function has no decreases clause, so its termination is not proved",
            "false",
            expr.sourceLine,
            expr.sourceColumn);
    } else {
      for (size_t i = 0; i < recursiveAfter.size(); ++i) {
        if (recursiveAfter[i].type.isSigned) {
          check("decreases-bounded",
                "decreases(" + currentDecreases_[i].text + ") is not negative",
                "(bvsge " + recursiveAfter[i].term + " " +
                    bvLiteral(0, recursiveAfter[i].type.width) + ")",
                expr.sourceLine,
                expr.sourceColumn);
        }
      }
      check("decreases",
            "the decreases terms get smaller in each recursive call",
            lexLess(recursiveAfter, entryMeasures_),
            expr.sourceLine,
            expr.sourceColumn);
    }
  }
  for (const std::string &fact : facts) {
    assume(fact);
  }
  assumeRefinement(result);
  assumeStructInvariant(result);
  for (const MutRefUpdate &update : mutUpdates) {
    assumeRefinement(update.outVal);
    assumeStructInvariant(update.outVal);
    if (!assignTo(*update.place, update.outVal)) {
      return SVal{};
    }
  }
  return result;
}

// A clause such as `ensure(result.x == 1)` is read as the method call `x(result)`: it is a field when the receiver is a
// struct value that has a field of that name (a parameter, a local, or a field of one).
bool Generator::isFieldOfStructValue(const Expr &expr) const {
  if (!expr.isMethodCall || expr.args().size() != 1 || !expr.templateArgs().empty()) {
    return false;
  }
  const Expr &base = expr.args()[0];
  if (base.isName()) {
    const auto found = st_.env.find(base.name());
    if (found == st_.env.end() || found->second.type.kind != SType::Kind::Struct) {
      return false;
    }
    const auto &fields = found->second.type.fields;
    return std::any_of(fields.begin(), fields.end(), [&](const auto &field) {
      return field.first == expr.name();
    });
  }
  return base.isCall() && (base.isFieldAccess || base.isMethodCall) && expr.name() != "count";
}

SVal Generator::evalCall(const Expr &expr, const SType *hint) {
  const std::string name = builtinName(expr);
  const size_t arity = expr.args().size();
  if (expr.isFieldAccess || isFieldOfStructValue(expr)) {
    return evalFieldAccess(expr);
  }
  if (expr.isLambda || expr.isBinding) {
    fail(&expr, "this expression is not supported in a proof: " + describe(expr));
    return SVal{};
  }
  static const std::set<std::string> Binary = {"plus",
                                               "minus",
                                               "multiply",
                                               "divide",
                                               "modulo",
                                               "bit_and",
                                               "bit_or",
                                               "bit_xor",
                                               "shl",
                                               "shr",
                                               "equal",
                                               "not_equal",
                                               "less_than",
                                               "less_equal",
                                               "greater_than",
                                               "greater_equal"};
  if (Binary.count(name) != 0 && arity == 2) {
    return evalBinary(expr, hint);
  }
  if ((name == "minus" || name == "negate") && arity == 1) {
    const SVal a = eval(expr.args()[0], hint);
    if (failed_ || a.type.kind != SType::Kind::Int) {
      fail(&expr, "negate needs an integer: " + describe(expr));
      return SVal{};
    }
    return scalar(a.type, "(bvneg " + a.term + ")");
  }
  if (name == "bit_not" && arity == 1) {
    const SVal a = eval(expr.args()[0], hint);
    if (failed_ || a.type.kind != SType::Kind::Int) {
      fail(&expr, "bit_not needs an integer: " + describe(expr));
      return SVal{};
    }
    return scalar(a.type, "(bvnot " + a.term + ")");
  }
  if ((name == "and" || name == "or" || name == "__implies") && arity == 2) {
    return evalLogic(expr);
  }
  if (name == "not" && arity == 1) {
    return evalLogic(expr);
  }
  if (name == "count" && arity == 1) {
    const SVal sequence = eval(expr.args()[0], nullptr);
    if (failed_ || sequence.type.kind != SType::Kind::Seq) {
      fail(&expr, "count needs a vector or an array in a proof: " + describe(expr));
      return SVal{};
    }
    SType i32;
    i32.kind = SType::Kind::Int;
    return scalar(i32, sequence.len);
  }
  if (name == "at") {
    return evalAt(expr);
  }
  if ((name == "location" || name == "dereference") && arity == 1 && !expr.isMethodCall) {
    return eval(expr.args()[0], hint);
  }
  if (name == "old" && arity == 1 && !expr.isMethodCall) {
    return evalOld(expr.args()[0], hint);
  }
  if (name == "convert") {
    return evalConvert(expr);
  }
  if ((name == "min" || name == "max") && arity == 2) {
    return evalMinMaxAbs(expr, hint);
  }
  if (name == "abs" && arity == 1) {
    return evalMinMaxAbs(expr, hint);
  }
  if (name == "if") {
    return evalIfValue(expr, hint);
  }
  if (name == "pick" && !expr.isMethodCall) {
    return evalPick(expr, hint);
  }
  if ((name == "forall" || name == "exists") && !expr.isMethodCall) {
    return evalQuantifier(expr);
  }
  if ((name == "vector" || name == "array") && hasTemplateArg(expr)) {
    return evalSequence(expr);
  }
  SType structType;
  if (!expr.isMethodCall &&
      resolveType(expr.name(), expr.templateArgs(), expr.namespacePrefix(), structType)) {
    if (structType.kind == SType::Kind::Struct) {
      return evalConstruct(expr, structType);
    }
    if (structType.kind == SType::Kind::Sum) {
      return evalConstructSum(expr, structType);
    }
  }
  if (!expr.isMethodCall) {
    if (const Definition *callee = findDefinition(expr.name(), expr.namespacePrefix())) {
      const Definition *calleeOwner = enclosingStructOf(*callee);
      if (calleeOwner != nullptr) {
        const auto selfIt = st_.env.find("this");
        if (selfIt != st_.env.end() && selfIt->second.type.name == calleeOwner->fullPath) {
          return evalUserCall(expr, *callee, &selfIt->second);
        }
      }
      return evalUserCall(expr, *callee);
    }
  }
  if (expr.isMethodCall && !expr.args().empty()) {
    const SVal receiver = eval(expr.args()[0], nullptr);
    if (failed_) {
      return SVal{};
    }
    if (receiver.type.kind == SType::Kind::Struct) {
      if (const Definition *callee = findDefinition(receiver.type.name + "/" + expr.name(), "")) {
        return evalUserCall(expr, *callee, &receiver);
      }
    }
  }
  fail(&expr, "this call is not supported in a proof yet: " + describe(expr));
  return SVal{};
}

} // namespace primec::prove
