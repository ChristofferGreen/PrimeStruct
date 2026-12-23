#include "ProveGen.h"

#include "primec/frontend/StringLiteral.h"

#include <algorithm>
#include <cctype>

namespace primec::prove {

namespace {

// The `N` of `bounded(N)`; the printer writes the type of the literal after it.
int boundedArgument(const Transform &prove) {
  if (prove.arguments.size() != 1) {
    return 0;
  }
  const std::string &text = prove.arguments.front();
  constexpr std::string_view Prefix = "bounded(";
  if (text.size() <= Prefix.size() + 1 || text.compare(0, Prefix.size(), Prefix) != 0 ||
      text.back() != ')') {
    return 0;
  }
  std::string digits;
  for (size_t i = Prefix.size();
       i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) != 0;
       ++i) {
    digits += text[i];
  }
  return digits.empty() || digits.size() > 6 ? 0 : std::stoi(digits);
}

// The name a place is rooted at: `n`, `n.field`, `n[i]`.
std::string placeRoot(const Expr &place) {
  if (place.isName()) {
    return place.name();
  }
  if (place.isCall() && !place.args().empty() &&
      (place.isFieldAccess || place.name() == "at" || place.name() == "dereference")) {
    return placeRoot(place.args().front());
  }
  return std::string();
}

// The text of a string literal token (`"reason"utf8`), on one line.
std::string reasonText(const Expr &literal) {
  ParsedStringLiteral parsed;
  std::string error;
  std::string text = parseStringLiteralToken(literal.stringValue(), parsed, error)
                         ? parsed.decoded
                         : literal.stringValue();
  std::replace(text.begin(), text.end(), '\n', ' ');
  return text;
}

} // namespace

SVal Generator::evalQuiet(const Expr &expr, const SType *hint) {
  ++inPredicate_;
  SVal value = eval(expr, hint);
  --inPredicate_;
  return value;
}

bool Generator::readReturnType(const Definition &def) {
  returnType_ = SType{};
  bool found = false;
  (void)transformType(def.transforms, def.namespacePrefix, returnType_, found, true);
  for (const Transform &transform : def.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        !resolveType(transform.templateArgs[0], {}, def.namespacePrefix, returnType_)) {
      failAt(def.sourceLine,
             def.sourceColumn,
             "the result type is not supported in a proof: " + transform.templateArgs[0]);
      return false;
    }
  }
  return true;
}

bool Generator::bindParameters(const Definition &def) {
  if (const Definition *owner = enclosingStructOf(def)) {
    SType selfType;
    if (!resolveType(owner->fullPath, {}, "", selfType)) {
      failAt(def.sourceLine,
             def.sourceColumn,
             "the type of struct " + owner->fullPath + " is not supported in a proof");
      return false;
    }
    SVal selfValue;
    {
      const RoleScope role(role_, roleSource_, "parameter", "this");
      selfValue = freshVal("this", selfType);
    }
    st_.env["this"] = selfValue;
    entryParams_["this"] = selfValue;
    assumeStructInvariant(selfValue);
  }
  for (const Expr &parameter : def.parameters) {
    SType type;
    bool found = false;
    if (!transformType(parameter.transforms(), def.namespacePrefix, type, found) || !found) {
      failAt(parameter.sourceLine > 0 ? parameter.sourceLine : def.sourceLine,
             parameter.sourceColumn > 0 ? parameter.sourceColumn : def.sourceColumn,
             "the type of parameter " + parameter.name() + " is not supported in a proof");
      return false;
    }
    const bool isMutRef = isMutRefParameter(parameter);
    if (isMutRef) {
      mutRefParams_.insert(parameter.name());
    }
    SVal value;
    {
      const RoleScope role(role_, roleSource_, "parameter", parameter.name());
      value = freshVal(isMutRef ? parameter.name() + "_in" : parameter.name(), type);
    }
    st_.env[parameter.name()] = value;
    entryParams_[parameter.name()] = value;
    assumeStructInvariant(value);
    assumeRefinement(value);
  }
  return true;
}

void Generator::assumeRequires(const Definition &def) {
  for (const Transform &transform : def.transforms) {
    if (transform.name != "require") {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      if (!parseClause(argument, transform, def.namespacePrefix, clause)) {
        return;
      }
      const SVal term = evalQuiet(clause.expr, nullptr);
      if (failed_ || term.type.kind != SType::Kind::Bool) {
        fail(nullptr, "a require clause must be a bool: " + argument);
        return;
      }
      assume(term.term);
    }
  }
}

void Generator::checkEnsures(const Definition &def, const SVal &result, int line, int column) {
  std::map<std::string, SVal> env = entryParams_;
  for (const std::string &paramName : mutRefParams_) {
    const auto cur = st_.env.find(paramName);
    if (cur != st_.env.end()) {
      env[paramName] = cur->second;
    }
  }
  if (returnType_.kind != SType::Kind::Unit) {
    env["result"] = result;
  }
  const std::map<std::string, SVal> saved = st_.env;
  st_.env = env;
  for (const Transform &transform : def.transforms) {
    if (transform.name != "ensure") {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      if (!parseClause(argument, transform, def.namespacePrefix, clause)) {
        break;
      }
      const SVal term = evalQuiet(clause.expr, nullptr);
      if (failed_ || term.type.kind != SType::Kind::Bool) {
        fail(nullptr, "an ensure clause must be a bool: " + argument);
        break;
      }
      check("ensure", "ensure(" + argument + ")", term.term, line, column);
    }
  }
  if (returnType_.kind != SType::Kind::Unit && !returnType_.refinements.empty()) {
    SVal refinedResult = result;
    refinedResult.type.refinements = returnType_.refinements;
    checkRefinement(
        refinedResult, "ensure", "return value of " + def.fullPath, line, column, false);
  }
  if (enclosingStructOf(def) != nullptr) {
    const auto selfCur = saved.find("this");
    const auto selfEntry = entryParams_.find("this");
    const bool isMutMethod = std::any_of(def.transforms.begin(),
                                         def.transforms.end(),
                                         [](const Transform &t) { return t.name == "mut"; });
    if (selfCur != saved.end() &&
        (isMutMethod || hasModifies_ ||
         (selfEntry != entryParams_.end() &&
          valueEqualsTerm(selfCur->second, selfEntry->second) != "true"))) {
      checkStructInvariant(selfCur->second, "exit of " + def.fullPath, line, column);
    }
  }
  for (const std::string &paramName : mutRefParams_) {
    const auto cur = st_.env.find(paramName);
    if (cur != st_.env.end()) {
      checkStructInvariant(
          cur->second, "exit of " + def.fullPath + " for " + paramName, line, column);
      checkRefinement(cur->second,
                      "ensure",
                      "exit value of " + paramName + " in " + def.fullPath,
                      line,
                      column,
                      false);
    }
  }
  checkFrameConditions(def, line, column);
  st_.env = saved;
}

void Generator::run(const Definition &def) {
  const Transform *prove = proveTransformOf(def);
  if (prove != nullptr && !prove->arguments.empty()) {
    bound_ = boundedArgument(*prove);
    bounded_ = bound_ > 0;
  }
  if (!readReturnType(def)) {
    return;
  }
  if (!def.templateArgs.empty()) {
    failAt(
        def.sourceLine,
        def.sourceColumn,
        "a generic function is proved through its instances, which this prover does not take yet");
    return;
  }
  isTestProve_ = std::any_of(def.transforms.begin(), def.transforms.end(), [](const Transform &t) {
    return t.name == "test";
  });
  hasModifies_ = parseModifies(def, modifies_);
  if (failed_) {
    return;
  }
  if (!bindParameters(def)) {
    return;
  }
  assumeRequires(def);
  if (failed_) {
    return;
  }
  for (const Transform &transform : def.transforms) {
    if (transform.name != "decreases") {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      if (!parseClause(argument, transform, def.namespacePrefix, clause)) {
        return;
      }
      currentDecreases_.push_back(std::move(clause));
    }
  }
  if (!currentDecreases_.empty()) {
    for (const Clause &clause : currentDecreases_) {
      const SVal measure = evalQuiet(clause.expr, nullptr);
      if (failed_ || measure.type.kind != SType::Kind::Int) {
        fail(nullptr, "a decreases term must be an integer: " + clause.text);
        return;
      }
      entryMeasures_.push_back(defineVal("measure", measure));
      if (measure.type.isSigned) {
        check("decreases-bounded",
              "decreases(" + clause.text + ") is not negative",
              "(bvsge " + measure.term + " " + bvLiteral(0, measure.type.width) + ")",
              clause.line,
              clause.column);
      }
    }
  }
  entryPc_ = st_.pc;
  execBlock(def.statements);
  if (!failed_ && !st_.dead) {
    // The body ends without a `return`: a function without a result.
    checkEnsures(def,
                 SVal{},
                 def.sourceEndLine > 0 ? def.sourceEndLine : def.sourceLine,
                 def.sourceEndColumn);
  }
  checkVacuity(def);
}

void Generator::checkSat(const std::string &kind,
                         const std::string &description,
                         const std::string &term,
                         int line,
                         int column) {
  ProveObligation obligation;
  obligation.kind = kind;
  obligation.description = description;
  obligation.line = line;
  obligation.column = column;
  obligation.expectSat = true;
  obligation.number = solverChecks_ + 1;
  obligations_.push_back(obligation);
  std::string comment = description;
  std::replace(comment.begin(), comment.end(), '\n', ' ');
  text_ += "; obligation " + std::to_string(++solverChecks_) + " (" + kind + "): " + comment + "\n";
  text_ += "(push 1)\n";
  if (entryPc_ != "true") {
    text_ += "(assert " + entryPc_ + ")\n";
  }
  if (term != "true") {
    text_ += "(assert " + term + ")\n";
  }
  text_ += "(check-sat)\n(pop 1)\n";
}

void Generator::checkVacuity(const Definition &def) {
  if (failed_) {
    return;
  }
  // A function whose body is not read still has its contract checked, but an unreadable contract fails the script.
  if (entryPc_ != "true") {
    checkSat("vacuity-require",
             "require clauses of " + def.fullPath,
             "true",
             def.sourceLine,
             def.sourceColumn);
  }
  std::map<std::string, SVal> env = entryParams_;
  for (const std::string &paramName : mutRefParams_) {
    const auto found = entryParams_.find(paramName);
    if (found != entryParams_.end()) {
      const RoleScope role(role_, roleSource_, "result", paramName);
      env[paramName] = freshVal(paramName + "_exit", found->second.type);
    }
  }
  if (returnType_.kind != SType::Kind::Unit) {
    const RoleScope role(role_, roleSource_, "result", "result");
    env["result"] = freshVal("result", returnType_);
  }
  const std::map<std::string, SVal> saved = st_.env;
  st_.env = env;
  for (const Transform &transform : def.transforms) {
    if (transform.name != "ensure") {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      if (!parseClause(argument, transform, def.namespacePrefix, clause)) {
        break;
      }
      const SVal term = evalQuiet(clause.expr, nullptr);
      if (failed_ || term.type.kind != SType::Kind::Bool) {
        break;
      }
      checkSat("vacuity-ensure",
               "ensure(" + argument + ")",
               "(not " + term.term + ")",
               clause.line > 0 ? clause.line : def.sourceLine,
               clause.line > 0 ? clause.column : def.sourceColumn);
    }
  }
  st_.env = saved;
}

void Generator::execBlock(const std::vector<Expr> &statements) {
  std::set<std::string> before;
  for (const auto &entry : st_.env) {
    before.insert(entry.first);
  }
  for (const Expr &statement : statements) {
    if (failed_ || st_.dead) {
      break;
    }
    execStatement(statement);
  }
  for (auto it = st_.env.begin(); it != st_.env.end();) {
    it = before.count(it->first) == 0 ? st_.env.erase(it) : std::next(it);
  }
}

void Generator::execStatement(const Expr &statement) {
  currentLine_ = statement.sourceLine > 0 ? statement.sourceLine : currentLine_;
  currentColumn_ = statement.sourceLine > 0 ? statement.sourceColumn : currentColumn_;
  if (!statement.isCall()) {
    fail(&statement, "an expression statement is not supported in a proof: " + describe(statement));
    return;
  }
  if (statement.isBinding) {
    execBinding(statement);
    return;
  }
  const std::string &name = statement.name();
  if (statement.isMethodCall || statement.isFieldAccess) {
    fail(&statement, "this statement is not supported in a proof yet: " + describe(statement));
  } else if (name == "assign" || name == "increment" || name == "decrement") {
    execAssign(statement);
  } else if (name == "if") {
    execIf(statement);
  } else if (name == "pick") {
    execPick(statement);
  } else if (name == "while" || name == "for") {
    execLoop(statement);
  } else if (name == "loop") {
    execCountedLoop(statement);
  } else if (name == "return") {
    execReturn(statement);
  } else if (name == "assert") {
    execAssert(statement);
  } else if (name == "assume") {
    execAssume(statement);
  } else if (name == "check" && isTestProve_) {
    execCheck(statement);
  } else if (name == "block" && statement.args().empty() && statement.hasBodyArguments) {
    execBlock(statement.bodyArguments());
  } else if (findDefinition(name, prefix_) != nullptr) {
    (void)evalCall(statement, nullptr);
  } else {
    fail(&statement, "this statement is not supported in a proof yet: " + describe(statement));
  }
}

void Generator::execBinding(const Expr &statement) {
  SType type;
  bool found = false;
  if (!transformType(statement.transforms(), prefix_, type, found)) {
    fail(&statement, "the type of " + statement.name() + " is not supported in a proof");
    return;
  }
  SVal value;
  if (found && type.kind == SType::Kind::Sum) {
    value = evalConstructSum(statement, type);
    if (failed_) {
      return;
    }
  } else if (!statement.args().empty()) {
    value = eval(statement.args()[0], found ? &type : nullptr);
    if (failed_) {
      return;
    }
    if (found && value.type.kind != type.kind) {
      fail(&statement, "the value of " + statement.name() + " has another type than the binding");
      return;
    }
    if (found && type.kind == SType::Kind::Int &&
        (value.type.width != type.width || value.type.isSigned != type.isSigned)) {
      fail(&statement,
           "the value of " + statement.name() + " has another integer type than the binding");
      return;
    }
  } else if (found) {
    value = zeroVal(statement.name(), type);
  } else {
    fail(&statement, "a binding needs a type or a value: " + statement.name());
    return;
  }
  if (found && !type.refinements.empty()) {
    value.type.refinements = type.refinements;
    checkRefinement(value,
                    "refinement",
                    "binding " + statement.name(),
                    statement.sourceLine,
                    statement.sourceColumn,
                    true);
  }
  st_.env[statement.name()] = defineVal(statement.name(), value);
}

bool Generator::assignTo(const Expr &place, const SVal &value) {
  if (failed_) {
    return false;
  }
  if (place.isName()) {
    const auto found = st_.env.find(place.name());
    if (found == st_.env.end()) {
      fail(&place, "unknown name in a proof: " + place.name());
      return false;
    }
    found->second = defineVal(place.name(), value);
    return true;
  }
  if (place.isCall() && place.name() == "dereference" && place.args().size() == 1) {
    return assignTo(place.args()[0], value);
  }
  if (place.isCall() && place.isFieldAccess && place.args().size() == 1) {
    SVal base = evalQuiet(place.args()[0], nullptr);
    if (failed_ || base.type.kind != SType::Kind::Struct) {
      fail(&place, "cannot assign to " + describe(place));
      return false;
    }
    for (size_t i = 0; i < base.type.fields.size(); ++i) {
      if (base.type.fields[i].first == place.name()) {
        base.parts[i] = value;
        return assignTo(place.args()[0], base);
      }
    }
    fail(&place, "unknown field: " + describe(place));
    return false;
  }
  if (place.isCall() && place.name() == "at" && place.args().size() == 2) {
    SVal base = evalQuiet(place.args()[0], nullptr);
    SType i32;
    i32.kind = SType::Kind::Int;
    const SVal index = eval(place.args()[1], &i32);
    if (failed_ || base.type.kind != SType::Kind::Seq) {
      fail(&place, "cannot assign to " + describe(place));
      return false;
    }
    check("bounds",
          "index of " + describe(place) + " is in bounds",
          inBounds(base, index, place),
          place.sourceLine,
          place.sourceColumn,
          true);
    const std::string position = indexTerm(index, place);
    if (failed_) {
      return false;
    }
    base.term = "(store " + base.term + " " + position + " " + value.term + ")";
    return assignTo(place.args()[0], base);
  }
  fail(&place, "cannot assign to " + describe(place));
  return false;
}

void Generator::execAssign(const Expr &statement) {
  const std::string &name = statement.name();
  if (statement.args().empty() || (name == "assign" && statement.args().size() != 2) ||
      (name != "assign" && statement.args().size() != 1)) {
    fail(&statement, "unsupported assignment: " + describe(statement));
    return;
  }
  const Expr &place = statement.args()[0];
  const SVal current = evalQuiet(place, nullptr);
  if (failed_) {
    return;
  }
  SVal value;
  if (name == "assign") {
    value = eval(statement.args()[1], &current.type);
  } else {
    if (current.type.kind != SType::Kind::Int) {
      fail(&statement, "++ and -- need an integer: " + describe(statement));
      return;
    }
    value = scalar(current.type,
                   std::string(name == "increment" ? "(bvadd " : "(bvsub ") + current.term + " " +
                       bvLiteral(1, current.type.width) + ")");
  }
  if (failed_) {
    return;
  }
  if (value.type.kind != current.type.kind) {
    fail(&statement, "the assigned value has another type: " + describe(statement));
    return;
  }
  if (!current.type.refinements.empty()) {
    value.type.refinements = current.type.refinements;
    checkRefinement(value,
                    "refinement",
                    "assignment to " + describe(place),
                    statement.sourceLine,
                    statement.sourceColumn,
                    true);
  }
  assignTo(place, value);
}

void Generator::execIf(const Expr &statement) {
  if (statement.args().size() != 3) {
    fail(&statement, "unsupported if: " + describe(statement));
    return;
  }
  const SVal condition = eval(statement.args()[0], nullptr);
  if (failed_ || condition.type.kind != SType::Kind::Bool) {
    fail(&statement, "an if needs a bool condition: " + describe(statement));
    return;
  }
  const std::string name = define("c", "Bool", condition.term);
  const State base = st_;
  std::vector<State> arms;
  assume(name);
  execBlock(statement.args()[1].bodyArguments());
  arms.push_back(st_);
  st_ = base;
  assume("(not " + name + ")");
  execBlock(statement.args()[2].bodyArguments());
  arms.push_back(st_);
  if (failed_) {
    return;
  }
  mergeStates(arms);
}

void Generator::execPick(const Expr &statement) {
  if (statement.args().size() != 1 || !statement.hasBodyArguments ||
      statement.bodyArguments().empty()) {
    fail(&statement, "pick requires a sum value and variant arms: " + describe(statement));
    return;
  }
  const SVal subject = eval(statement.args()[0], nullptr);
  if (failed_ || subject.type.kind != SType::Kind::Sum) {
    fail(&statement, "pick subject must be a sum value: " + describe(statement));
    return;
  }
  ensureDatatype(subject.type);
  const std::string subjectTerm = define("pick_s", sortOf(subject.type), subject.term);
  SVal boundSubject = subject;
  boundSubject.term = subjectTerm;
  const State base = st_;
  std::vector<State> arms;
  for (const Expr &arm : statement.bodyArguments()) {
    if (!arm.isCall()) {
      fail(&arm, "pick arms require variant(payload) { ... }: " + describe(arm));
      return;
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
      return;
    }
    std::vector<Expr> singleBody;
    const std::vector<Expr> *armBody = nullptr;
    if (arm.hasBodyArguments) {
      armBody = &arm.bodyArguments();
    } else if (variant->payload == nullptr && arm.args().size() == 1) {
      const Expr &init = arm.args()[0];
      if (init.isCall() && init.name() == "block" && init.hasBodyArguments && init.args().empty()) {
        armBody = &init.bodyArguments();
      } else {
        singleBody.push_back(init);
        armBody = &singleBody;
      }
    }
    if (armBody == nullptr) {
      fail(&arm, "pick arms require variant(payload) { ... }: " + describe(arm));
      return;
    }
    st_ = base;
    assume("((_ is " + sumCtorName(subject.type, variant->name) + ") " + subjectTerm + ")");
    std::string binderName;
    std::optional<SVal> shadowed;
    if (variant->payload != nullptr) {
      if (arm.args().size() != 1 || !arm.args()[0].isName()) {
        fail(&arm, "payload variant arm requires a binder: " + arm.name());
        return;
      }
      binderName = arm.args()[0].name();
      const auto found = st_.env.find(binderName);
      if (found != st_.env.end()) {
        shadowed = found->second;
      }
      st_.env[binderName] = extractSumPayload(boundSubject, *variant);
    }
    execBlock(*armBody);
    if (!binderName.empty()) {
      if (shadowed.has_value()) {
        st_.env[binderName] = *shadowed;
      } else {
        st_.env.erase(binderName);
      }
    }
    arms.push_back(st_);
  }
  if (failed_) {
    return;
  }
  mergeStates(arms);
}

void Generator::execCountedLoop(const Expr &statement) {
  if (statement.args().size() != 2 || !statement.args()[1].isCall() ||
      !statement.args()[1].hasBodyArguments) {
    fail(&statement, "this loop form is not supported in a proof yet: " + describe(statement));
    return;
  }
  SType i32;
  i32.kind = SType::Kind::Int;
  const SVal count = eval(statement.args()[0], &i32);
  if (failed_ || count.type.kind != SType::Kind::Int) {
    fail(&statement, "loop count must be an integer: " + describe(statement.args()[0]));
    return;
  }
  const Expr &body = statement.args()[1];
  const std::string limitTerm = define("loop_n", sortOf(count.type), count.term);
  const std::string zero = bvLiteral(0, count.type.width);
  const std::string one = bvLiteral(1, count.type.width);
  const std::string ltOp = count.type.isSigned ? "bvslt" : "bvult";
  const std::string leOp = count.type.isSigned ? "bvsle" : "bvule";
  const std::string geOp = count.type.isSigned ? "bvsge" : "bvuge";

  // Unroll constant loops directly up to a small cap so no invariant is needed for `loop(3) { ... }`.
  std::optional<uint64_t> constCount;
  if (statement.args()[0].isLiteral()) {
    const int64_t raw = static_cast<int64_t>(statement.args()[0].literalValue());
    if (count.type.isSigned && raw >= 0 && raw <= 64) {
      constCount = static_cast<uint64_t>(raw);
    } else if (!count.type.isSigned && statement.args()[0].literalValue() <= 64) {
      constCount = statement.args()[0].literalValue();
    }
  }
  if (constCount.has_value()) {
    for (uint64_t i = 0; i < *constCount && !failed_ && !st_.dead; ++i) {
      execBlock(body.bodyArguments());
    }
    return;
  }
  if (bounded_) {
    std::vector<State> exits;
    std::string counter = zero;
    for (int round = 0; round <= bound_; ++round) {
      const std::string cond =
          define("c", "Bool", "(" + ltOp + " " + counter + " " + limitTerm + ")");
      const State saved = st_;
      assume("(not " + cond + ")");
      exits.push_back(st_);
      st_ = saved;
      if (round == bound_) {
        break;
      }
      assume(cond);
      execBlock(body.bodyArguments());
      if (failed_) {
        return;
      }
      if (st_.dead) {
        break;
      }
      counter = define("loop_i", sortOf(count.type), "(bvadd " + counter + " " + one + ")");
    }
    mergeStates(exits);
    return;
  }
  // Cut-point encoding for symbolic `loop(n)`: the counter runs from 0 to max(0, n), with built-in termination.
  std::map<std::string, bool> modified;
  collectModified(body, modified);
  havocModified(modified);
  const std::string counter = declare("loop_i", sortOf(count.type));
  assume("(" + geOp + " " + counter + " " + zero + ")");
  if (count.type.isSigned) {
    assume("(or (" + leOp + " " + limitTerm + " " + zero + ") (" + leOp + " " + counter + " " +
           limitTerm + "))");
  } else {
    assume("(" + leOp + " " + counter + " " + limitTerm + ")");
  }
  const State head = st_;
  const std::string cond = define("c", "Bool", "(" + ltOp + " " + counter + " " + limitTerm + ")");
  assume(cond);
  execBlock(body.bodyArguments());
  if (failed_) {
    return;
  }
  st_ = head;
  assume("(not " + cond + ")");
}

void Generator::execReturn(const Expr &statement) {
  SVal value;
  if (!statement.args().empty()) {
    value = eval(statement.args()[0], &returnType_);
    if (failed_) {
      return;
    }
    if (value.type.kind != returnType_.kind) {
      fail(&statement,
           "the returned value has another type than the result: " + describe(statement));
      return;
    }
  }
  checkEnsures(*current_, value, statement.sourceLine, statement.sourceColumn);
  st_.dead = true;
}

void Generator::execAssert(const Expr &statement) {
  if (statement.args().size() != 1) {
    fail(&statement, "assert takes one predicate");
    return;
  }
  const SVal predicate = evalQuiet(statement.args()[0], nullptr);
  if (failed_ || predicate.type.kind != SType::Kind::Bool) {
    fail(&statement, "an assert needs a bool: " + describe(statement));
    return;
  }
  check("assert",
        "assert(" + describe(statement.args()[0]) + ")",
        predicate.term,
        statement.sourceLine,
        statement.sourceColumn);
  assume(predicate.term);
}

void Generator::execAssume(const Expr &statement) {
  if (statement.args().size() != 2 || !statement.args()[0].isStringLiteral()) {
    fail(&statement, "assume takes a reason and a predicate");
    return;
  }
  const SVal predicate = evalQuiet(statement.args()[1], nullptr);
  if (failed_ || predicate.type.kind != SType::Kind::Bool) {
    fail(&statement, "an assume needs a bool: " + describe(statement));
    return;
  }
  const std::string reason = reasonText(statement.args()[0]);
  assumptions_.push_back(reason);
  text_ += "; assumed without proof: " + reason + "\n";
  assume(predicate.term);
}

std::vector<Clause> Generator::loopClauses(const Expr &loop, const std::string &name) {
  std::vector<Clause> clauses;
  for (const Transform &transform : loop.transforms()) {
    if (transform.name != name) {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      Clause clause;
      clause.text = argument;
      if (!parseClause(argument, transform, loop.namespacePrefix(), clause)) {
        return clauses;
      }
      clauses.push_back(std::move(clause));
    }
  }
  return clauses;
}

void Generator::collectModified(const Expr &expr, std::map<std::string, bool> &names) const {
  if (!expr.isCall()) {
    return;
  }
  const std::string &name = expr.name();
  if (!expr.isBinding && !expr.isMethodCall &&
      (name == "assign" || name == "increment" || name == "decrement") && !expr.args().empty()) {
    const std::string root = placeRoot(expr.args().front());
    if (!root.empty()) {
      bool &whole = names[root];
      whole = whole || expr.args().front().isName();
    }
  }
  for (const Expr &arg : expr.args()) {
    collectModified(arg, names);
  }
  for (const Expr &arg : expr.bodyArguments()) {
    collectModified(arg, names);
  }
}

void Generator::havocModified(const std::map<std::string, bool> &names) {
  for (const auto &entry : names) {
    const auto found = st_.env.find(entry.first);
    if (found == st_.env.end()) {
      continue;
    }
    const SType type = found->second.type;
    const RoleScope role(role_, roleSource_, "local", entry.first);
    if (type.kind == SType::Kind::Seq && !entry.second) {
      // Only elements are written: the length stays.
      SVal fresh = found->second;
      fresh.term = declare(entry.first, sortOf(type));
      found->second = fresh;
      continue;
    }
    found->second = freshVal(entry.first, type);
  }
}

void Generator::checkInvariants(const std::vector<Clause> &invariants, const std::string &kind) {
  for (const Clause &clause : invariants) {
    const SVal term = evalQuiet(clause.expr, nullptr);
    if (failed_ || term.type.kind != SType::Kind::Bool) {
      fail(nullptr, "an invariant must be a bool: " + clause.text);
      return;
    }
    check(kind, "invariant(" + clause.text + ")", term.term, clause.line, clause.column);
  }
}

std::string Generator::lexLess(const std::vector<SVal> &after,
                               const std::vector<SVal> &before) const {
  std::string result;
  for (size_t i = after.size(); i-- > 0;) {
    const std::string less = std::string(after[i].type.isSigned ? "(bvslt " : "(bvult ") +
                             after[i].term + " " + before[i].term + ")";
    if (result.empty()) {
      result = less;
    } else {
      result =
          "(or " + less + " (and (= " + after[i].term + " " + before[i].term + ") " + result + "))";
    }
  }
  return result;
}

void Generator::execLoop(const Expr &statement) {
  const bool isFor = statement.name() == "for";
  const size_t expected = isFor ? 4 : 2;
  if (statement.args().size() != expected || !statement.args().back().isCall() ||
      !statement.args().back().hasBodyArguments) {
    fail(&statement, "this loop form is not supported in a proof yet: " + describe(statement));
    return;
  }
  std::set<std::string> before;
  for (const auto &entry : st_.env) {
    before.insert(entry.first);
  }
  const Expr *step = nullptr;
  size_t conditionAt = 0;
  if (isFor) {
    execStatement(statement.args()[0]);
    conditionAt = 1;
    step = &statement.args()[2];
  }
  const Expr &condition = statement.args()[conditionAt];
  const Expr &body = statement.args().back();
  const std::vector<Clause> invariants = loopClauses(statement, "invariant");
  const std::vector<Clause> decreases = loopClauses(statement, "decreases");
  if (!failed_ && !st_.dead) {
    if (bounded_) {
      unrollLoop(condition, step, body, invariants);
    } else {
      cutPointLoop(statement, condition, step, body, invariants, decreases);
    }
  }
  for (auto it = st_.env.begin(); it != st_.env.end();) {
    it = before.count(it->first) == 0 ? st_.env.erase(it) : std::next(it);
  }
}

// Proves a loop by its invariant: the invariant holds when the loop is reached; from any state that satisfies it and
// the condition one iteration restores it and makes the `decreases` terms smaller; the code after the loop starts from
// such a state with the condition false.
void Generator::cutPointLoop(const Expr &loop,
                             const Expr &condition,
                             const Expr *step,
                             const Expr &body,
                             const std::vector<Clause> &invariants,
                             const std::vector<Clause> &decreases) {
  checkInvariants(invariants, "invariant-entry");
  if (decreases.empty()) {
    check("termination",
          "the loop has no decreases clause, so its termination is not proved",
          "false",
          loop.sourceLine,
          loop.sourceColumn);
  }
  std::map<std::string, bool> modified;
  collectModified(condition, modified);
  collectModified(body, modified);
  if (step != nullptr) {
    collectModified(*step, modified);
  }
  havocModified(modified);
  for (const Clause &clause : invariants) {
    const SVal term = evalQuiet(clause.expr, nullptr);
    if (failed_ || term.type.kind != SType::Kind::Bool) {
      fail(nullptr, "an invariant must be a bool: " + clause.text);
      return;
    }
    assume(term.term);
  }
  const State head = st_;
  const SVal test = eval(condition, nullptr);
  if (failed_ || test.type.kind != SType::Kind::Bool) {
    fail(&condition, "a loop condition must be a bool: " + describe(condition));
    return;
  }
  const std::string cond = define("c", "Bool", test.term);
  assume(cond);
  std::vector<SVal> measures;
  for (const Clause &clause : decreases) {
    const SVal measure = evalQuiet(clause.expr, nullptr);
    if (failed_ || measure.type.kind != SType::Kind::Int) {
      fail(nullptr, "a decreases term must be an integer: " + clause.text);
      return;
    }
    measures.push_back(defineVal("measure", measure));
    if (measure.type.isSigned) {
      check("decreases-bounded",
            "decreases(" + clause.text + ") is not negative",
            "(bvsge " + measure.term + " " + bvLiteral(0, measure.type.width) + ")",
            clause.line,
            clause.column);
    }
  }
  execBlock(body.bodyArguments());
  if (!failed_ && !st_.dead) {
    if (step != nullptr) {
      execStatement(*step);
    }
    checkInvariants(invariants, "invariant-preserved");
    if (!measures.empty() && !failed_) {
      std::vector<SVal> after;
      for (const Clause &clause : decreases) {
        after.push_back(evalQuiet(clause.expr, nullptr));
      }
      if (!failed_) {
        check("decreases",
              "the decreases terms get smaller in each iteration",
              lexLess(after, measures),
              decreases.front().line,
              decreases.front().column);
      }
    }
  }
  if (failed_) {
    return;
  }
  st_ = head;
  assume("(not " + cond + ")");
}

// `[prove(bounded(N))]`: the loop is unrolled N times; an execution that needs more iterations is not considered.
void Generator::unrollLoop(const Expr &condition,
                           const Expr *step,
                           const Expr &body,
                           const std::vector<Clause> &invariants) {
  std::vector<State> exits;
  bool reachesEnd = true;
  for (int round = 0; round <= bound_; ++round) {
    checkInvariants(invariants, round == 0 ? "invariant-entry" : "invariant-preserved");
    const SVal test = eval(condition, nullptr);
    if (failed_ || test.type.kind != SType::Kind::Bool) {
      fail(&condition, "a loop condition must be a bool: " + describe(condition));
      return;
    }
    const std::string cond = define("c", "Bool", test.term);
    State exit = st_;
    const State saved = st_;
    st_ = exit;
    assume("(not " + cond + ")");
    exits.push_back(st_);
    st_ = saved;
    if (round == bound_) {
      break;
    }
    assume(cond);
    execBlock(body.bodyArguments());
    if (failed_) {
      return;
    }
    if (st_.dead) {
      reachesEnd = false;
      break;
    }
    if (step != nullptr) {
      execStatement(*step);
    }
  }
  (void)reachesEnd;
  mergeStates(exits);
}

} // namespace primec::prove
