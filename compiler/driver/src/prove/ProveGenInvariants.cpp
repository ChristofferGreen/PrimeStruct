#include "ProveGen.h"

#include <algorithm>

namespace primec::prove {

namespace {

bool hasTransformNamed(const std::vector<Transform> &transforms, const std::string &name) {
  return std::any_of(
      transforms.begin(), transforms.end(), [&](const Transform &t) { return t.name == name; });
}

std::string formatBaseTypeExpr(const Expr &expr) {
  if (expr.isName()) {
    return expr.name();
  }
  if (!expr.isCall() || expr.isBinding || expr.isMethodCall || expr.isFieldAccess ||
      !expr.args().empty() || expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return std::string();
  }
  std::string out = expr.name();
  if (!expr.templateArgs().empty()) {
    out += "<";
    for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
      if (i > 0) {
        out += ", ";
      }
      out += expr.templateArgs()[i];
    }
    out += ">";
  }
  return out;
}

} // namespace

bool Generator::isRefinementAlias(const Definition &def) const {
  return hasTransformNamed(def.transforms, "type") && hasTransformNamed(def.transforms, "where");
}

bool Generator::resolveRefinementType(const Definition &def, SType &out) {
  if (def.statements.size() != 1) {
    return false;
  }
  const std::string baseType = formatBaseTypeExpr(def.statements.front());
  if (baseType.empty()) {
    return false;
  }
  if (!resolveType(baseType, {}, def.namespacePrefix, out)) {
    return false;
  }
  out.refinements.push_back(def.fullPath);
  return true;
}

std::vector<Clause> Generator::refinementClausesOf(const std::string &refinementPath) {
  std::vector<Clause> clauses;
  const Definition *def = findDefinition(refinementPath, "");
  if (def == nullptr) {
    return clauses;
  }
  for (const Transform &transform : def->transforms) {
    if (transform.name != "where") {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      if (!parseClause(argument, transform, def->namespacePrefix, clause)) {
        return clauses;
      }
      clauses.push_back(std::move(clause));
    }
  }
  return clauses;
}

void Generator::assumeRefinement(const SVal &value) {
  if (value.type.refinements.empty() || failed_ || st_.dead) {
    return;
  }
  const std::map<std::string, SVal> saved = st_.env;
  for (const std::string &refPath : value.type.refinements) {
    const std::vector<Clause> clauses = refinementClausesOf(refPath);
    if (failed_) {
      break;
    }
    st_.env["value"] = value;
    for (const Clause &clause : clauses) {
      const SVal term = evalQuiet(clause.expr, nullptr);
      if (failed_ || term.type.kind != SType::Kind::Bool) {
        fail(nullptr, "a refinement predicate must be a bool: " + clause.text);
        break;
      }
      assume(term.term);
    }
    st_.env = saved;
  }
  st_.env = saved;
}

void Generator::checkRefinement(const SVal &value,
                                const std::string &kind,
                                const std::string &reason,
                                int line,
                                int column,
                                bool thenAssume) {
  if (value.type.refinements.empty() || failed_ || st_.dead || inPredicate_ > 0) {
    return;
  }
  const std::map<std::string, SVal> saved = st_.env;
  for (const std::string &refPath : value.type.refinements) {
    const std::vector<Clause> clauses = refinementClausesOf(refPath);
    if (failed_) {
      break;
    }
    st_.env["value"] = value;
    for (const Clause &clause : clauses) {
      const SVal term = evalQuiet(clause.expr, nullptr);
      if (failed_ || term.type.kind != SType::Kind::Bool) {
        fail(nullptr, "a refinement predicate must be a bool: " + clause.text);
        break;
      }
      check(kind,
            reason + " (" + refPath + "): where(" + clause.text + ")",
            term.term,
            line,
            column,
            thenAssume);
    }
    st_.env = saved;
  }
  st_.env = saved;
}

std::vector<Clause> Generator::structInvariantsOf(const SType &structType) {
  std::vector<Clause> clauses;
  if (structType.kind != SType::Kind::Struct) {
    return clauses;
  }
  const Definition *def = findDefinition(structType.name, "");
  if (def == nullptr) {
    return clauses;
  }
  for (const Transform &transform : def->transforms) {
    if (transform.name != "invariant") {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      if (!parseClause(argument, transform, def->namespacePrefix, clause)) {
        return clauses;
      }
      clauses.push_back(std::move(clause));
    }
  }
  return clauses;
}

void Generator::assumeStructInvariant(const SVal &value) {
  if (value.type.kind != SType::Kind::Struct || failed_ || st_.dead) {
    return;
  }
  for (const SVal &part : value.parts) {
    assumeStructInvariant(part);
    assumeRefinement(part);
  }
  const std::vector<Clause> clauses = structInvariantsOf(value.type);
  if (clauses.empty() || failed_) {
    return;
  }
  const std::map<std::string, SVal> saved = st_.env;
  st_.env["this"] = value;
  for (size_t i = 0; i < value.type.fields.size() && i < value.parts.size(); ++i) {
    st_.env[value.type.fields[i].first] = value.parts[i];
  }
  for (const Clause &clause : clauses) {
    const SVal term = evalQuiet(clause.expr, nullptr);
    if (failed_ || term.type.kind != SType::Kind::Bool) {
      fail(nullptr, "a struct invariant must be a bool: " + clause.text);
      break;
    }
    assume(term.term);
  }
  st_.env = saved;
}

void Generator::checkStructInvariant(const SVal &value,
                                     const std::string &reason,
                                     int line,
                                     int column) {
  if (value.type.kind != SType::Kind::Struct || failed_ || st_.dead || inPredicate_ > 0) {
    return;
  }
  const std::vector<Clause> clauses = structInvariantsOf(value.type);
  if (clauses.empty() || failed_) {
    return;
  }
  const std::map<std::string, SVal> saved = st_.env;
  st_.env["this"] = value;
  for (size_t i = 0; i < value.type.fields.size() && i < value.parts.size(); ++i) {
    st_.env[value.type.fields[i].first] = value.parts[i];
  }
  for (const Clause &clause : clauses) {
    const SVal term = evalQuiet(clause.expr, nullptr);
    if (failed_ || term.type.kind != SType::Kind::Bool) {
      fail(nullptr, "a struct invariant must be a bool: " + clause.text);
      break;
    }
    check("invariant", reason + ": invariant(" + clause.text + ")", term.term, line, column, false);
  }
  st_.env = saved;
}

} // namespace primec::prove
