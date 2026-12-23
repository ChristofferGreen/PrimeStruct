#include "ProveGen.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"

#include <algorithm>
#include <cctype>
#include <functional>

namespace primec::prove {

namespace {

bool hasTransform(const std::vector<Transform> &transforms, const std::string &name) {
  return std::any_of(
      transforms.begin(), transforms.end(), [&](const Transform &t) { return t.name == name; });
}

// Splits `vector<i32>` into the name and its template arguments (one level; the arguments are kept as text).
void splitTypeText(const std::string &text, std::string &name, std::vector<std::string> &args) {
  const size_t open = text.find('<');
  if (open == std::string::npos || text.back() != '>') {
    name = text;
    return;
  }
  name = text.substr(0, open);
  int depth = 0;
  std::string current;
  for (size_t i = open + 1; i + 1 < text.size(); ++i) {
    const char c = text[i];
    if (c == '<') {
      ++depth;
    } else if (c == '>') {
      --depth;
    }
    if (c == ',' && depth == 0) {
      args.push_back(current);
      current.clear();
      continue;
    }
    if (c != ' ') {
      current += c;
    }
  }
  args.push_back(current);
}

bool isScalar(const SType &type) {
  return type.kind == SType::Kind::Int || type.kind == SType::Kind::Bool ||
         type.kind == SType::Kind::Enum;
}

std::string sanitizeIdent(const std::string &raw) {
  std::string out;
  for (const char c : raw) {
    out += (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_') ? c : '_';
  }
  return out;
}

void appendDatatypeFields(const std::string &prefix,
                          const SType &type,
                          const std::function<std::string(const SType &)> &sortFn,
                          std::vector<std::pair<std::string, std::string>> &out) {
  switch (type.kind) {
  case SType::Kind::Struct:
    for (const auto &field : type.fields) {
      appendDatatypeFields(prefix + "_" + field.first, field.second, sortFn, out);
    }
    break;
  case SType::Kind::Seq:
    out.emplace_back(prefix + "_arr", sortFn(type));
    out.emplace_back(prefix + "_len", "(_ BitVec 32)");
    break;
  case SType::Kind::Unit:
    break;
  default:
    out.emplace_back(prefix, sortFn(type));
    break;
  }
}

void appendPayloadTerms(const SVal &val, std::vector<std::string> &out) {
  switch (val.type.kind) {
  case SType::Kind::Struct:
    for (const SVal &part : val.parts) {
      appendPayloadTerms(part, out);
    }
    break;
  case SType::Kind::Seq:
    out.push_back(val.term);
    out.push_back(val.len);
    break;
  case SType::Kind::Unit:
    break;
  default:
    out.push_back(val.term);
    break;
  }
}

SVal buildPayloadFromAccessors(const std::string &sumTerm,
                               const std::string &prefix,
                               const SType &type) {
  SVal val;
  val.type = type;
  switch (type.kind) {
  case SType::Kind::Struct:
    for (const auto &field : type.fields) {
      val.parts.push_back(
          buildPayloadFromAccessors(sumTerm, prefix + "_" + field.first, field.second));
    }
    return val;
  case SType::Kind::Seq:
    val.term = "(" + prefix + "_arr " + sumTerm + ")";
    val.len = "(" + prefix + "_len " + sumTerm + ")";
    return val;
  case SType::Kind::Unit:
    return val;
  default:
    val.term = "(" + prefix + " " + sumTerm + ")";
    return val;
  }
}

// The words SMT-LIB or a solver reads as syntax.
bool isReservedSymbol(const std::string &name) {
  static const std::set<std::string> Reserved = {"and",
                                                 "or",
                                                 "not",
                                                 "ite",
                                                 "select",
                                                 "store",
                                                 "true",
                                                 "false",
                                                 "let",
                                                 "forall",
                                                 "exists",
                                                 "assert",
                                                 "distinct",
                                                 "xor",
                                                 "as",
                                                 "const",
                                                 "declare",
                                                 "define"};
  return Reserved.count(name) != 0 || name.rfind("bv", 0) == 0;
}

} // namespace

Generator::Generator(const std::vector<Definition> &definitions, const ProveSettings &settings)
    : definitions_(definitions), settings_(settings) {
  for (const Definition &def : definitions_) {
    byPath_[def.fullPath] = &def;
  }
}

const Definition *Generator::findDefinition(const std::string &name,
                                            const std::string &prefix) const {
  if (!name.empty() && name.front() == '/') {
    const auto found = byPath_.find(name);
    return found == byPath_.end() ? nullptr : found->second;
  }
  std::string scope = prefix;
  for (;;) {
    const auto found = byPath_.find(scope + "/" + name);
    if (found != byPath_.end()) {
      return found->second;
    }
    if (scope.empty()) {
      return nullptr;
    }
    const size_t slash = scope.rfind('/');
    scope = slash == std::string::npos ? std::string() : scope.substr(0, slash);
  }
}

const Definition *Generator::enclosingStructOf(const Definition &def) const {
  if (hasTransform(def.transforms, "static")) {
    return nullptr;
  }
  const size_t parentEnd = def.fullPath.rfind('/');
  if (parentEnd == std::string::npos || parentEnd == 0) {
    return nullptr;
  }
  const Definition *parent = findDefinition(def.fullPath.substr(0, parentEnd), "");
  if (parent != nullptr && hasTransform(parent->transforms, "struct")) {
    return parent;
  }
  return nullptr;
}

bool Generator::resolveType(const std::string &rawName,
                            const std::vector<std::string> &rawArgs,
                            const std::string &prefix,
                            SType &out) {
  std::string name = rawName;
  std::vector<std::string> args = rawArgs;
  if (args.empty()) {
    splitTypeText(rawName, name, args);
  }
  static const std::map<std::string, std::pair<int, bool>> Ints = {{"i8", {8, true}},
                                                                   {"i16", {16, true}},
                                                                   {"i32", {32, true}},
                                                                   {"i64", {64, true}},
                                                                   {"int", {32, true}},
                                                                   {"u8", {8, false}},
                                                                   {"u16", {16, false}},
                                                                   {"u32", {32, false}},
                                                                   {"u64", {64, false}}};
  const auto integer = Ints.find(name);
  if (integer != Ints.end() && args.empty()) {
    out = SType{};
    out.kind = SType::Kind::Int;
    out.width = integer->second.first;
    out.isSigned = integer->second.second;
    return true;
  }
  if (name == "bool" && args.empty()) {
    out = SType{};
    out.kind = SType::Kind::Bool;
    return true;
  }
  if (name == "void" && args.empty()) {
    out = SType{};
    return true;
  }
  if (name == "Reference" && args.size() == 1) {
    return resolveType(args[0], {}, prefix, out);
  }
  if ((name == "vector" || name == "array") && args.size() == 1) {
    SType elem;
    if (!resolveType(args[0], {}, prefix, elem) || !isScalar(elem)) {
      return false;
    }
    out = SType{};
    out.kind = SType::Kind::Seq;
    out.elem = std::make_shared<const SType>(elem);
    return true;
  }
  if (!args.empty()) {
    return false;
  }
  const Definition *def = findDefinition(name, prefix);
  if (def == nullptr) {
    return false;
  }
  if (isRefinementAlias(*def)) {
    return resolveRefinementType(*def, out);
  }
  if (hasTransform(def->transforms, "enum")) {
    out = SType{};
    out.kind = SType::Kind::Enum;
    out.name = def->fullPath;
    out.enumCount = static_cast<int>(def->statements.size());
    return out.enumCount > 0;
  }
  if (hasTransform(def->transforms, "struct")) {
    out = SType{};
    out.kind = SType::Kind::Struct;
    out.name = def->fullPath;
    for (const Expr &field : def->statements) {
      if (!field.isBinding) {
        continue;
      }
      SType fieldType;
      bool found = false;
      if (!transformType(field.transforms(), def->namespacePrefix, fieldType, found) || !found) {
        return false;
      }
      out.fields.emplace_back(field.name(), fieldType);
    }
    return true;
  }
  if (hasTransform(def->transforms, "sum")) {
    out = SType{};
    out.kind = SType::Kind::Sum;
    out.name = def->fullPath;
    for (const Expr &stmt : def->statements) {
      if (stmt.isBinding && stmt.transforms().size() == 1) {
        SType payloadType;
        const Transform &payload = stmt.transforms().front();
        if (!resolveType(payload.name, payload.templateArgs, def->namespacePrefix, payloadType)) {
          return false;
        }
        out.variants.push_back(
            SumVariantType{stmt.name(), std::make_shared<const SType>(payloadType)});
      } else if (stmt.kind() == Expr::Kind::Name && !stmt.isBinding && stmt.args().empty()) {
        out.variants.push_back(SumVariantType{stmt.name(), nullptr});
      } else if (stmt.isCall() && !stmt.isBinding && stmt.args().empty() &&
                 stmt.transforms().empty()) {
        out.variants.push_back(SumVariantType{stmt.name(), nullptr});
      } else {
        return false;
      }
    }
    return !out.variants.empty();
  }
  return false;
}

// The type a binding's transforms name. `found` is false when none does (an inferred binding); false is returned for a
// transform that looks like a type and is not one this prover has.
bool Generator::transformType(const std::vector<Transform> &transforms,
                              const std::string &prefix,
                              SType &out,
                              bool &found,
                              bool lenient) {
  static const std::set<std::string> Modifiers = {
      "mut",      "ghost",        "public", "private",      "static",    "copy",
      "move",     "unsafe",       "pure",   "prove",        "require",   "ensure",
      "modifies", "lemma",        "where",  "invariant",    "test",      "effects",
      "return",   "shared_scope", "auto",   "capabilities", "visibility"};
  found = false;
  for (const Transform &transform : transforms) {
    if (Modifiers.count(transform.name) != 0) {
      continue;
    }
    if (lenient) {
      // A definition carries attributes that are not types (`inline`, `capabilities(...)`): skip what is no type.
      if (resolveType(transform.name, transform.templateArgs, prefix, out)) {
        found = true;
        return true;
      }
      continue;
    }
    found = true;
    return resolveType(transform.name, transform.templateArgs, prefix, out);
  }
  return true;
}

std::string Generator::sumDatatypeName(const SType &type) const {
  std::string name = sanitizeIdent(type.name);
  if (!name.empty() && name.front() == '_') {
    name.erase(name.begin());
  }
  return "dt_" + name;
}

std::string Generator::sumCtorName(const SType &type, const std::string &variant) const {
  return sumDatatypeName(type) + "_" + sanitizeIdent(variant);
}

std::string Generator::sumAccessorName(const SType &type,
                                       const std::string &variant,
                                       const std::string &suffix) const {
  return sumCtorName(type, variant) + (suffix.empty() ? "_payload" : suffix);
}

void Generator::ensureDatatype(const SType &type) {
  if (type.kind != SType::Kind::Sum) {
    return;
  }
  const std::string dtName = sumDatatypeName(type);
  if (!declaredDatatypes_.insert(dtName).second) {
    return;
  }
  std::function<void(const SType &)> ensureNested = [&](const SType &t) {
    if (t.kind == SType::Kind::Sum) {
      ensureDatatype(t);
    } else if (t.kind == SType::Kind::Struct) {
      for (const auto &field : t.fields) {
        ensureNested(field.second);
      }
    }
  };
  for (const SumVariantType &variant : type.variants) {
    if (variant.payload != nullptr) {
      ensureNested(*variant.payload);
    }
  }
  auto sortFn = [this](const SType &t) { return sortOf(t); };
  std::string decl = "(declare-datatype " + dtName + " (";
  for (const SumVariantType &variant : type.variants) {
    decl += " (" + sumCtorName(type, variant.name);
    if (variant.payload != nullptr) {
      std::vector<std::pair<std::string, std::string>> fields;
      appendDatatypeFields(
          sumAccessorName(type, variant.name, ""), *variant.payload, sortFn, fields);
      for (const auto &field : fields) {
        decl += " (" + field.first + " " + field.second + ")";
      }
    }
    decl += ")";
  }
  decl += " ))\n";
  text_ += decl;
}

SVal Generator::extractSumPayload(const SVal &sumVal, const SumVariantType &variant) {
  if (variant.payload == nullptr) {
    return SVal{};
  }
  return buildPayloadFromAccessors(
      sumVal.term, sumAccessorName(sumVal.type, variant.name, ""), *variant.payload);
}

SVal Generator::buildSumValue(const SType &type,
                              const SumVariantType &variant,
                              const SVal *payload) {
  ensureDatatype(type);
  const std::string ctor = sumCtorName(type, variant.name);
  if (variant.payload == nullptr || payload == nullptr) {
    return scalar(type, ctor);
  }
  std::vector<std::string> args;
  appendPayloadTerms(*payload, args);
  if (args.empty()) {
    return scalar(type, ctor);
  }
  std::string term = "(" + ctor;
  for (const std::string &arg : args) {
    term += " " + arg;
  }
  term += ")";
  return scalar(type, term);
}

std::string Generator::sortOf(const SType &type) const {
  switch (type.kind) {
  case SType::Kind::Bool:
    return "Bool";
  case SType::Kind::Int:
    return "(_ BitVec " + std::to_string(type.width) + ")";
  case SType::Kind::Enum:
    return "(_ BitVec 32)";
  case SType::Kind::Sum:
    return sumDatatypeName(type);
  case SType::Kind::Seq:
    return "(Array (_ BitVec 32) " + sortOf(*type.elem) + ")";
  default:
    return "Bool";
  }
}

std::string Generator::bvLiteral(uint64_t value, int width) const {
  const uint64_t mask = width >= 64 ? ~uint64_t{0} : ((uint64_t{1} << width) - 1);
  return "(_ bv" + std::to_string(value & mask) + " " + std::to_string(width) + ")";
}

SVal Generator::scalar(const SType &type, std::string term) const {
  SVal value;
  value.type = type;
  value.term = std::move(term);
  return value;
}

SVal Generator::boolVal(std::string term) const {
  SType type;
  type.kind = SType::Kind::Bool;
  return scalar(type, std::move(term));
}

std::string Generator::uniqueName(const std::string &rawBase) {
  std::string base;
  for (const char c : rawBase) {
    base += (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_') ? c : '_';
  }
  if (base.empty() || std::isdigit(static_cast<unsigned char>(base.front())) != 0 ||
      isReservedSymbol(base)) {
    base = "v_" + base;
  }
  if (usedNames_.insert(base).second) {
    return base;
  }
  int &count = nameCounts_[base];
  for (;;) {
    ++count;
    const std::string candidate = base + "_" + std::to_string(count);
    if (usedNames_.insert(candidate).second) {
      return candidate;
    }
  }
}

std::string Generator::declare(const std::string &base, const std::string &sort) {
  const std::string name = uniqueName(base);
  text_ += "(declare-const " + name + " " + sort + ")\n";
  symbols_.push_back(ProveSymbol{name, role_, roleSource_, sort});
  declaredNames_.insert(name);
  return name;
}

std::string
Generator::define(const std::string &base, const std::string &sort, const std::string &term) {
  const bool atom = term.find(' ') == std::string::npos && term.find('(') == std::string::npos;
  const bool literal =
      term.rfind("(_ bv", 0) == 0 && std::count(term.begin(), term.end(), '(') == 1;
  if (atom || literal) {
    return term;
  }
  const std::string name = uniqueName(base);
  text_ += "(define-fun " + name + " () " + sort + " " + term + ")\n";
  defs_[name] = term;
  return name;
}

std::set<std::string> Generator::reachable(const std::string &term) {
  std::set<std::string> found;
  const std::set<std::string> &declared = declaredNames_;
  std::string token;
  auto flush = [&]() {
    if (token.empty()) {
      return;
    }
    if (declared.count(token) != 0) {
      found.insert(token);
    } else if (defs_.count(token) != 0) {
      const auto memo = reach_.find(token);
      if (memo == reach_.end()) {
        reach_[token] = std::set<std::string>();
        std::set<std::string> inner = reachable(defs_[token]);
        reach_[token] = inner;
        found.insert(inner.begin(), inner.end());
      } else {
        found.insert(memo->second.begin(), memo->second.end());
      }
    }
    token.clear();
  };
  for (const char c : term) {
    if (c == ' ' || c == '(' || c == ')' || c == '\n') {
      flush();
    } else {
      token += c;
    }
  }
  flush();
  return found;
}

std::vector<std::string> Generator::reachableSorted(const std::string &term) {
  const std::set<std::string> found = reachable(term);
  return std::vector<std::string>(found.begin(), found.end());
}

ProveTerm Generator::termOf(const SVal &value) const {
  ProveTerm out;
  out.term = value.term;
  out.len = value.len;
  for (const SVal &part : value.parts) {
    out.parts.push_back(termOf(part));
  }
  return out;
}

SVal Generator::freshVal(const std::string &base, const SType &type) {
  SVal value;
  value.type = type;
  switch (type.kind) {
  case SType::Kind::Struct:
    for (const auto &field : type.fields) {
      value.parts.push_back(freshVal(base + "_" + field.first, field.second));
    }
    return value;
  case SType::Kind::Seq:
    value.term = declare(base, sortOf(type));
    value.len = declare(base + "_len", "(_ BitVec 32)");
    text_ += "(assert (bvsge " + value.len + " " + bvLiteral(0, 32) + "))\n";
    return value;
  case SType::Kind::Enum:
    value.term = declare(base, sortOf(type));
    text_ += "(assert (bvult " + value.term + " " +
             bvLiteral(static_cast<uint64_t>(type.enumCount), 32) + "))\n";
    return value;
  case SType::Kind::Sum:
    ensureDatatype(type);
    value.term = declare(base, sortOf(type));
    return value;
  case SType::Kind::Unit:
    return value;
  default:
    value.term = declare(base, sortOf(type));
    return value;
  }
}

SVal Generator::defineVal(const std::string &base, const SVal &input) {
  SVal value = input;
  switch (input.type.kind) {
  case SType::Kind::Struct:
    for (size_t i = 0; i < value.parts.size(); ++i) {
      value.parts[i] = defineVal(base + "_" + input.type.fields[i].first, input.parts[i]);
    }
    return value;
  case SType::Kind::Seq:
    value.term = define(base, sortOf(input.type), input.term);
    value.len = define(base + "_len", "(_ BitVec 32)", input.len);
    return value;
  case SType::Kind::Unit:
    return value;
  default:
    value.term = define(base, sortOf(input.type), input.term);
    return value;
  }
}

SVal Generator::zeroVal(const std::string &base, const SType &type) {
  SVal value;
  value.type = type;
  switch (type.kind) {
  case SType::Kind::Bool:
    value.term = "false";
    return value;
  case SType::Kind::Int:
    value.term = bvLiteral(0, type.width);
    return value;
  case SType::Kind::Enum:
    value.term = bvLiteral(0, 32);
    return value;
  case SType::Kind::Struct:
    for (const auto &field : type.fields) {
      value.parts.push_back(zeroVal(base + "_" + field.first, field.second));
    }
    return value;
  case SType::Kind::Seq:
    value.term = declare(base, sortOf(type));
    value.len = bvLiteral(0, 32);
    return value;
  case SType::Kind::Sum:
    if (!type.variants.empty() && type.variants.front().payload == nullptr) {
      return buildSumValue(type, type.variants.front(), nullptr);
    }
    return value;
  default:
    return value;
  }
}

void Generator::failAt(int line, int column, const std::string &message) {
  if (failed_) {
    return;
  }
  failed_ = true;
  ProveObligation obligation;
  obligation.kind = "unsupported";
  obligation.description = message;
  obligation.line = line;
  obligation.column = column;
  obligation.unsupported = true;
  obligations_.push_back(std::move(obligation));
}

void Generator::fail(const Expr *at, const std::string &message) {
  if (at != nullptr && at->sourceLine > 0) {
    failAt(at->sourceLine, at->sourceColumn, message);
  } else {
    failAt(currentLine_, currentColumn_, message);
  }
}

std::string Generator::conjoin(const std::string &a, const std::string &b) {
  if (a == "true") {
    return b;
  }
  if (b == "true") {
    return a;
  }
  return "(and " + a + " " + b + ")";
}

void Generator::assume(const std::string &term) {
  if (term == "true" || st_.dead) {
    return;
  }
  if (term == "false") {
    st_.pc = "false";
    return;
  }
  st_.pc = define("pc", "Bool", conjoin(st_.pc, term));
}

void Generator::check(const std::string &kind,
                      const std::string &description,
                      const std::string &goal,
                      int line,
                      int column,
                      bool thenAssume) {
  if (st_.dead || failed_ || st_.pc == "false" || inPredicate_ > 0) {
    return;
  }
  ProveObligation obligation;
  obligation.kind = kind;
  obligation.description = description;
  obligation.line = line;
  obligation.column = column;
  if (goal == "true") {
    return;
  }
  obligation.number = solverChecks_ + 1;
  obligation.goalSymbols = reachableSorted(goal);
  {
    std::string context = st_.pc;
    for (const std::string &guard : guards_) {
      context += " " + guard;
    }
    obligation.contextSymbols = reachableSorted(context);
  }
  obligations_.push_back(obligation);
  std::string comment = description;
  std::replace(comment.begin(), comment.end(), '\n', ' ');
  text_ += "; obligation " + std::to_string(++solverChecks_) + " (" + kind + "): " + comment + "\n";
  text_ += "(push 1)\n";
  if (st_.pc != "true") {
    text_ += "(assert " + st_.pc + ")\n";
  }
  for (const std::string &guard : guards_) {
    text_ += "(assert " + guard + ")\n";
  }
  text_ += "(assert (not " + goal + "))\n(check-sat)\n(pop 1)\n";
  if (thenAssume) {
    std::string fact = goal;
    if (!guards_.empty()) {
      std::string guard = guards_.front();
      for (size_t i = 1; i < guards_.size(); ++i) {
        guard = "(and " + guard + " " + guards_[i] + ")";
      }
      fact = "(=> " + guard + " " + goal + ")";
    }
    assume(fact);
  }
}

std::string Generator::describe(const Expr &expr) const {
  switch (expr.kind()) {
  case Expr::Kind::Literal:
    return expr.isUnsigned ? std::to_string(expr.literalValue())
                           : std::to_string(static_cast<int64_t>(expr.literalValue()));
  case Expr::Kind::BoolLiteral:
    return expr.boolValue ? "true" : "false";
  case Expr::Kind::Name:
    return expr.name();
  case Expr::Kind::Call:
    break;
  default:
    return "?";
  }
  std::string out;
  if (expr.isFieldAccess && !expr.args().empty()) {
    return describe(expr.args().front()) + "." + expr.name();
  }
  out += expr.name();
  out += "(";
  for (size_t i = 0; i < expr.args().size(); ++i) {
    out += (i > 0 ? ", " : "") + describe(expr.args()[i]);
  }
  out += ")";
  return out;
}

bool Generator::parseClause(const std::string &text,
                            const Transform &at,
                            const std::string &prefix,
                            Clause &out) {
  Lexer lexer(text);
  Parser parser(lexer.tokenize());
  std::string error;
  if (!parser.parseExpression(out.expr, prefix, error)) {
    failAt(at.sourceLine, at.sourceColumn, "cannot read the contract text: " + text);
    return false;
  }
  out.text = text;
  out.line = at.sourceLine;
  out.column = at.sourceColumn;
  return true;
}

SVal Generator::mergeVals(const std::vector<std::pair<std::string, const SVal *>> &choices,
                          const std::string &base) {
  const SVal &first = *choices.front().second;
  SVal merged = first;
  switch (first.type.kind) {
  case SType::Kind::Struct:
    for (size_t part = 0; part < first.parts.size(); ++part) {
      std::vector<std::pair<std::string, const SVal *>> sub;
      for (const auto &choice : choices) {
        sub.emplace_back(choice.first, &choice.second->parts[part]);
      }
      merged.parts[part] = mergeVals(sub, base + "_" + first.type.fields[part].first);
    }
    return merged;
  case SType::Kind::Unit:
    return merged;
  default:
    break;
  }
  const auto fold = [&](auto field, const std::string &sort, const std::string &base) {
    bool same = true;
    for (const auto &choice : choices) {
      same = same && (choice.second->*field) == (first.*field);
    }
    if (same) {
      return first.*field;
    }
    std::string term = choices.back().second->*field;
    for (size_t i = choices.size() - 1; i-- > 0;) {
      term = "(ite " + choices[i].first + " " + (choices[i].second->*field) + " " + term + ")";
    }
    return define(base, sort, term);
  };
  merged.term = fold(&SVal::term, sortOf(first.type), base);
  if (first.type.kind == SType::Kind::Seq) {
    merged.len = fold(&SVal::len, "(_ BitVec 32)", base + "_len");
  }
  return merged;
}

// Joins the states that fall through to one point (the arms of an `if`, the exits of an unrolled loop): a variable takes
// the value of the arm whose facts hold, and the facts are the arms' alternatives.
void Generator::mergeStates(std::vector<State> &states) {
  states.erase(std::remove_if(states.begin(), states.end(), [](const State &s) { return s.dead; }),
               states.end());
  if (states.empty()) {
    st_.dead = true;
    return;
  }
  if (states.size() == 1) {
    st_ = states.front();
    return;
  }
  State merged;
  for (const auto &entry : states.front().env) {
    std::vector<std::pair<std::string, const SVal *>> choices;
    bool everywhere = true;
    for (const State &state : states) {
      const auto found = state.env.find(entry.first);
      if (found == state.env.end()) {
        everywhere = false;
        break;
      }
      choices.emplace_back(state.pc, &found->second);
    }
    if (everywhere) {
      merged.env[entry.first] = mergeVals(choices, entry.first);
    }
  }
  std::string any = states.front().pc;
  for (size_t i = 1; i < states.size(); ++i) {
    any = "(or " + any + " " + states[i].pc + ")";
  }
  merged.pc = define("pc", "Bool", any);
  st_ = std::move(merged);
}

const Transform *Generator::proveTransformOf(const Definition &def) const {
  for (const Transform &transform : def.transforms) {
    if (transform.name == "prove") {
      return &transform;
    }
  }
  std::string scope = def.fullPath;
  for (size_t slash = scope.rfind('/'); slash != std::string::npos && slash > 0;
       slash = scope.rfind('/')) {
    scope = scope.substr(0, slash);
    const auto found = byPath_.find(scope);
    if (found == byPath_.end() || !hasTransform(found->second->transforms, "namespace")) {
      continue;
    }
    for (const Transform &transform : found->second->transforms) {
      if (transform.name == "prove") {
        return &transform;
      }
    }
  }
  return nullptr;
}

ProveScript Generator::generate(const Definition &def) {
  current_ = &def;
  prefix_ = def.namespacePrefix;
  bounded_ = false;
  bound_ = 0;
  currentDecreases_.clear();
  entryMeasures_.clear();
  declaredDatatypes_.clear();
  failed_ = false;
  st_ = State{};
  entryParams_.clear();
  entryPc_ = "true";
  guards_.clear();
  nameCounts_.clear();
  usedNames_.clear();
  inPredicate_ = 0;
  inOld_ = 0;
  oldEnv_ = nullptr;
  quantifierVars_.clear();
  mutRefParams_.clear();
  hasModifies_ = false;
  modifies_.clear();
  isTestProve_ = false;
  text_.clear();
  symbols_.clear();
  declaredNames_.clear();
  defs_.clear();
  reach_.clear();
  role_ = "other";
  roleSource_.clear();
  obligations_.clear();
  assumptions_.clear();
  solverChecks_ = 0;
  currentLine_ = def.sourceLine;
  currentColumn_ = def.sourceColumn;
  text_ += "; primec --prove: " + def.fullPath + "\n";
  text_ += "(set-logic ALL)\n";
  text_ += "(set-option :rlimit " + std::to_string(settings_.rlimit) + ")\n";
  run(def);
  ProveScript script;
  script.path = def.fullPath;
  script.bounded = bounded_;
  script.bound = bound_;
  script.text = text_;
  script.obligations = obligations_;
  script.assumptions = assumptions_;
  script.symbols = symbols_;
  if (const auto selfParam = entryParams_.find("this"); selfParam != entryParams_.end()) {
    script.parameters.push_back(ProveParameter{"this", termOf(selfParam->second)});
  }
  for (const Expr &parameter : def.parameters) {
    const auto found = entryParams_.find(parameter.name());
    if (found != entryParams_.end()) {
      script.parameters.push_back(ProveParameter{parameter.name(), termOf(found->second)});
    }
  }
  return script;
}

} // namespace primec::prove

namespace primec {

std::vector<std::string> proveTargetPaths(const std::vector<Definition> &definitions) {
  prove::Generator generator(definitions, ProveSettings{});
  std::vector<std::string> paths;
  for (const Definition &def : definitions) {
    const auto has = [&](const char *name) {
      return std::any_of(def.transforms.begin(), def.transforms.end(), [&](const Transform &t) {
        return t.name == name;
      });
    };
    if (has("namespace") || has("struct") || has("enum") || has("sum") ||
        (has("test") && !has("prove")) || has("extern") || def.isGeneratedLambdaClosure ||
        generator.proveTransformOf(def) == nullptr) {
      continue;
    }
    paths.push_back(def.fullPath);
  }
  std::sort(paths.begin(), paths.end());
  paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
  return paths;
}

std::vector<ProveScript> generateProveScripts(const std::vector<Definition> &definitions,
                                              const std::vector<std::string> &targets,
                                              const ProveSettings &settings) {
  std::vector<std::string> sorted = targets;
  std::sort(sorted.begin(), sorted.end());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
  std::vector<ProveScript> scripts;
  prove::Generator generator(definitions, settings);
  for (const std::string &path : sorted) {
    for (const Definition &def : definitions) {
      if (def.fullPath == path) {
        scripts.push_back(generator.generate(def));
        break;
      }
    }
  }
  return scripts;
}

} // namespace primec
