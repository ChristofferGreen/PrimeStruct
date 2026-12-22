#include "ProveModel.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <sstream>

namespace primec::prove {

namespace {

struct Sx {
  bool isList = false;
  std::string atom;
  std::vector<Sx> items;
};

class Reader {
public:
  explicit Reader(const std::string &text) : text_(text) {
  }

  std::vector<Sx> readAll() {
    std::vector<Sx> out;
    for (;;) {
      skipSpace();
      if (pos_ >= text_.size()) {
        return out;
      }
      Sx value;
      if (!read(value)) {
        return out;
      }
      out.push_back(std::move(value));
    }
  }

private:
  void skipSpace() {
    while (pos_ < text_.size()) {
      if (std::isspace(static_cast<unsigned char>(text_[pos_])) != 0) {
        ++pos_;
      } else if (text_[pos_] == ';') {
        while (pos_ < text_.size() && text_[pos_] != '\n') {
          ++pos_;
        }
      } else {
        return;
      }
    }
  }

  bool read(Sx &out) {
    skipSpace();
    if (pos_ >= text_.size()) {
      return false;
    }
    if (text_[pos_] == '(') {
      ++pos_;
      out.isList = true;
      for (;;) {
        skipSpace();
        if (pos_ >= text_.size()) {
          return false;
        }
        if (text_[pos_] == ')') {
          ++pos_;
          return true;
        }
        Sx item;
        if (!read(item)) {
          return false;
        }
        out.items.push_back(std::move(item));
      }
    }
    if (text_[pos_] == ')') {
      ++pos_;
      return false;
    }
    if (text_[pos_] == '"') {
      size_t end = pos_ + 1;
      while (end < text_.size() && !(text_[end] == '"' && (end + 1 >= text_.size() || text_[end + 1] != '"'))) {
        end += text_[end] == '"' ? 2 : 1;
      }
      out.atom = text_.substr(pos_, end + 1 - pos_);
      pos_ = std::min(end + 1, text_.size());
      return true;
    }
    if (text_[pos_] == '|') {
      const size_t end = text_.find('|', pos_ + 1);
      out.atom = text_.substr(pos_ + 1, (end == std::string::npos ? text_.size() : end) - pos_ - 1);
      pos_ = end == std::string::npos ? text_.size() : end + 1;
      return true;
    }
    const size_t begin = pos_;
    while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_])) == 0 && text_[pos_] != '(' &&
           text_[pos_] != ')') {
      ++pos_;
    }
    out.atom = text_.substr(begin, pos_ - begin);
    return true;
  }

  const std::string &text_;
  size_t pos_ = 0;
};

bool isAtom(const Sx &node, const char *text) {
  return !node.isList && node.atom == text;
}

std::string render(const Sx &node, size_t limit = 80) {
  std::string text;
  if (!node.isList) {
    text = node.atom;
  } else {
    text = "(";
    for (size_t i = 0; i < node.items.size(); ++i) {
      text += (i == 0 ? "" : " ") + render(node.items[i], limit);
    }
    text += ")";
  }
  return text.size() > limit ? text.substr(0, limit) + "..." : text;
}

struct Function {
  std::vector<std::string> parameters;
  const Sx *body = nullptr;
};

class Evaluator {
public:
  explicit Evaluator(const std::map<std::string, Function> &functions) : functions_(functions) {
  }

  bool eval(const Sx &node, ModelValue &out, std::string &problem, int depth = 0) {
    if (depth > 64) {
      problem = "a form nested too deeply";
      return false;
    }
    if (!node.isList) {
      return evalAtom(node, out, problem, depth);
    }
    const std::vector<Sx> &items = node.items;
    if (items.empty()) {
      problem = "()";
      return false;
    }
    if (isAtom(items[0], "_") && items.size() == 3 && items[1].atom.rfind("bv", 0) == 0) {
      return bitVector(items[1].atom.substr(2), items[2].atom, out, problem);
    }
    if (isAtom(items[0], "_") && items.size() == 3 && isAtom(items[1], "as-array")) {
      return evalFunctionArray(items[2].atom, out, problem, depth);
    }
    if (isAtom(items[0], "store") && items.size() == 4) {
      ModelValue array;
      ModelValue index;
      ModelValue value;
      if (!eval(items[1], array, problem, depth + 1) || !eval(items[2], index, problem, depth + 1) ||
          !eval(items[3], value, problem, depth + 1)) {
        return false;
      }
      if (array.kind != ModelValue::Kind::Array) {
        problem = render(node);
        return false;
      }
      array.entries[index.bits] = value.bits;
      array.elemWidth = value.width;
      out = array;
      return true;
    }
    if (items[0].isList && items[0].items.size() == 3 && isAtom(items[0].items[0], "as") &&
        isAtom(items[0].items[1], "const") && items.size() == 2) {
      ModelValue value;
      if (!eval(items[1], value, problem, depth + 1)) {
        return false;
      }
      out = ModelValue{};
      out.kind = ModelValue::Kind::Array;
      out.fallback = value.bits;
      out.elemWidth = value.width;
      return true;
    }
    if (isAtom(items[0], "lambda") && items.size() == 3 && items[1].isList && items[1].items.size() == 1 &&
        items[1].items[0].isList && !items[1].items[0].items.empty()) {
      return evalArrayBody(items[1].items[0].items[0].atom, items[2], out, problem, depth);
    }
    if (isAtom(items[0], "let") && items.size() == 3 && items[1].isList) {
      for (const Sx &binding : items[1].items) {
        if (!binding.isList || binding.items.size() != 2) {
          problem = render(node);
          return false;
        }
        locals_[binding.items[0].atom] = &binding.items[1];
      }
      return eval(items[2], out, problem, depth + 1);
    }
    problem = render(node);
    return false;
  }

private:
  bool bitVector(const std::string &digits, const std::string &widthText, ModelValue &out, std::string &problem) {
    if (digits.empty() || widthText.empty()) {
      problem = "(_ bv" + digits + " " + widthText + ")";
      return false;
    }
    const int width = std::atoi(widthText.c_str());
    if (width <= 0 || width > 64 || digits.find_first_not_of("0123456789") != std::string::npos) {
      problem = "(_ bv" + digits + " " + widthText + ")";
      return false;
    }
    out = ModelValue{};
    out.width = width;
    out.bits = std::strtoull(digits.c_str(), nullptr, 10);
    return true;
  }

  bool evalAtom(const Sx &node, ModelValue &out, std::string &problem, int depth) {
    const std::string &text = node.atom;
    out = ModelValue{};
    if (text == "true" || text == "false") {
      out.isBool = true;
      out.bits = text == "true" ? 1 : 0;
      return true;
    }
    if (text.size() > 2 && (text.rfind("#x", 0) == 0 || text.rfind("#b", 0) == 0)) {
      const bool hex = text[1] == 'x';
      const std::string digits = text.substr(2);
      const int width = static_cast<int>(digits.size()) * (hex ? 4 : 1);
      if (width > 64 || digits.find_first_not_of(hex ? "0123456789abcdefABCDEF" : "01") != std::string::npos) {
        problem = text;
        return false;
      }
      out.width = width;
      out.bits = std::strtoull(digits.c_str(), nullptr, hex ? 16 : 2);
      return true;
    }
    const auto local = locals_.find(text);
    if (local != locals_.end()) {
      return eval(*local->second, out, problem, depth + 1);
    }
    const auto function = functions_.find(text);
    if (function != functions_.end() && function->second.parameters.empty() && function->second.body != nullptr) {
      return eval(*function->second.body, out, problem, depth + 1);
    }
    problem = text;
    return false;
  }

  // `(_ as-array k!0)`: the array of the function `k!0`.
  bool evalFunctionArray(const std::string &name, ModelValue &out, std::string &problem, int depth) {
    const auto function = functions_.find(name);
    if (function == functions_.end() || function->second.parameters.size() != 1 || function->second.body == nullptr) {
      problem = "(_ as-array " + name + ")";
      return false;
    }
    return evalArrayBody(function->second.parameters[0], *function->second.body, out, problem, depth);
  }

  // A function of the index `variable` that is a chain of `(ite (= variable literal) value rest)` ending in a default.
  bool evalArrayBody(const std::string &variable, const Sx &body, ModelValue &out, std::string &problem, int depth) {
    out = ModelValue{};
    out.kind = ModelValue::Kind::Array;
    const Sx *current = &body;
    for (int guard = 0; guard < 100000; ++guard) {
      if (current->isList && current->items.size() == 4 && isAtom(current->items[0], "ite")) {
        const Sx &condition = current->items[1];
        const Sx *literal = nullptr;
        if (condition.isList && condition.items.size() == 3 && isAtom(condition.items[0], "=")) {
          if (isAtom(condition.items[1], variable.c_str())) {
            literal = &condition.items[2];
          } else if (isAtom(condition.items[2], variable.c_str())) {
            literal = &condition.items[1];
          }
        }
        if (literal == nullptr) {
          problem = render(*current);
          return false;
        }
        ModelValue index;
        ModelValue value;
        if (!eval(*literal, index, problem, depth + 1) || !eval(current->items[2], value, problem, depth + 1)) {
          return false;
        }
        out.entries.emplace(index.bits, value.bits);
        out.elemWidth = value.width;
        current = &current->items[3];
        continue;
      }
      ModelValue fallback;
      if (!eval(*current, fallback, problem, depth + 1)) {
        return false;
      }
      out.fallback = fallback.bits;
      out.elemWidth = fallback.width;
      return true;
    }
    problem = "a function with too many cases";
    return false;
  }

  const std::map<std::string, Function> &functions_;
  std::map<std::string, const Sx *> locals_;
};

} // namespace

int64_t signedValue(uint64_t bits, int width) {
  if (width <= 0 || width >= 64) {
    return static_cast<int64_t>(bits);
  }
  const uint64_t sign = uint64_t{1} << (width - 1);
  const uint64_t mask = (uint64_t{1} << width) - 1;
  bits &= mask;
  return (bits & sign) != 0 ? static_cast<int64_t>(bits | ~mask) : static_cast<int64_t>(bits);
}

Model parseModel(const std::string &output) {
  Model model;
  const std::vector<Sx> top = Reader(output).readAll();
  std::vector<const Sx *> definitions;
  for (const Sx &node : top) {
    if (!node.isList) {
      continue;
    }
    for (const Sx &item : node.items) {
      if (item.isList && !item.items.empty() && isAtom(item.items[0], "define-fun")) {
        definitions.push_back(&item);
        model.found = true;
      }
    }
    if (!node.items.empty() && (isAtom(node.items[0], "model") || isAtom(node.items[0], "define-fun"))) {
      model.found = true;
      if (isAtom(node.items[0], "define-fun")) {
        definitions.push_back(&node);
      }
    }
    if (node.items.empty()) {
      model.found = true;
    }
  }
  std::map<std::string, Function> functions;
  for (const Sx *definition : definitions) {
    const std::vector<Sx> &items = definition->items;
    if (items.size() != 5 || !items[2].isList) {
      continue;
    }
    Function function;
    for (const Sx &parameter : items[2].items) {
      if (parameter.isList && !parameter.items.empty()) {
        function.parameters.push_back(parameter.items[0].atom);
      }
    }
    function.body = &items[4];
    functions[items[1].atom] = function;
  }
  Evaluator evaluator(functions);
  for (const auto &entry : functions) {
    if (!entry.second.parameters.empty() || entry.second.body == nullptr) {
      continue;
    }
    ModelValue value;
    std::string problem;
    if (evaluator.eval(*entry.second.body, value, problem)) {
      model.values[entry.first] = value;
    } else {
      const std::string entryProblem = entry.first + " = " + problem;
      model.problems[entry.first] = entryProblem;
      if (model.problem.empty()) {
        model.problem = entryProblem;
      }
    }
  }
  return model;
}

std::string parseReasonUnknown(const std::string &output) {
  // z3 prints `(:reason-unknown "canceled")` or `(:reason-unknown "(incomplete quantifiers)")`; cvc5 `(:reason-unknown
  // resourceout)`.
  for (const Sx &node : Reader(output).readAll()) {
    if (!node.isList || node.items.size() < 2 || !isAtom(node.items[0], ":reason-unknown")) {
      continue;
    }
    std::string text = node.items[1].isList ? render(node.items[1], 200) : node.items[1].atom;
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
      text = text.substr(1, text.size() - 2);
    }
    while (text.size() >= 2 && text.front() == '(' && text.back() == ')') {
      text = text.substr(1, text.size() - 2);
    }
    return text;
  }
  return std::string();
}

namespace {

bool isLiteralTerm(const Sx &node) {
  if (!node.isList) {
    return node.atom.rfind("#x", 0) == 0 || node.atom.rfind("#b", 0) == 0;
  }
  return node.items.size() == 3 && isAtom(node.items[0], "_") && node.items[1].atom.rfind("bv", 0) == 0;
}

size_t termSize(const Sx &node) {
  size_t size = 1;
  for (const Sx &item : node.items) {
    size += termSize(item);
  }
  return size;
}

void collectHotspots(const Sx &node, std::map<std::string, Hotspot> &found) {
  if (!node.isList) {
    return;
  }
  if (!node.items.empty() && !node.items[0].isList) {
    const std::string &head = node.items[0].atom;
    const bool quantifier = head == "forall" || head == "exists";
    bool nonlinear = false;
    if (head == "bvmul" || head == "bvudiv" || head == "bvsdiv" || head == "bvurem" || head == "bvsrem" ||
        head == "bvsmod") {
      size_t variable = 0;
      for (size_t i = 1; i < node.items.size(); ++i) {
        variable += isLiteralTerm(node.items[i]) ? 0 : 1;
      }
      nonlinear = variable >= 2;
    }
    if (quantifier || nonlinear) {
      const std::string key = std::string(quantifier ? "q " : "n ") + render(node, 120);
      Hotspot &hotspot = found[key];
      hotspot.kind = quantifier ? "quantifier" : "nonlinear";
      hotspot.term = render(node, 120);
      ++hotspot.count;
    }
  }
  for (const Sx &item : node.items) {
    collectHotspots(item, found);
  }
}

} // namespace

std::vector<Hotspot> findHotspots(const std::string &script, size_t limit) {
  std::map<std::string, Hotspot> found;
  std::map<std::string, size_t> sizes;
  const std::vector<Sx> nodes = Reader(script).readAll();
  for (const Sx &node : nodes) {
    std::map<std::string, Hotspot> local;
    collectHotspots(node, local);
    for (auto &entry : local) {
      Hotspot &hotspot = found[entry.first];
      hotspot.kind = entry.second.kind;
      hotspot.term = entry.second.term;
      hotspot.count += entry.second.count;
      sizes[entry.first] = std::max(sizes[entry.first], termSize(node));
    }
  }
  std::vector<Hotspot> out;
  for (const auto &entry : found) {
    out.push_back(entry.second);
  }
  const auto rank = [&](const Hotspot &h) {
    return std::string(h.kind == "quantifier" ? "q " : "n ") + h.term;
  };
  std::stable_sort(out.begin(), out.end(), [&](const Hotspot &a, const Hotspot &b) {
    if (a.kind != b.kind) {
      return a.kind == "quantifier";
    }
    if (a.term.size() != b.term.size()) {
      return a.term.size() > b.term.size();
    }
    return rank(a) < rank(b);
  });
  if (out.size() > limit) {
    out.resize(limit);
  }
  return out;
}

std::string buildDiagnosisScript(const std::string &script, int obligationNumber, bool wantModel) {
  std::stringstream lines(script);
  std::string line;
  std::string out;
  const std::string marker = "; obligation " + std::to_string(obligationNumber) + " (";
  bool inBlock = false;
  bool wanted = false;
  while (std::getline(lines, line)) {
    if (!inBlock && line.rfind("; obligation ", 0) == 0) {
      inBlock = true;
      wanted = line.rfind(marker, 0) == 0;
    }
    if (inBlock) {
      if (wanted) {
        if (line == "(pop 1)") {
          out += wantModel ? "(get-model)\n" : "(get-info :reason-unknown)\n";
          out += line + "\n";
          return out;
        }
        out += line + "\n";
      }
      if (line == "(pop 1)") {
        inBlock = false;
      }
      continue;
    }
    // Before the logic: cvc5 takes this option only then; z3 takes it anywhere before the first assertion.
    if (line == "(set-logic ALL)") {
      out += "(set-option :produce-models true)\n";
    }
    out += line + "\n";
  }
  return out;
}

} // namespace primec::prove
