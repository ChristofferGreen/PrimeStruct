#include "core/IrLowererMadeStructNames.h"
#include "core/IrLowererHirExprView.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

namespace {

// Ids at and above this value are marks of the lowerer, far above the node ids the semantic product hands out.
constexpr uint64_t MadeIdBase = uint64_t{1} << 62;

struct MadeStructNames {
  std::vector<std::string> paths;
  std::unordered_map<std::string, uint64_t> idOfPath;
};

MadeStructNames &madeStructNames() {
  thread_local MadeStructNames names;
  return names;
}

} // namespace

void markLowererMadeStructName(HirBuiltExpr &name, const std::string &structPath) {
  MadeStructNames &names = madeStructNames();
  const auto found = names.idOfPath.find(structPath);
  if (found != names.idOfPath.end()) {
    name.rewrittenFromNodeId = found->second;
    return;
  }
  const uint64_t id = MadeIdBase + names.paths.size();
  names.paths.push_back(structPath);
  names.idOfPath.emplace(structPath, id);
  name.rewrittenFromNodeId = id;
}

void markLowererMadeLocalName(HirBuiltExpr &name, const LocalMap &locals) {
  markLowererMadeStructName(name, inferStructPathFromNameExpr(name, locals));
}

const std::string *lowererMadeStructPath(const HirExprView &expr) {
  if (expr.semanticNodeId != 0 || expr.rewrittenFromNodeId < MadeIdBase) {
    return nullptr;
  }
  const MadeStructNames &names = madeStructNames();
  const uint64_t index = expr.rewrittenFromNodeId - MadeIdBase;
  return index < names.paths.size() ? &names.paths[index] : nullptr;
}

} // namespace primec::ir_lowerer
