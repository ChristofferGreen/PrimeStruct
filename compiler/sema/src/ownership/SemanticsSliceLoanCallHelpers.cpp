#include "ownership/SemanticsSliceLoanCallHelpers.h"

#include <algorithm>
#include <array>
#include <optional>

namespace primec::semantics {

namespace {

template <size_t N>
bool listedName(const std::array<std::string_view, N> &names, const std::string &name) {
  return std::find(names.begin(), names.end(), std::string_view(name)) != names.end();
}

bool isBuiltinViewTypeName(const std::string &typeName) {
  const std::string leaf = sliceLoanTypeLeafName(typeName);
  return leaf == "Slice" || leaf == "ReadSlice" || leaf == "WriteSlice" || leaf == "StringView";
}

bool isEmptyBraceBlockArg(const Expr &arg) {
  return arg.kind() == Expr::Kind::Call && arg.name() == "block" && arg.args().empty() &&
         arg.bodyArguments().empty() && arg.hasBodyArguments;
}

bool definitionHasArgsPackParam(const Definition &def) {
  return !def.parameters.empty() && sliceLoanParamHasTransform(def.parameters.back(), "args");
}

bool argTargetsRoot(const Expr &arg, const std::string &root) {
  const Expr *base = sliceLoanDirectPlaceBase(arg);
  return base->kind() == Expr::Kind::Name && base->name() == root;
}

} // namespace

std::string sliceLoanLeafName(const std::string &name) {
  const size_t slash = name.find_last_of('/');
  return slash == std::string::npos ? name : name.substr(slash + 1);
}

std::string sliceLoanTypeLeafName(const std::string &name) {
  std::string leaf = sliceLoanLeafName(name);
  const size_t suffix = leaf.find("__t");
  if (suffix != std::string::npos) {
    leaf.erase(suffix);
  }
  return leaf;
}

bool isSliceLoanStructDef(const Definition &def) {
  bool isStruct = false;
  bool hasReturn = false;
  for (const Transform &transform : def.transforms) {
    if (transform.name == "sum") {
      return false;
    }
    if (transform.name == "return" || transform.name == "namespace") {
      hasReturn = true;
    }
    if (isStructTransformName(transform.name)) {
      isStruct = true;
    }
  }
  if (isStruct) {
    return true;
  }
  if (hasReturn || !def.parameters.empty() || def.hasReturnStatement ||
      def.returnExpr.has_value() || def.statements.empty()) {
    return false;
  }
  return std::all_of(def.statements.begin(), def.statements.end(), [](const Expr &stmt) {
    return stmt.isBinding;
  });
}

bool sliceLoanDefHasTransform(const Definition &def, std::string_view name) {
  for (const Transform &transform : def.transforms) {
    if (transform.name == name) {
      return true;
    }
  }
  return false;
}

bool sliceLoanParamHasTransform(const Expr &param, std::string_view name) {
  for (const Transform &transform : param.transforms()) {
    if (transform.name == name) {
      return true;
    }
  }
  return false;
}

std::string stripSliceLoanTemplateArgs(const std::string &typeName) {
  std::string base = typeName;
  const size_t angle = base.find('<');
  if (angle != std::string::npos) {
    base.resize(angle);
  }
  return normalizeBindingTypeName(base);
}

std::string
resolveSliceLoanStructPath(const std::string &typeName,
                           const std::string &namespacePrefix,
                           const SliceLoanStructSet &allStructs,
                           const std::unordered_map<std::string, std::string> *importAliases) {
  const std::string base = stripSliceLoanTemplateArgs(typeName);
  if (base.empty()) {
    return {};
  }
  std::string resolved = resolveStructTypePath(base, namespacePrefix, allStructs);
  if (resolved.empty() && importAliases != nullptr) {
    if (const auto it = importAliases->find(base);
        it != importAliases->end() && allStructs.count(it->second) > 0) {
      return it->second;
    }
  }
  return resolved;
}

bool isSliceLoanViewTypeName(const std::string &typeName,
                             const std::string &namespacePrefix,
                             const SliceLoanCarrierSet &carriers,
                             const SliceLoanStructSet &allStructs,
                             const std::unordered_map<std::string, std::string> *importAliases) {
  const std::string base = stripSliceLoanTemplateArgs(typeName);
  if (isBuiltinViewTypeName(base)) {
    return true;
  }
  const std::string resolved =
      resolveSliceLoanStructPath(base, namespacePrefix, allStructs, importAliases);
  return !resolved.empty() && carriers.count(resolved) > 0;
}

bool isSliceLoanViewBinding(const Expr &expr,
                            const std::string &namespacePrefix,
                            const SliceLoanCarrierSet &carriers,
                            const SliceLoanStructSet &allStructs,
                            const std::unordered_map<std::string, std::string> *importAliases) {
  if (!expr.isBinding) {
    return false;
  }
  const std::string &scope =
      expr.namespacePrefix().empty() ? namespacePrefix : expr.namespacePrefix();
  for (const Transform &transform : expr.transforms()) {
    if (isSliceLoanViewTypeName(transform.name, scope, carriers, allStructs, importAliases)) {
      return true;
    }
  }
  return false;
}

bool isSliceLoanViewReturnType(const std::vector<Transform> &transforms,
                               const std::string &namespacePrefix,
                               const SliceLoanCarrierSet &carriers,
                               const SliceLoanStructSet &allStructs,
                               const std::unordered_map<std::string, std::string> *importAliases) {
  for (const Transform &transform : transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        isSliceLoanViewTypeName(
            transform.templateArgs.front(), namespacePrefix, carriers, allStructs, importAliases)) {
      return true;
    }
  }
  return false;
}

void collectSliceLoanCarriers(const Program &program,
                              const std::unordered_map<std::string, std::string> *importAliases,
                              SliceLoanStructSet &allStructsOut,
                              SliceLoanCarrierSet &carriersOut) {
  allStructsOut.clear();
  carriersOut.clear();
  for (const Definition &def : program.definitions) {
    if (isSliceLoanStructDef(def)) {
      allStructsOut.insert(def.fullPath);
    }
  }
  bool changed = true;
  while (changed) {
    changed = false;
    for (const Definition &def : program.definitions) {
      if (allStructsOut.count(def.fullPath) == 0 || carriersOut.count(def.fullPath) > 0) {
        continue;
      }
      // A closure struct (`__lambdaN`) with a reference field holds a `[ref name]` capture: it borrows that binding.
      const bool isClosure = sliceLoanLeafName(def.fullPath).find("__lambda") != std::string::npos;
      const std::string &scope = def.fullPath;
      for (const Expr &statement : def.statements) {
        bool borrows =
            isSliceLoanViewBinding(statement, scope, carriersOut, allStructsOut, importAliases);
        if (!borrows && isClosure && statement.isBinding) {
          for (const Transform &transform : statement.transforms()) {
            borrows = borrows || sliceLoanTypeLeafName(transform.name) == "Reference";
          }
        }
        if (borrows) {
          carriersOut.insert(def.fullPath);
          changed = true;
          break;
        }
      }
    }
  }
}

bool isSliceLoanMutatingName(const std::string &name) {
  static constexpr std::array<std::string_view, 18> Exact = {"push",
                                                             "pop",
                                                             "insert",
                                                             "erase",
                                                             "reserve",
                                                             "clear",
                                                             "remove",
                                                             "resize",
                                                             "shrinkToFit",
                                                             "pushByte",
                                                             "popByte",
                                                             "pushCodePoint",
                                                             "swap",
                                                             "set",
                                                             "fill",
                                                             "copyFrom",
                                                             "reverse",
                                                             "sort"};
  if (listedName(Exact, name)) {
    return true;
  }
  return name.rfind("append", 0) == 0 || name.rfind("insert", 0) == 0 ||
         name.rfind("replace", 0) == 0 || name.rfind("assign", 0) == 0 ||
         name.rfind("remove", 0) == 0 || name.rfind("push", 0) == 0;
}

bool isSliceLoanElementRead(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || expr.args().size() != 2 || expr.isMethodCall ||
      expr.isFieldAccess) {
    return false;
  }
  std::string accessName;
  if (getBuiltinArrayAccessName(expr, accessName)) {
    return true;
  }
  const std::string leaf = sliceLoanTypeLeafName(expr.name());
  return leaf == "at" || leaf == "at_unsafe";
}

const Expr *sliceLoanPlaceBase(const Expr &expr) {
  const Expr *current = &expr;
  while (current->kind() == Expr::Kind::Call && !current->args().empty() &&
         (current->isFieldAccess || current->isMethodCall || current->sourceIsMethodCall ||
          isSliceLoanElementRead(*current))) {
    current = &current->args().front();
  }
  return current;
}

const Expr *sliceLoanDirectPlaceBase(const Expr &expr) {
  const Expr *current = &expr;
  while (current->kind() == Expr::Kind::Call && !current->args().empty() &&
         (current->isFieldAccess || isSliceLoanElementRead(*current))) {
    current = &current->args().front();
  }
  return current;
}

bool sliceLoanMutatesRoot(const Expr &expr, const std::string &root) {
  if (expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.args().empty()) {
    const std::string leaf = sliceLoanTypeLeafName(
        !expr.resolvedCallPath().empty() ? expr.resolvedCallPath() : expr.name());
    const Expr *base = sliceLoanPlaceBase(expr.args().front());
    const bool onRoot = base->kind() == Expr::Kind::Name && base->name() == root;
    if (onRoot && !expr.isFieldAccess &&
        (leaf == "assign" || leaf == "move" || isSliceLoanMutatingName(leaf))) {
      return true;
    }
  }
  for (const Expr &arg : expr.args()) {
    if (sliceLoanMutatesRoot(arg, root)) {
      return true;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (sliceLoanMutatesRoot(arg, root)) {
      return true;
    }
  }
  return false;
}

bool sliceLoanCalleeHasImplicitThis(const Definition &callee,
                                    const SliceLoanStructSet &allStructs) {
  if (!callee.isNested || sliceLoanDefHasTransform(callee, "static")) {
    return false;
  }
  const size_t slash = callee.fullPath.find_last_of('/');
  if (slash == std::string::npos || slash == 0) {
    return false;
  }
  return allStructs.count(callee.fullPath.substr(0, slash)) > 0;
}

bool mapSliceLoanCallArguments(const Expr &expr,
                               const Definition &callee,
                               const SliceLoanStructSet &allStructs,
                               SliceLoanMappedCallArgs &out) {
  out = {};
  const size_t paramCount = callee.parameters.size();
  out.ordered.assign(paramCount, nullptr);
  out.packedParamIndex = definitionHasArgsPackParam(callee) ? (paramCount - 1) : paramCount;

  const bool hasReceiverArg = (expr.isMethodCall || expr.sourceIsMethodCall) ||
                              (!expr.args().empty() && expr.args().size() > paramCount &&
                               out.packedParamIndex == paramCount);
  size_t argStart = 0;
  if (hasReceiverArg && !expr.args().empty() &&
      sliceLoanCalleeHasImplicitThis(callee, allStructs)) {
    out.implicitThisArg = &expr.args().front();
    argStart = 1;
  }

  auto findParamIndex = [&](const std::string &name) -> size_t {
    for (size_t p = 0; p < paramCount; ++p) {
      if (callee.parameters[p].name() == name) {
        return p;
      }
    }
    if (name == "index") {
      const bool hasIndex = std::any_of(callee.parameters.begin(),
                                        callee.parameters.end(),
                                        [](const Expr &p) { return p.name() == "index"; });
      if (!hasIndex) {
        for (size_t p = 0; p < paramCount; ++p) {
          if (callee.parameters[p].name() == "key") {
            return p;
          }
        }
      }
    }
    return paramCount;
  };

  size_t positionalIndex = 0;
  for (size_t i = argStart; i < expr.args().size(); ++i) {
    const std::optional<std::string> &argName =
        i < expr.argNames().size() ? expr.argNames()[i] : std::optional<std::string>{};
    if (!argName.has_value() && isEmptyBraceBlockArg(expr.args()[i])) {
      continue;
    }
    if (argName.has_value()) {
      const size_t p = findParamIndex(*argName);
      if (p < paramCount && p != out.packedParamIndex && out.ordered[p] == nullptr) {
        out.ordered[p] = &expr.args()[i];
      }
      continue;
    }
    if (expr.args()[i].isSpread) {
      if (out.packedParamIndex < paramCount) {
        out.packed.push_back(&expr.args()[i]);
      }
      continue;
    }
    while (positionalIndex < paramCount && positionalIndex != out.packedParamIndex &&
           out.ordered[positionalIndex] != nullptr) {
      ++positionalIndex;
    }
    if (out.packedParamIndex < paramCount && positionalIndex >= out.packedParamIndex) {
      out.packed.push_back(&expr.args()[i]);
      continue;
    }
    if (positionalIndex < paramCount) {
      out.ordered[positionalIndex++] = &expr.args()[i];
    }
  }
  return true;
}

const Definition *resolveSliceLoanCallDefinition(const Expr &expr,
                                                 const std::string &scopeNamespace,
                                                 const SliceLoanDefinitionMap &definitions) {
  if (!expr.resolvedCallPath().empty()) {
    const auto found = definitions.find(expr.resolvedCallPath());
    return found == definitions.end() ? nullptr : found->second;
  }
  if (expr.isMethodCall) {
    return nullptr;
  }
  if (!expr.name().empty() && expr.name().front() == '/') {
    const auto found = definitions.find(expr.name());
    return found == definitions.end() ? nullptr : found->second;
  }
  std::string prefix = !expr.namespacePrefix().empty() ? expr.namespacePrefix() : scopeNamespace;
  while (!prefix.empty()) {
    if (const auto found = definitions.find(prefix + "/" + expr.name());
        found != definitions.end()) {
      return found->second;
    }
    const size_t slash = prefix.find_last_of('/');
    if (slash == std::string::npos) {
      break;
    }
    prefix.resize(slash);
  }
  const auto rootFound = definitions.find("/" + expr.name());
  return rootFound == definitions.end() ? nullptr : rootFound->second;
}

bool sliceLoanPassesToMutableParameter(const Expr &expr,
                                       const std::string &root,
                                       const std::string &scopeNamespace,
                                       const SliceLoanStructSet &allStructs,
                                       const SliceLoanDefinitionMap &definitions) {
  if (expr.kind() == Expr::Kind::Call && !expr.isBinding) {
    if (const Definition *callee =
            resolveSliceLoanCallDefinition(expr, scopeNamespace, definitions)) {
      SliceLoanMappedCallArgs mapped;
      mapSliceLoanCallArguments(expr, *callee, allStructs, mapped);
      if (mapped.implicitThisArg != nullptr && sliceLoanDefHasTransform(*callee, "mut") &&
          argTargetsRoot(*mapped.implicitThisArg, root)) {
        return true;
      }
      for (size_t p = 0; p < callee->parameters.size(); ++p) {
        if (mapped.ordered[p] == nullptr) {
          continue;
        }
        if ((sliceLoanParamHasTransform(callee->parameters[p], "mut") ||
             sliceLoanParamHasTransform(callee->parameters[p], "move")) &&
            argTargetsRoot(*mapped.ordered[p], root)) {
          return true;
        }
      }
      if (mapped.packedParamIndex < callee->parameters.size() &&
          (sliceLoanParamHasTransform(callee->parameters[mapped.packedParamIndex], "mut") ||
           sliceLoanParamHasTransform(callee->parameters[mapped.packedParamIndex], "move"))) {
        for (const Expr *packedArg : mapped.packed) {
          if (packedArg != nullptr && argTargetsRoot(*packedArg, root)) {
            return true;
          }
        }
      }
    }
  }
  for (const Expr &arg : expr.args()) {
    if (sliceLoanPassesToMutableParameter(arg, root, scopeNamespace, allStructs, definitions)) {
      return true;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (sliceLoanPassesToMutableParameter(arg, root, scopeNamespace, allStructs, definitions)) {
      return true;
    }
  }
  return false;
}

} // namespace primec::semantics
