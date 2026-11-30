#pragma once

#include <map>
#include <set>
#include <string>

namespace primec::semantics {

// What the validator records about one definition: the effects its own body demands, the definitions it calls, and
// the set it declares with `[effects(...)]` when it has one.
struct EffectDemandNode {
  std::set<std::string> demands;
  std::set<std::string> callees;
  bool declared = false;
  std::set<std::string> declaredEffects;
};

// The demands and call edges of a program, keyed by definition path. Definition workers each fill a graph and the
// parent merges them, so `merge` is a set union and does not depend on the order of the workers.
class EffectDemandGraph {
public:
  void addDefinition(const std::string &definitionPath);
  void addDemand(const std::string &definitionPath, const std::string &effect);
  void addCall(const std::string &callerPath, const std::string &calleePath);
  void setDeclared(const std::string &definitionPath, const std::set<std::string> &effects);
  void merge(const EffectDemandGraph &other);
  const std::map<std::string, EffectDemandNode> &nodes() const {
    return nodes_;
  }

private:
  std::map<std::string, EffectDemandNode> nodes_;
};

using InferredEffects = std::map<std::string, std::set<std::string>>;

// The effect set of every definition in the graph: its own demands joined with those of the definitions it calls
// (through cycles too), or its declared set when it declares one.
InferredEffects inferEffects(const EffectDemandGraph &graph);

} // namespace primec::semantics
