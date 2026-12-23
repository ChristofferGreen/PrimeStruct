#include "ProveGen.h"

#include <algorithm>

namespace primec::prove {

namespace {

bool hasTransformNamed(const std::vector<Transform> &transforms, const std::string &name) {
  return std::any_of(
      transforms.begin(), transforms.end(), [&](const Transform &t) { return t.name == name; });
}

bool extractPlace(const Expr &expr, ModifiesTarget &target) {
  if (expr.isName()) {
    target.root = expr.name();
    return true;
  }
  if (!expr.isCall() || expr.args().empty()) {
    return false;
  }
  if (expr.name() == "dereference" && expr.args().size() == 1) {
    return extractPlace(expr.args().front(), target);
  }
  if (expr.isFieldAccess) {
    if (!extractPlace(expr.args().front(), target)) {
      return false;
    }
    target.fields.push_back(expr.name());
    return true;
  }
  if ((expr.name() == "at" || expr.name() == "at_unsafe") && expr.args().size() == 2) {
    if (!extractPlace(expr.args().front(), target)) {
      return false;
    }
    const Expr &idx = expr.args()[1];
    if (idx.isCall() && idx.name() == "range" && idx.args().size() == 2) {
      target.rangeLow = idx.args()[0];
      target.rangeHigh = idx.args()[1];
    } else {
      target.index = idx;
    }
    return true;
  }
  return false;
}

} // namespace

bool Generator::isMutRefParameter(const Expr &parameter) {
  return hasTransformNamed(parameter.transforms(), "Reference") &&
         hasTransformNamed(parameter.transforms(), "mut");
}

const Expr &Generator::unwrapLocation(const Expr &expr) {
  if (expr.isCall() && !expr.isMethodCall && expr.name() == "location" && expr.args().size() == 1) {
    return expr.args().front();
  }
  return expr;
}

SVal Generator::evalOld(const Expr &expr, const SType *hint) {
  ++inOld_;
  const SVal value = eval(expr, hint);
  --inOld_;
  return value;
}

bool Generator::parseModifies(const Definition &def, std::vector<ModifiesTarget> &out) {
  out.clear();
  bool foundAny = false;
  for (const Transform &transform : def.transforms) {
    if (transform.name != "modifies") {
      continue;
    }
    foundAny = true;
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      if (!parseClause(argument, transform, def.namespacePrefix, clause)) {
        return false;
      }
      ModifiesTarget target;
      target.text = argument;
      target.line = transform.sourceLine;
      target.column = transform.sourceColumn;
      if (!extractPlace(clause.expr, target)) {
        failAt(transform.sourceLine,
               transform.sourceColumn,
               "unsupported modifies target in a proof: " + argument);
        return false;
      }
      out.push_back(std::move(target));
    }
  }
  return foundAny;
}

std::string Generator::valueEqualsTerm(const SVal &a, const SVal &b) const {
  if (a.type.kind == SType::Kind::Unit) {
    return "true";
  }
  if (a.type.kind == SType::Kind::Struct) {
    std::string eq = "true";
    for (size_t i = 0; i < a.parts.size() && i < b.parts.size(); ++i) {
      const std::string partEq = valueEqualsTerm(a.parts[i], b.parts[i]);
      if (partEq == "true") {
        continue;
      }
      eq = eq == "true" ? partEq : "(and " + eq + " " + partEq + ")";
    }
    return eq;
  }
  if (a.type.kind == SType::Kind::Seq) {
    const std::string lenEq = "(= " + a.len + " " + b.len + ")";
    const std::string arrEq = "(= " + a.term + " " + b.term + ")";
    return "(and " + lenEq + " " + arrEq + ")";
  }
  return "(= " + a.term + " " + b.term + ")";
}

std::string Generator::frameConditionTerm(const std::string &paramName,
                                          const SVal &inVal,
                                          const SVal &outVal,
                                          const std::vector<ModifiesTarget> &modifies) {
  std::vector<const ModifiesTarget *> matching;
  for (const ModifiesTarget &target : modifies) {
    if (target.root == paramName) {
      matching.push_back(&target);
    }
  }
  if (matching.empty()) {
    return valueEqualsTerm(outVal, inVal);
  }
  for (const ModifiesTarget *target : matching) {
    if (target->fields.empty() && !target->index.has_value() && !target->rangeLow.has_value()) {
      return "true";
    }
  }
  if (inVal.type.kind == SType::Kind::Struct) {
    std::set<std::string> modifiedFields;
    for (const ModifiesTarget *target : matching) {
      if (!target->fields.empty()) {
        modifiedFields.insert(target->fields.front());
      }
    }
    std::string eq = "true";
    for (size_t i = 0; i < inVal.type.fields.size(); ++i) {
      if (modifiedFields.count(inVal.type.fields[i].first) != 0) {
        continue;
      }
      eq = conjoin(eq, valueEqualsTerm(outVal.parts[i], inVal.parts[i]));
    }
    return eq;
  }
  if (inVal.type.kind == SType::Kind::Seq) {
    std::string eq = "(= " + outVal.len + " " + inVal.len + ")";
    const std::string bound = uniqueName("q_frame");
    std::string insideMod = "false";
    SType i32;
    i32.kind = SType::Kind::Int;
    for (const ModifiesTarget *target : matching) {
      if (target->index.has_value()) {
        const SVal idx = evalQuiet(*target->index, &i32);
        const std::string idxEq = "(= " + bound + " " + idx.term + ")";
        insideMod = insideMod == "false" ? idxEq : "(or " + insideMod + " " + idxEq + ")";
      } else if (target->rangeLow.has_value() && target->rangeHigh.has_value()) {
        const SVal lo = evalQuiet(*target->rangeLow, &i32);
        const SVal hi = evalQuiet(*target->rangeHigh, &i32);
        const std::string inRange =
            "(and (bvsle " + lo.term + " " + bound + ") (bvslt " + bound + " " + hi.term + "))";
        insideMod = insideMod == "false" ? inRange : "(or " + insideMod + " " + inRange + ")";
      }
    }
    const std::string range = "(and (bvsle " + bvLiteral(0, 32) + " " + bound + ") (bvslt " +
                              bound + " " + inVal.len + "))";
    const std::string unchanged =
        "(= (select " + outVal.term + " " + bound + ") (select " + inVal.term + " " + bound + "))";
    const std::string frameQuant = "(forall ((" + bound + " (_ BitVec 32))) (=> (and " + range +
                                   " (not " + insideMod + ")) " + unchanged + "))";
    return conjoin(eq, frameQuant);
  }
  return "true";
}

void Generator::checkFrameConditions(const Definition &def, int line, int column) {
  if (!hasModifies_) {
    return;
  }
  for (const std::string &paramName : mutRefParams_) {
    const auto inIt = entryParams_.find(paramName);
    const auto outIt = st_.env.find(paramName);
    if (inIt == entryParams_.end() || outIt == st_.env.end()) {
      continue;
    }
    const std::string term = frameConditionTerm(paramName, inIt->second, outIt->second, modifies_);
    if (failed_ || term == "true") {
      continue;
    }
    check("frame",
          "modifies frame for " + def.fullPath + ": " + paramName +
              " outside modifies(...) is unchanged",
          term,
          line,
          column);
  }
}

void Generator::execCheck(const Expr &statement) {
  if (statement.args().size() != 1) {
    fail(&statement, "check takes one predicate: " + describe(statement));
    return;
  }
  const SVal predicate = evalQuiet(statement.args()[0], nullptr);
  if (failed_ || predicate.type.kind != SType::Kind::Bool) {
    fail(&statement, "a check needs a bool: " + describe(statement));
    return;
  }
  check("check",
        "check(" + describe(statement.args()[0]) + ")",
        predicate.term,
        statement.sourceLine,
        statement.sourceColumn);
  assume(predicate.term);
}

} // namespace primec::prove
