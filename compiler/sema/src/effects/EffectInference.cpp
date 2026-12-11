#include "primec/semantics/EffectInference.h"

#include <vector>

namespace primec::semantics {

void EffectDemandGraph::addDefinition(const std::string &definitionPath) {
  nodes_[definitionPath];
}

void EffectDemandGraph::addDemand(const std::string &definitionPath, const std::string &effect) {
  nodes_[definitionPath].demands.insert(effect);
}

void EffectDemandGraph::addCall(const std::string &callerPath, const std::string &calleePath) {
  nodes_[callerPath].callees.insert(calleePath);
}

void EffectDemandGraph::setDeclared(const std::string &definitionPath,
                                    const std::set<std::string> &effects) {
  EffectDemandNode &node = nodes_[definitionPath];
  node.declared = true;
  node.declaredEffects = effects;
}

void EffectDemandGraph::merge(const EffectDemandGraph &other) {
  for (const auto &[path, node] : other.nodes_) {
    EffectDemandNode &target = nodes_[path];
    target.demands.insert(node.demands.begin(), node.demands.end());
    target.callees.insert(node.callees.begin(), node.callees.end());
    if (node.declared) {
      target.declared = true;
      target.declaredEffects.insert(node.declaredEffects.begin(), node.declaredEffects.end());
    }
  }
}

InferredEffects inferEffects(const EffectDemandGraph &graph) {
  const auto &nodes = graph.nodes();
  InferredEffects result;
  std::map<std::string, std::vector<const std::string *>> callersOf;
  for (const auto &[path, node] : nodes) {
    result[path] = node.declared ? node.declaredEffects : node.demands;
    for (const std::string &callee : node.callees) {
      callersOf[callee].push_back(&path);
    }
  }
  // Sets only grow and are bounded by the effects named in the graph, so the worklist ends.
  std::vector<const std::string *> work;
  for (const auto &entry : nodes) {
    work.push_back(&entry.first);
  }
  while (!work.empty()) {
    const std::string &path = *work.back();
    work.pop_back();
    const std::set<std::string> &effects = result[path];
    const auto callers = callersOf.find(path);
    if (callers == callersOf.end()) {
      continue;
    }
    for (const std::string *callerPath : callers->second) {
      if (nodes.at(*callerPath).declared) {
        continue;
      }
      std::set<std::string> &callerEffects = result[*callerPath];
      const std::size_t before = callerEffects.size();
      callerEffects.insert(effects.begin(), effects.end());
      if (callerEffects.size() != before) {
        work.push_back(callerPath);
      }
    }
  }
  return result;
}

} // namespace primec::semantics
