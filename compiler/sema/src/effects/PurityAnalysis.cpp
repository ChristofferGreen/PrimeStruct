#include "primec/semantics/PurityAnalysis.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace primec::semantics {

namespace {

bool hasTransform(const std::vector<Transform> &transforms, std::string_view name) {
  return std::any_of(transforms.begin(), transforms.end(), [&](const Transform &transform) {
    return transform.name == name;
  });
}

bool isCollectionMutator(const std::string &name) {
  return name == "push" || name == "pop" || name == "reserve" || name == "clear" ||
         name == "remove_at" || name == "remove_swap" || name == "insert" || name == "take";
}

// The name a place is rooted at: `n`, `n.field`, `n[i]` (`at`), `dereference(n)`; empty for anything else.
std::string rootOf(const Expr &place) {
  if (place.isName()) {
    return place.name();
  }
  if (!place.isCall() || place.args().empty()) {
    return std::string();
  }
  if (place.isFieldAccess || place.name() == "at" || place.name() == "at_unsafe" ||
      place.name() == "dereference") {
    return rootOf(place.args().front());
  }
  return std::string();
}

// The parameters (and `this`) a body can write through: `mut` ones that are not copies or moves, `Reference` and
// `Pointer` ones, and the `this` of a `[mut]` method.
std::set<std::string> writableRoots(const Definition &definition) {
  std::set<std::string> roots;
  for (const Expr &parameter : definition.parameters) {
    const std::vector<Transform> &transforms = parameter.transforms();
    const bool borrowedMut = hasTransform(transforms, "mut") && !hasTransform(transforms, "copy") &&
                             !hasTransform(transforms, "move");
    if (borrowedMut || hasTransform(transforms, "Reference") ||
        hasTransform(transforms, "Pointer")) {
      roots.insert(parameter.name());
    }
  }
  if (hasTransform(definition.transforms, "mut")) {
    roots.insert("this");
  }
  return roots;
}

// What the analysis knows about one definition.
struct Node {
  const Definition *definition = nullptr;
  std::set<std::string> writable; // the roots it may write through
  std::set<std::string> written;  // the writable roots its body writes through
  PurityLevel own = PurityLevel::Pure;
  PurityLevel level = PurityLevel::Pure;
  // Whether the body itself writes through a writable root, and else the callee that makes a root written.
  bool directWrite = false;
  std::string writeVia;
  std::vector<const std::string *> callees;
};

class Analysis {
public:
  Analysis(const Program &program, const EffectDemandGraph &graph) : graph_(graph) {
    for (const Definition &definition : program.definitions) {
      Node &node = nodes_[definition.fullPath];
      node.definition = &definition;
      node.writable = writableRoots(definition);
    }
  }

  std::map<std::string, DefinitionPurity> run() {
    solve();
    std::map<std::string, DefinitionPurity> result;
    for (const auto &[path, node] : nodes_) {
      std::set<std::string> visited;
      PurityLevel level = node.level;
      std::string cause = causeOf(path, visited);
      // A write through a parameter is a level of its own: it does not travel up to a caller that hands the callee
      // one of its own locals, so it is added here and not by the closure over the callees.
      if (!node.written.empty() && level < PurityLevel::MutatesArguments) {
        level = PurityLevel::MutatesArguments;
        std::set<std::string> writeVisited;
        cause = writeCauseOf(path, writeVisited);
      }
      result[path] = DefinitionPurity{static_cast<int>(level),
                                      level == PurityLevel::Pure ? std::string() : cause};
    }
    return result;
  }

  // Why `definition` writes through one of its parameters: the first write or call, in source order, that does.
  std::optional<PurityOffense> explainWrite(const Definition &definition) {
    const auto found = nodes_.find(definition.fullPath);
    if (found == nodes_.end()) {
      return std::nullopt;
    }
    PurityOffense offense;
    for (const Expr &statement : definition.statements) {
      if (firstWrite(found->second, statement, offense)) {
        return offense;
      }
    }
    return std::nullopt;
  }

  void solve() {
    for (auto &[path, node] : nodes_) {
      const auto found = graph_.nodes().find(path);
      if (found != graph_.nodes().end()) {
        for (const std::string &effect : found->second.demands) {
          node.own = std::max(node.own, purityOfEffect(effect));
        }
        for (const std::string &callee : found->second.callees) {
          node.callees.push_back(&callee);
          const auto target = nodes_.find(callee);
          if (target != nodes_.end() && target->second.definition != nullptr &&
              hasTransform(target->second.definition->transforms, "host")) {
            node.own = PurityLevel::TouchesWorld;
          }
        }
      }
      for (const Expr &statement : node.definition->statements) {
        findWrites(node, statement);
      }
    }
    propagateWrites();
    for (auto &[path, node] : nodes_) {
      node.level = node.own;
    }
    propagateLevels();
  }

private:
  const EffectDemandGraph &graph_;
  std::map<std::string, Node> nodes_;

  // Writes in `expr` through the writable roots of `node`.
  void findWrites(Node &node, const Expr &expr) {
    if (!expr.isCall()) {
      return;
    }
    if (expr.isLambda) {
      return;
    }
    const bool writes =
        expr.name() == "assign" || expr.name() == "increment" || expr.name() == "decrement";
    if (writes && !expr.args().empty()) {
      const std::string root = rootOf(expr.args().front());
      if (node.writable.count(root) != 0) {
        node.written.insert(root);
        node.directWrite = true;
      }
    }
    if (!writes && isCollectionMutator(expr.name()) && !expr.args().empty() &&
        !hasUserCallee(node, expr)) {
      const std::string root = rootOf(expr.args().front());
      if (node.writable.count(root) != 0) {
        node.written.insert(root);
        node.directWrite = true;
      }
    }
    for (const Expr &argument : expr.args()) {
      findWrites(node, argument);
    }
    for (const Expr &argument : expr.bodyArguments()) {
      findWrites(node, argument);
    }
  }

  // The definitions a call may mean, among the ones the caller was recorded to call.
  std::vector<const Node *> targetsOf(const Node &caller, const Expr &call) const {
    std::vector<const Node *> targets;
    if (call.isFieldAccess || call.isBinding) {
      return targets;
    }
    const auto recorded = graph_.nodes().find(caller.definition->fullPath);
    if (recorded == graph_.nodes().end()) {
      return targets;
    }
    for (const std::string &calleePath : recorded->second.callees) {
      const auto found = nodes_.find(calleePath);
      if (found == nodes_.end() || found->second.definition == nullptr) {
        continue;
      }
      const Definition &callee = *found->second.definition;
      bool matches = false;
      if (call.isMethodCall) {
        matches = callee.name == call.name();
      } else if (!call.name().empty() && call.name().front() == '/') {
        matches =
            callee.fullPath == call.name() || callee.fullPath.rfind(call.name() + "__", 0) == 0;
      } else {
        const std::string &tail = call.name();
        matches = callee.fullPath == call.namespacePrefix() + "/" + tail ||
                  callee.fullPath == "/" + tail || callee.name == tail;
      }
      if (matches) {
        targets.push_back(&found->second);
      }
    }
    return targets;
  }

  bool hasUserCallee(const Node &caller, const Expr &call) const {
    return !targetsOf(caller, call).empty();
  }

  // The parameter of `callee` that argument `index` of `call` is bound to: `this` for the receiver of a method call, the
  // named one for a labeled argument, else the next one by position.
  static std::string parameterFor(const Definition &callee, const Expr &call, size_t index) {
    if (call.isMethodCall && index == 0) {
      return "this";
    }
    if (index < call.argNames().size() && call.argNames()[index].has_value()) {
      return *call.argNames()[index];
    }
    size_t position = 0;
    for (size_t i = call.isMethodCall ? 1 : 0; i < index; ++i) {
      if (i >= call.argNames().size() || !call.argNames()[i].has_value()) {
        ++position;
      }
    }
    return position < callee.parameters.size() ? callee.parameters[position].name() : std::string();
  }

  static std::string parentPath(const std::string &path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
  }

  // Which roots of `caller` the calls in `expr` hand to a parameter the callee writes through; true when one is new.
  bool scanCalls(Node &caller, const Expr &expr) {
    bool grew = false;
    if (!expr.isCall() || expr.isLambda) {
      return false;
    }
    const std::vector<const Node *> targets = targetsOf(caller, expr);
    for (const Node *target : targets) {
      // A bare call of a method of the same struct hands over `this`.
      if (!expr.isMethodCall && caller.writable.count("this") != 0 &&
          target->written.count("this") != 0 &&
          parentPath(target->definition->fullPath) == parentPath(caller.definition->fullPath) &&
          caller.written.insert("this").second) {
        grew = true;
        if (caller.writeVia.empty()) {
          caller.writeVia = target->definition->fullPath;
        }
      }
      for (size_t index = 0; index < expr.args().size(); ++index) {
        const std::string root = rootOf(expr.args()[index]);
        if (caller.writable.count(root) == 0) {
          continue;
        }
        const std::string parameter = parameterFor(*target->definition, expr, index);
        if (!parameter.empty() && target->written.count(parameter) != 0 &&
            caller.written.insert(root).second) {
          grew = true;
          if (caller.writeVia.empty()) {
            caller.writeVia = target->definition->fullPath;
          }
        }
      }
    }
    for (const Expr &argument : expr.args()) {
      grew = scanCalls(caller, argument) || grew;
    }
    for (const Expr &argument : expr.bodyArguments()) {
      grew = scanCalls(caller, argument) || grew;
    }
    return grew;
  }

  // A fixpoint: a root that is handed to a writing parameter is written, which can make its owner a writing callee.
  void propagateWrites() {
    bool grew = true;
    while (grew) {
      grew = false;
      for (auto &[path, node] : nodes_) {
        for (const Expr &statement : node.definition->statements) {
          grew = scanCalls(node, statement) || grew;
        }
      }
    }
  }

  void propagateLevels() {
    bool grew = true;
    while (grew) {
      grew = false;
      for (auto &[path, node] : nodes_) {
        for (const std::string *callee : node.callees) {
          const auto found = nodes_.find(*callee);
          if (found != nodes_.end() && found->second.level > node.level) {
            node.level = found->second.level;
            grew = true;
          }
        }
      }
    }
  }

  // The definition where a write through a parameter starts: `path` when its own body writes, else the callee that
  // is handed the parameter, followed down.
  std::string writeCauseOf(const std::string &path, std::set<std::string> &visited) const {
    const Node &node = nodes_.at(path);
    if (node.directWrite || node.writeVia.empty() || !visited.insert(path).second) {
      return path;
    }
    return writeCauseOf(node.writeVia, visited);
  }

  // The first write through a writable root of `node` in `expr`, in source order: an assignment or mutator on it, or a
  // call that hands it to a parameter the callee writes through.
  bool firstWrite(const Node &node, const Expr &expr, PurityOffense &offense) const {
    if (!expr.isCall() || expr.isLambda) {
      return false;
    }
    const bool writes =
        expr.name() == "assign" || expr.name() == "increment" || expr.name() == "decrement";
    const bool mutates = !writes && isCollectionMutator(expr.name()) && !hasUserCallee(node, expr);
    if ((writes || mutates) && !expr.args().empty()) {
      const std::string root = rootOf(expr.args().front());
      if (node.writable.count(root) != 0) {
        offense.message = "writes through the parameter `" + root + "`";
        offense.line = expr.sourceLine;
        offense.column = expr.sourceColumn;
        return true;
      }
    }
    for (const Node *target : targetsOf(node, expr)) {
      for (size_t index = 0; index < expr.args().size(); ++index) {
        const std::string root = rootOf(expr.args()[index]);
        if (node.writable.count(root) == 0) {
          continue;
        }
        const std::string parameter = parameterFor(*target->definition, expr, index);
        if (!parameter.empty() && target->written.count(parameter) != 0) {
          offense.message = "hands the parameter `" + root + "` to " +
                            target->definition->fullPath + ", which writes through it";
          offense.line = expr.sourceLine;
          offense.column = expr.sourceColumn;
          return true;
        }
      }
    }
    for (const Expr &argument : expr.args()) {
      if (firstWrite(node, argument, offense)) {
        return true;
      }
    }
    for (const Expr &argument : expr.bodyArguments()) {
      if (firstWrite(node, argument, offense)) {
        return true;
      }
    }
    return false;
  }

  // The definition that makes the level of `path`: itself when its own body does, else the first callee (in path order)
  // that has the same level, followed down; a cycle is not entered twice.
  std::string causeOf(const std::string &path, std::set<std::string> &visited) const {
    const Node &node = nodes_.at(path);
    if (node.own == node.level) {
      return path;
    }
    visited.insert(path);
    for (const std::string *callee : node.callees) {
      const auto found = nodes_.find(*callee);
      if (found == nodes_.end() || found->second.level != node.level ||
          visited.count(*callee) != 0) {
        continue;
      }
      std::string cause = causeOf(*callee, visited);
      if (!cause.empty()) {
        return cause;
      }
    }
    return path;
  }
};

} // namespace

const char *purityLevelName(PurityLevel level) {
  switch (level) {
  case PurityLevel::Pure:
    return "pure";
  case PurityLevel::Allocates:
    return "allocates";
  case PurityLevel::MutatesArguments:
    return "mutates_arguments";
  case PurityLevel::MutatesGlobal:
    return "mutates_global";
  case PurityLevel::TouchesWorld:
    return "touches_world";
  }
  return "pure";
}

PurityLevel purityOfEffect(const std::string &effect) {
  if (effect == "heap_alloc") {
    return PurityLevel::Allocates;
  }
  if (effect == "global_write") {
    return PurityLevel::MutatesGlobal;
  }
  return PurityLevel::TouchesWorld;
}

std::map<std::string, DefinitionPurity> analyzePurity(const Program &program,
                                                      const EffectDemandGraph &graph) {
  return Analysis(program, graph).run();
}

std::optional<PurityOffense> explainImpurity(const Program &program,
                                             const EffectDemandGraph &graph,
                                             const Definition &definition) {
  Analysis analysis(program, graph);
  analysis.solve();
  return analysis.explainWrite(definition);
}

} // namespace primec::semantics
