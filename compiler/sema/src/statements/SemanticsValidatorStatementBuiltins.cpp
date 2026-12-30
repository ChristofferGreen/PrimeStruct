#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "typecheck/TypeCheckerExprs.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <string_view>

namespace {

bool isStdlibBufferStoreWrapperDefinitionPath(std::string_view path) {
  return primec::stdlibSurfaceCanonicalHelperPath(
             primec::StdlibSurfaceId::GfxBufferHelpers, path) ==
         "/std/gfx/Buffer/store";
}

} // namespace

namespace primec::semantics {

bool TypeCheckerStatements::validatePathSpaceComputeBuiltinStatement(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &stmt,
    bool &handled) {
  handled = false;
  auto failStatementDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(stmt, std::move(message));
  };

  auto isIntegerKind = [&](ReturnKind kind) -> bool {
    return isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind);
  };
  auto isNumericOrBoolKind = [&](ReturnKind kind) -> bool {
    return isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind) ||
           kind == ReturnKind::Float32 || kind == ReturnKind::Float64 || kind == ReturnKind::Bool;
  };
  auto resolveArrayElemType = [&](const Expr &arg, std::string &elemType) -> bool {
    auto isArrayOrVectorType = [](const std::string &typeName) {
      const std::string normalized = normalizeBindingTypeName(typeName);
      return normalized == "array" || normalized == "vector";
    };
    if (arg.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, arg.name())) {
        if (isArrayOrVectorType(paramBinding->typeName) && !paramBinding->typeTemplateArg.empty()) {
          elemType = paramBinding->typeTemplateArg;
          return true;
        }
      }
      auto itLocal = locals.find(arg.name());
      if (itLocal != locals.end()) {
        if (isArrayOrVectorType(itLocal->second.typeName) &&
            !itLocal->second.typeTemplateArg.empty()) {
          elemType = itLocal->second.typeTemplateArg;
          return true;
        }
      }
    }
    if (arg.kind() == Expr::Kind::Call) {
      std::string collection;
      if (state_.defMap.find(nameResolver_.resolveCalleePath(arg)) != state_.defMap.end()) {
        return false;
      }
      if (getBuiltinCollectionName(arg, collection) &&
          (collection == "array" || collection == "vector") && arg.templateArgs().size() == 1) {
        elemType = arg.templateArgs().front();
        return true;
      }
    }
    return false;
  };
  auto resolveBufferElemType = [&](const Expr &arg, std::string &elemType) -> bool {
    auto isBufferTypeNameText = [&](const std::string &typeNameText) {
      const std::string normalized = normalizeBindingTypeName(typeNameText);
      return normalized == "Buffer" || normalized == "std/gfx/Buffer" ||
             normalized == "std/gfx/experimental/Buffer";
    };
    auto resolveReferenceBufferType = [&](const std::string &typeName,
                                          const std::string &typeTemplateArg,
                                          std::string &elemTypeOut) -> bool {
      if ((typeName != "Reference" && typeName != "Pointer") || typeTemplateArg.empty()) {
        return false;
      }
      std::string base;
      std::string nestedArg;
      if (!splitTemplateTypeName(typeTemplateArg, base, nestedArg) || !isBufferTypeNameText(base) ||
          nestedArg.empty()) {
        return false;
      }
      elemTypeOut = nestedArg;
      return true;
    };
    auto resolveArgsPackReferenceBufferType = [&](const std::string &typeName,
                                                  const std::string &typeTemplateArg,
                                                  std::string &elemTypeOut) -> bool {
      if (typeName != "args" || typeTemplateArg.empty()) {
        return false;
      }
      std::string base;
      std::string nestedArg;
      if (!splitTemplateTypeName(typeTemplateArg, base, nestedArg) ||
          (normalizeBindingTypeName(base) != "Reference" && normalizeBindingTypeName(base) != "Pointer") ||
          nestedArg.empty()) {
        return false;
      }
      return resolveReferenceBufferType(base, nestedArg, elemTypeOut);
    };
    auto resolveIndexedArgsPackValueBuffer = [&](const Expr &targetExpr, std::string &elemTypeOut) -> bool {
      std::string accessName;
      if (targetExpr.kind() != Expr::Kind::Call ||
          !getBuiltinArrayAccessName(targetExpr, accessName) || targetExpr.args().size() != 2 ||
          targetExpr.args().front().kind() != Expr::Kind::Name) {
        return false;
      }
      const std::string &targetName = targetExpr.args().front().name();
      auto resolveBinding = [&](const BindingInfo &binding) {
        std::string packElemType;
        std::string base;
        return getArgsPackElementType(binding, packElemType) &&
               splitTemplateTypeName(normalizeBindingTypeName(packElemType), base, elemTypeOut) &&
               isBufferTypeNameText(base);
      };
      if (const BindingInfo *paramBinding = findParamBinding(params, targetName)) {
        return resolveBinding(*paramBinding);
      }
      auto itLocal = locals.find(targetName);
      return itLocal != locals.end() && resolveBinding(itLocal->second);
    };
    auto resolveIndexedArgsPackReferenceBuffer = [&](const Expr &targetExpr, std::string &elemTypeOut) -> bool {
      std::string accessName;
      if (targetExpr.kind() != Expr::Kind::Call ||
          !getBuiltinArrayAccessName(targetExpr, accessName) || targetExpr.args().size() != 2 ||
          targetExpr.args().front().kind() != Expr::Kind::Name) {
        return false;
      }
      const std::string &targetName = targetExpr.args().front().name();
      if (const BindingInfo *paramBinding = findParamBinding(params, targetName)) {
        if (resolveArgsPackReferenceBufferType(paramBinding->typeName, paramBinding->typeTemplateArg, elemTypeOut)) {
          return true;
        }
      }
      auto itLocal = locals.find(targetName);
      return itLocal != locals.end() &&
             resolveArgsPackReferenceBufferType(itLocal->second.typeName, itLocal->second.typeTemplateArg, elemTypeOut);
    };
    if (arg.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, arg.name())) {
        if (isBufferTypeNameText(paramBinding->typeName) && !paramBinding->typeTemplateArg.empty()) {
          elemType = paramBinding->typeTemplateArg;
          return true;
        }
      }
      auto itLocal = locals.find(arg.name());
      if (itLocal != locals.end()) {
        if (isBufferTypeNameText(itLocal->second.typeName) && !itLocal->second.typeTemplateArg.empty()) {
          elemType = itLocal->second.typeTemplateArg;
          return true;
        }
      }
    }
    if (arg.kind() == Expr::Kind::Call) {
      if (resolveIndexedArgsPackValueBuffer(arg, elemType)) {
        return true;
      }
      if (isSimpleCallName(arg, "dereference") && arg.args().size() == 1) {
        const Expr &targetExpr = arg.args().front();
        if (targetExpr.kind() == Expr::Kind::Name) {
          if (const BindingInfo *paramBinding = findParamBinding(params, targetExpr.name())) {
            if (resolveReferenceBufferType(paramBinding->typeName, paramBinding->typeTemplateArg, elemType)) {
              return true;
            }
          }
          auto itLocal = locals.find(targetExpr.name());
          if (itLocal != locals.end() &&
              resolveReferenceBufferType(itLocal->second.typeName, itLocal->second.typeTemplateArg, elemType)) {
            return true;
          }
        }
        if (resolveIndexedArgsPackReferenceBuffer(targetExpr, elemType)) {
          return true;
        }
      }
      if (isSimpleCallName(arg, "buffer") && arg.templateArgs().size() == 1) {
        elemType = arg.templateArgs().front();
        return true;
      }
      if (isSimpleCallName(arg, "upload") && arg.args().size() == 1) {
        return resolveArrayElemType(arg.args().front(), elemType);
      }
    }
    return false;
  };

  if (isSimpleCallName(stmt, "dispatch")) {
    handled = true;
    if (state_.currentValidationState.context.definitionIsCompute) {
      return failStatementDiagnostic("dispatch is not allowed in compute definitions");
    }
    if (!effectChecker_.requireEffect("gpu_dispatch", effectCallerContext())) {
      return failStatementDiagnostic("dispatch requires gpu_dispatch effect");
    }
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic("dispatch does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic("dispatch does not accept block arguments");
    }
    if (stmt.args().size() < 4) {
      return failStatementDiagnostic("dispatch requires kernel and three dimension arguments");
    }
    if (stmt.args().front().kind() != Expr::Kind::Name) {
      return failStatementDiagnostic("dispatch requires kernel name as first argument");
    }
    const Expr &kernelExpr = stmt.args().front();
    const std::string kernelPath = nameResolver_.resolveCalleePath(kernelExpr);
    auto defIt = state_.defMap.find(kernelPath);
    if (defIt == state_.defMap.end()) {
      return failStatementDiagnostic("unknown kernel: " + kernelPath);
    }
    bool isCompute = false;
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name == "compute") {
        isCompute = true;
        break;
      }
    }
    if (!isCompute) {
      return failStatementDiagnostic("dispatch requires compute definition: " + kernelPath);
    }
    for (size_t i = 1; i <= 3; ++i) {
      if (!exprs_.validateExpr(params, locals, stmt.args()[i])) {
        return false;
      }
      ReturnKind dimKind = inference_.inferExprReturnKind(stmt.args()[i], params, locals);
      if (!isIntegerKind(dimKind)) {
        return failStatementDiagnostic("dispatch dimensions require integer expressions");
      }
    }
    const auto &kernelParams = state_.paramsByDef[kernelPath];
    size_t trailingArgsPackIndex = kernelParams.size();
    const bool hasTrailingArgsPack = findTrailingArgsPackParameter(kernelParams, trailingArgsPackIndex, nullptr);
    const size_t minDispatchArgs = (hasTrailingArgsPack ? trailingArgsPackIndex : kernelParams.size()) + 4;
    if ((!hasTrailingArgsPack && stmt.args().size() != minDispatchArgs) ||
        (hasTrailingArgsPack && stmt.args().size() < minDispatchArgs)) {
      return failStatementDiagnostic("dispatch argument count mismatch for " + kernelPath);
    }
    for (size_t i = 4; i < stmt.args().size(); ++i) {
      if (!exprs_.validateExpr(params, locals, stmt.args()[i])) {
        return false;
      }
    }
    return true;
  }

  if (isSimpleCallName(stmt, "buffer_store")) {
    handled = true;
    if (!state_.currentValidationState.context.definitionIsCompute &&
        !isStdlibBufferStoreWrapperDefinitionPath(
            state_.currentValidationState.context.definitionPath)) {
      return failStatementDiagnostic("buffer_store requires a compute definition");
    }
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic("buffer_store does not accept template arguments");
    }
    if (stmt.args().size() != 3) {
      return failStatementDiagnostic("buffer_store requires buffer, index, and value arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic("buffer_store does not accept block arguments");
    }
    if (!exprs_.validateExpr(params, locals, stmt.args()[0]) ||
        !exprs_.validateExpr(params, locals, stmt.args()[1]) ||
        !exprs_.validateExpr(params, locals, stmt.args()[2])) {
      return false;
    }
    std::string elemType;
    if (!resolveBufferElemType(stmt.args()[0], elemType)) {
      return failStatementDiagnostic("buffer_store requires Buffer input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (!isNumericOrBoolKind(elemKind)) {
      return failStatementDiagnostic("buffer_store requires numeric/bool element type");
    }
    ReturnKind indexKind = inference_.inferExprReturnKind(stmt.args()[1], params, locals);
    if (!isIntegerKind(indexKind)) {
      return failStatementDiagnostic("buffer_store requires integer index");
    }
    ReturnKind valueKind = inference_.inferExprReturnKind(stmt.args()[2], params, locals);
    if (valueKind != ReturnKind::Unknown && valueKind != elemKind) {
      return failStatementDiagnostic("buffer_store value type mismatch");
    }
    return true;
  }

  if (isSimpleCallName(stmt, "atomic_add_f32") || isSimpleCallName(stmt, "atomic_add_i32")) {
    handled = true;
    const bool isFloat = isSimpleCallName(stmt, "atomic_add_f32");
    const std::string callLabel = isFloat ? "atomic_add_f32" : "atomic_add_i32";
    const ReturnKind expectedElem = isFloat ? ReturnKind::Float32 : ReturnKind::Int;
    if (!state_.currentValidationState.context.definitionIsCompute) {
      return failStatementDiagnostic(callLabel + " requires a compute definition");
    }
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic(callLabel + " does not accept template arguments");
    }
    if (stmt.args().size() != 3) {
      return failStatementDiagnostic(callLabel + " requires buffer, index, and delta arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic(callLabel + " does not accept block arguments");
    }
    if (!exprs_.validateExpr(params, locals, stmt.args()[0]) ||
        !exprs_.validateExpr(params, locals, stmt.args()[1]) ||
        !exprs_.validateExpr(params, locals, stmt.args()[2])) {
      return false;
    }
    std::string elemType;
    if (!resolveBufferElemType(stmt.args()[0], elemType)) {
      return failStatementDiagnostic(callLabel + " requires Buffer input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (elemKind != expectedElem) {
      return failStatementDiagnostic(callLabel +
                                     (isFloat ? " requires Buffer<f32>" : " requires Buffer<i32>"));
    }
    ReturnKind indexKind = inference_.inferExprReturnKind(stmt.args()[1], params, locals);
    if (!isIntegerKind(indexKind)) {
      return failStatementDiagnostic(callLabel + " requires integer index");
    }
    ReturnKind valueKind = inference_.inferExprReturnKind(stmt.args()[2], params, locals);
    if (valueKind != ReturnKind::Unknown && valueKind != expectedElem) {
      return failStatementDiagnostic(callLabel + " value type mismatch");
    }
    return true;
  }

  if (isSimpleCallName(stmt, "accel_intersect_triangles")) {
    handled = true;
    if (!state_.currentValidationState.context.definitionIsCompute) {
      return failStatementDiagnostic("accel_intersect_triangles requires a compute definition");
    }
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic(
          "accel_intersect_triangles does not accept template arguments");
    }
    if (stmt.args().size() != 17) {
      return failStatementDiagnostic("accel_intersect_triangles requires 17 arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic("accel_intersect_triangles does not accept block arguments");
    }
    for (const auto &arg : stmt.args()) {
      if (!exprs_.validateExpr(params, locals, arg)) {
        return false;
      }
    }
    auto checkBuf = [&](size_t idx, ReturnKind expected, const char *label) -> bool {
      std::string elemType;
      if (!resolveBufferElemType(stmt.args()[idx], elemType) ||
          returnKindForTypeName(elemType) != expected) {
        return failStatementDiagnostic(std::string("accel_intersect_triangles ") + label);
      }
      return true;
    };
    if (!checkBuf(0, ReturnKind::Float32, "requires Buffer<f32> triangle vertex buffer") ||
        !checkBuf(11, ReturnKind::Float32, "requires Buffer<f32> output float buffer") ||
        !checkBuf(15, ReturnKind::Int, "requires Buffer<i32> output int buffer")) {
      return false;
    }
    const size_t intIndices[] = {1, 10, 12, 13, 14, 16};
    for (const size_t idx : intIndices) {
      if (!isIntegerKind(inference_.inferExprReturnKind(stmt.args()[idx], params, locals))) {
        return failStatementDiagnostic("accel_intersect_triangles requires integer index/count");
      }
    }
    for (size_t idx = 2; idx <= 9; ++idx) {
      const ReturnKind rk = inference_.inferExprReturnKind(stmt.args()[idx], params, locals);
      if (rk != ReturnKind::Unknown && rk != ReturnKind::Float32) {
        return failStatementDiagnostic("accel_intersect_triangles requires f32 ray parameters");
      }
    }
    return true;
  }

  PathSpaceBuiltin pathSpaceBuiltin;
  if (getPathSpaceBuiltin(stmt, pathSpaceBuiltin) &&
      state_.defMap.find(nameResolver_.resolveCalleePath(stmt)) == state_.defMap.end()) {
    handled = true;
    if (hasNamedArguments(stmt.argNames())) {
      return failStatementDiagnostic("named arguments not supported for builtin calls");
    }
    if (!stmt.templateArgs().empty()) {
      return failStatementDiagnostic(pathSpaceBuiltin.name + " does not accept template arguments");
    }
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      return failStatementDiagnostic(pathSpaceBuiltin.name + " does not accept block arguments");
    }
    if (stmt.args().size() != pathSpaceBuiltin.argumentCount) {
      return failStatementDiagnostic(pathSpaceBuiltin.name + " requires exactly " +
                                    std::to_string(pathSpaceBuiltin.argumentCount) + " argument" +
                                    (pathSpaceBuiltin.argumentCount == 1 ? "" : "s"));
    }
    if (!effectChecker_.requireEffect(pathSpaceBuiltin.requiredEffect, effectCallerContext())) {
      return failStatementDiagnostic(pathSpaceBuiltin.name + " requires " + pathSpaceBuiltin.requiredEffect +
                                    " effect");
    }
    auto isStringExpr = [&](const Expr &candidate) -> bool {
      if (candidate.kind() == Expr::Kind::StringLiteral) {
        return true;
      }
      auto isStringTypeName = [&](const std::string &typeName) -> bool {
        return normalizeBindingTypeName(typeName) == "string";
      };
      auto isStringArrayBinding = [&](const BindingInfo &binding) -> bool {
        if (binding.typeName != "array" && binding.typeName != "vector") {
          return false;
        }
        return isStringTypeName(binding.typeTemplateArg);
      };
      auto isStringMapBinding = [&](const BindingInfo &binding) -> bool {
        std::string keyType;
        std::string valueType;
        if (!extractKeyValueCollectionTypes(binding, keyType, valueType)) {
          return false;
        }
        return isStringTypeName(valueType);
      };
      auto isStringCollectionTarget = [&](const Expr &target) -> bool {
        if (target.kind() == Expr::Kind::Name) {
          if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
            return isStringArrayBinding(*paramBinding) || isStringMapBinding(*paramBinding);
          }
          auto it = locals.find(target.name());
          if (it != locals.end()) {
            return isStringArrayBinding(it->second) || isStringMapBinding(it->second);
          }
        }
        if (target.kind() == Expr::Kind::Call) {
          std::string collection;
          if (state_.defMap.find(nameResolver_.resolveCalleePath(target)) != state_.defMap.end()) {
            return false;
          }
          if (!getBuiltinCollectionName(target, collection)) {
            return false;
          }
          if ((collection == "array" || collection == "vector") &&
              target.templateArgs().size() == 1) {
            return isStringTypeName(target.templateArgs().front());
          }
          if (collection == "map" && target.templateArgs().size() == 2) {
            return isStringTypeName(target.templateArgs()[1]);
          }
        }
        return false;
      };
      if (candidate.kind() == Expr::Kind::Name) {
        if (const BindingInfo *paramBinding = findParamBinding(params, candidate.name())) {
          return isStringTypeName(paramBinding->typeName);
        }
        auto it = locals.find(candidate.name());
        return it != locals.end() && isStringTypeName(it->second.typeName);
      }
      if (candidate.kind() == Expr::Kind::Call) {
        std::string accessName;
        if (state_.defMap.find(nameResolver_.resolveCalleePath(candidate)) == state_.defMap.end() &&
            getBuiltinArrayAccessName(candidate, accessName) && candidate.args().size() == 2) {
          return isStringCollectionTarget(candidate.args().front());
        }
      }
      return false;
    };
    if (!isStringExpr(stmt.args().front())) {
      return failStatementDiagnostic(pathSpaceBuiltin.name + " requires string path argument");
    }
    for (const auto &arg : stmt.args()) {
      if (!exprs_.validateExpr(params, locals, arg)) {
        return false;
      }
    }
    return true;
  }

  return true;
}

} // namespace primec::semantics
