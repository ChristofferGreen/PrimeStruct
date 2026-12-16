#include "bindings/IrLowererUninitializedTypeHelpers.h"

#include <string_view>

#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirScope.h"
#include "core/IrLowererMadeStructNames.h"
#include "inference/IrLowererHirStructPath.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

namespace {

// The struct path of the type of the expression's HIR node (the local of a binding), "" for a type that is no struct
// and for a construction of a map or soa (whose value the caller builds from its arguments); `hasHirTypeOut` is false
// when the HIR in scope has no typed node for `expr`.
std::string resolveHirExprStructPath(const Expr &expr,
                                     const ResolveStructTypeNameFn &resolveStructTypeName,
                                     bool &hasHirTypeOut) {
  hasHirTypeOut = false;
  if (const std::string *madePath = lowererMadeStructPath(expr); madePath != nullptr) {
    hasHirTypeOut = true;
    return *madePath;
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || expr.semanticNodeId == 0) {
    return "";
  }
  TypeId typeId = InvalidTypeId;
  if (expr.isBinding) {
    const HirLocalDecl *local = index->findLocal(expr.semanticNodeId);
    if (local == nullptr) {
      return "";
    }
    typeId = local->typeId;
  } else {
    const HirExpr *node = index->findExpr(expr.semanticNodeId);
    if (node == nullptr) {
      return "";
    }
    typeId = node->typeId;
  }
  if (typeId == InvalidTypeId) {
    return "";
  }
  hasHirTypeOut = true;
  const std::string_view typeText = index->module().typeText(typeId);
  const std::string path = structPathOfHirTypeText(std::string(typeText),
                                                   expr.namespacePrefix(),
                                                   resolveStructTypeName,
                                                   expr.kind() == Expr::Kind::Name);
  // A construction of a map or soa is no struct value to the callers: the value is built from its arguments.
  static const std::string mapValuePrefix =
      collection_paths::memberPath(collection_paths::kMapFolder,
                                   collection_paths::kMapValueTypeName) +
      "__";
  const bool constructsMapOrSoa =
      expr.kind() == Expr::Kind::Call && !expr.isMethodCall && !expr.isBinding &&
      !expr.templateArgs().empty() &&
      (path.rfind(mapValuePrefix, 0) == 0 ||
       soa_paths::isExperimentalColumnarVectorSpecializedTypePath(path));
  return constructsMapOrSoa ? std::string() : path;
}

std::string inferStructExprPath(const Expr &expr,
                                const LocalMap &locals,
                                const ResolveStructTypeNameFn &resolveStructTypeName) {
  bool hasHirType = false;
  const std::string hirStructPath =
      resolveHirExprStructPath(expr, resolveStructTypeName, hasHirType);
  if (hasHirType) {
    return hirStructPath;
  }
  // The soa helpers `location` and `dereference` the lowerer builds around an expression are their argument.
  if (expr.kind() == Expr::Kind::Call && !expr.isMethodCall && expr.args().size() == 1) {
    const std::string scopedCallPath = resolveScopedCallPath(expr);
    const std::string soaModule =
        collection_paths::modulePrefix(collection_paths::kInternalSoaStorageFolder);
    for (const char *helper : {"location", "dereference"}) {
      const std::string helperName(helper);
      if (isSimpleCallName(expr, helper) || scopedCallPath == "/" + helperName ||
          scopedCallPath == soaModule + helperName) {
        return inferStructExprPath(expr.args().front(), locals, resolveStructTypeName);
      }
    }
  }
  // Any other expression has no struct path: the lowerer marks the names it makes (markLowererMadeStructName).
  return "";
}

} // namespace

InferStructExprWithLocalsFn makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot) {
  return makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
      defMap, resolveStructTypeName, resolveExprPath, fieldIndex, resolveStructFieldSlot, nullptr);
}

InferStructExprWithLocalsFn makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
    const std::unordered_map<std::string, const Definition *> & /*defMap*/,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn & /*resolveExprPath*/,
    const UninitializedFieldBindingIndex & /*fieldIndex*/,
    const ResolveStructFieldSlotFn & /*resolveStructFieldSlot*/,
    const SemanticProgram * /*semanticProgram*/) {
  return [resolveStructTypeName](const Expr &expr, const LocalMap &locals) {
    return inferStructExprPath(expr, locals, resolveStructTypeName);
  };
}

} // namespace primec::ir_lowerer
