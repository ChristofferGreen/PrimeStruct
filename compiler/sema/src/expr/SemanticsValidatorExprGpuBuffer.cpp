#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "primec/support/GpuMathOps.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace primec::semantics {
namespace {

bool isIntegerReturnKind(ReturnKind kind) {
  return isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind);
}

bool isNumericOrBoolReturnKind(ReturnKind kind) {
  return isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind) ||
         kind == ReturnKind::Float32 || kind == ReturnKind::Float64 || kind == ReturnKind::Bool;
}

bool isStdlibBufferLoadWrapperDefinitionPath(std::string_view path) {
  return primec::stdlibSurfaceCanonicalHelperPath(
             primec::StdlibSurfaceId::GfxBufferHelpers, path) ==
         "/std/gfx/Buffer/load";
}

bool isStdlibBufferStoreWrapperDefinitionPath(std::string_view path) {
  return primec::stdlibSurfaceCanonicalHelperPath(
             primec::StdlibSurfaceId::GfxBufferHelpers, path) ==
         "/std/gfx/Buffer/store";
}

} // namespace

bool TypeCheckerExprs::validateExprGpuBufferBuiltins(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    bool &handledOut) {
  auto failGpuBufferDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  handledOut = false;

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
    auto resolveReferenceBufferType =
        [&](const std::string &typeName, const std::string &typeTemplateArg,
            std::string &elemTypeOut) -> bool {
      if ((typeName != "Reference" && typeName != "Pointer") ||
          typeTemplateArg.empty()) {
        return false;
      }
      std::string base;
      std::string nestedArg;
      if (!splitTemplateTypeName(typeTemplateArg, base, nestedArg) ||
          normalizeBindingTypeName(base) != "Buffer" || nestedArg.empty()) {
        return false;
      }
      elemTypeOut = nestedArg;
      return true;
    };
    auto resolveArgsPackReferenceBufferType =
        [&](const std::string &typeName, const std::string &typeTemplateArg,
            std::string &elemTypeOut) -> bool {
      if (typeName != "args" || typeTemplateArg.empty()) {
        return false;
      }
      std::string base;
      std::string nestedArg;
      if (!splitTemplateTypeName(typeTemplateArg, base, nestedArg) ||
          (normalizeBindingTypeName(base) != "Reference" &&
           normalizeBindingTypeName(base) != "Pointer") ||
          nestedArg.empty()) {
        return false;
      }
      return resolveReferenceBufferType(base, nestedArg, elemTypeOut);
    };
    auto resolveIndexedArgsPackReferenceBuffer =
        [&](const Expr &targetExpr, std::string &elemTypeOut) -> bool {
      std::string accessName;
      if (targetExpr.kind() != Expr::Kind::Call ||
          !getBuiltinArrayAccessName(targetExpr, accessName) || targetExpr.args().size() != 2 ||
          targetExpr.args().front().kind() != Expr::Kind::Name) {
        return false;
      }
      const std::string &targetName = targetExpr.args().front().name();
      if (const BindingInfo *paramBinding = findParamBinding(params, targetName)) {
        if (resolveArgsPackReferenceBufferType(paramBinding->typeName,
                                               paramBinding->typeTemplateArg,
                                               elemTypeOut)) {
          return true;
        }
      }
      auto itLocal = locals.find(targetName);
      return itLocal != locals.end() &&
             resolveArgsPackReferenceBufferType(itLocal->second.typeName,
                                                itLocal->second.typeTemplateArg,
                                                elemTypeOut);
    };
    auto resolveIndexedArgsPackValueBuffer =
        [&](const Expr &targetExpr, std::string &elemTypeOut) -> bool {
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
               splitTemplateTypeName(normalizeBindingTypeName(packElemType),
                                     base, elemTypeOut) &&
               normalizeBindingTypeName(base) == "Buffer";
      };
      if (const BindingInfo *paramBinding = findParamBinding(params, targetName)) {
        return resolveBinding(*paramBinding);
      }
      auto itLocal = locals.find(targetName);
      return itLocal != locals.end() && resolveBinding(itLocal->second);
    };

    if (arg.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, arg.name())) {
        if (normalizeBindingTypeName(paramBinding->typeName) == "Buffer" &&
            !paramBinding->typeTemplateArg.empty()) {
          elemType = paramBinding->typeTemplateArg;
          return true;
        }
      }
      auto itLocal = locals.find(arg.name());
      if (itLocal != locals.end()) {
        if (normalizeBindingTypeName(itLocal->second.typeName) == "Buffer" &&
            !itLocal->second.typeTemplateArg.empty()) {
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
            if (resolveReferenceBufferType(paramBinding->typeName,
                                           paramBinding->typeTemplateArg,
                                           elemType)) {
              return true;
            }
          }
          auto itLocal = locals.find(targetExpr.name());
          if (itLocal != locals.end() &&
              resolveReferenceBufferType(itLocal->second.typeName,
                                         itLocal->second.typeTemplateArg,
                                         elemType)) {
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

  if (isSimpleCallName(expr, "dispatch")) {
    handledOut = true;
    if (state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic("dispatch is not allowed in compute definitions");
    }
    if (!effectChecker_.requireEffect("gpu_dispatch", effectCallerContext())) {
      return failGpuBufferDiagnostic("dispatch requires gpu_dispatch effect");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic("dispatch does not accept template arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("dispatch does not accept block arguments");
    }
    if (expr.args().size() < 4) {
      return failGpuBufferDiagnostic("dispatch requires kernel and three dimension arguments");
    }
    if (expr.args().front().kind() != Expr::Kind::Name) {
      return failGpuBufferDiagnostic("dispatch requires kernel name as first argument");
    }
    const Expr &kernelExpr = expr.args().front();
    const std::string kernelPath = nameResolver_.resolveCalleePath(kernelExpr);
    auto defIt = state_.defMap.find(kernelPath);
    if (defIt == state_.defMap.end()) {
      return failGpuBufferDiagnostic("unknown kernel: " + kernelPath);
    }
    bool isCompute = false;
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name == "compute") {
        isCompute = true;
        break;
      }
    }
    if (!isCompute) {
      return failGpuBufferDiagnostic("dispatch requires compute definition: " + kernelPath);
    }
    for (size_t i = 1; i <= 3; ++i) {
      if (!validateExpr(params, locals, expr.args()[i])) {
        return false;
      }
      ReturnKind dimKind = inference_.inferExprReturnKind(expr.args()[i], params, locals);
      if (!isIntegerReturnKind(dimKind)) {
        return failGpuBufferDiagnostic("dispatch dimensions require integer expressions");
      }
    }
    const auto &kernelParams = state_.paramsByDef[kernelPath];
    size_t trailingArgsPackIndex = kernelParams.size();
    const bool hasTrailingArgsPack =
        findTrailingArgsPackParameter(kernelParams, trailingArgsPackIndex, nullptr);
    const size_t minDispatchArgs =
        (hasTrailingArgsPack ? trailingArgsPackIndex : kernelParams.size()) + 4;
    if ((!hasTrailingArgsPack && expr.args().size() != minDispatchArgs) ||
        (hasTrailingArgsPack && expr.args().size() < minDispatchArgs)) {
      return failGpuBufferDiagnostic("dispatch argument count mismatch for " + kernelPath);
    }
    for (size_t i = 4; i < expr.args().size(); ++i) {
      if (!validateExpr(params, locals, expr.args()[i])) {
        return false;
      }
    }
    return true;
  }
  if (!expr.isMethodCall && isSimpleCallName(expr, "buffer") && expr.templateArgs().size() == 1 &&
      state_.defMap.find(nameResolver_.resolveCalleePath(expr)) == state_.defMap.end()) {
    handledOut = true;
    if (state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic("buffer is not allowed in compute definitions");
    }
    if (!effectChecker_.requireEffect("gpu_dispatch", effectCallerContext())) {
      return failGpuBufferDiagnostic("buffer requires gpu_dispatch effect");
    }
    if (expr.templateArgs().size() != 1) {
      return failGpuBufferDiagnostic("buffer requires exactly one template argument");
    }
    if (expr.args().size() != 1) {
      return failGpuBufferDiagnostic("buffer requires exactly one argument");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("buffer does not accept block arguments");
    }
    if (!validateExpr(params, locals, expr.args().front())) {
      return false;
    }
    ReturnKind countKind = inference_.inferExprReturnKind(expr.args().front(), params, locals);
    if (!isIntegerReturnKind(countKind)) {
      return failGpuBufferDiagnostic("buffer size requires integer expression");
    }
    ReturnKind elemKind = returnKindForTypeName(expr.templateArgs().front());
    if (!isNumericOrBoolReturnKind(elemKind)) {
      return failGpuBufferDiagnostic("buffer requires numeric/bool element type");
    }
    return true;
  }
  if (isSimpleCallName(expr, "upload")) {
    handledOut = true;
    if (state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic("upload is not allowed in compute definitions");
    }
    if (!effectChecker_.requireEffect("gpu_dispatch", effectCallerContext())) {
      return failGpuBufferDiagnostic("upload requires gpu_dispatch effect");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic("upload does not accept template arguments");
    }
    if (expr.args().size() != 1) {
      return failGpuBufferDiagnostic("upload requires exactly one argument");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("upload does not accept block arguments");
    }
    if (!validateExpr(params, locals, expr.args().front())) {
      return false;
    }
    std::string elemType;
    if (!resolveArrayElemType(expr.args().front(), elemType)) {
      return failGpuBufferDiagnostic("upload requires array or vector input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (!isNumericOrBoolReturnKind(elemKind)) {
      return failGpuBufferDiagnostic("upload requires numeric/bool element type");
    }
    return true;
  }
  if (isSimpleCallName(expr, "readback_vector")) {
    handledOut = true;
    if (state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic("readback_vector is not allowed in compute definitions");
    }
    if (!effectChecker_.requireEffect("gpu_dispatch", effectCallerContext())) {
      return failGpuBufferDiagnostic("readback_vector requires gpu_dispatch effect");
    }
    if (!effectChecker_.requireEffect("heap_alloc", effectCallerContext())) {
      return failGpuBufferDiagnostic("readback_vector requires heap_alloc effect");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic("readback_vector does not accept template arguments");
    }
    if (expr.args().size() != 1) {
      return failGpuBufferDiagnostic("readback_vector requires exactly one argument");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("readback_vector does not accept block arguments");
    }
    if (!validateExpr(params, locals, expr.args().front())) {
      return false;
    }
    std::string elemType;
    if (!resolveBufferElemType(expr.args().front(), elemType)) {
      return failGpuBufferDiagnostic("readback_vector requires Buffer input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (!isNumericOrBoolReturnKind(elemKind)) {
      return failGpuBufferDiagnostic("readback_vector requires numeric/bool element type");
    }
    return true;
  }
  if (isSimpleCallName(expr, "readback")) {
    handledOut = true;
    if (state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic("readback is not allowed in compute definitions");
    }
    if (!effectChecker_.requireEffect("gpu_dispatch", effectCallerContext())) {
      return failGpuBufferDiagnostic("readback requires gpu_dispatch effect");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic("readback does not accept template arguments");
    }
    if (expr.args().size() != 1) {
      return failGpuBufferDiagnostic("readback requires exactly one argument");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("readback does not accept block arguments");
    }
    if (!validateExpr(params, locals, expr.args().front())) {
      return false;
    }
    std::string elemType;
    if (!resolveBufferElemType(expr.args().front(), elemType)) {
      return failGpuBufferDiagnostic("readback requires Buffer input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (!isNumericOrBoolReturnKind(elemKind)) {
      return failGpuBufferDiagnostic("readback requires numeric/bool element type");
    }
    return true;
  }
  if (isSimpleCallName(expr, "buffer_load")) {
    handledOut = true;
    if (!state_.currentValidationState.context.definitionIsCompute &&
        !isStdlibBufferLoadWrapperDefinitionPath(
            state_.currentValidationState.context.definitionPath)) {
      return failGpuBufferDiagnostic("buffer_load requires a compute definition");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic("buffer_load does not accept template arguments");
    }
    if (expr.args().size() != 2) {
      return failGpuBufferDiagnostic("buffer_load requires buffer and index arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("buffer_load does not accept block arguments");
    }
    if (!validateExpr(params, locals, expr.args()[0]) ||
        !validateExpr(params, locals, expr.args()[1])) {
      return false;
    }
    std::string elemType;
    if (!resolveBufferElemType(expr.args()[0], elemType)) {
      return failGpuBufferDiagnostic("buffer_load requires Buffer input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (!isNumericOrBoolReturnKind(elemKind)) {
      return failGpuBufferDiagnostic("buffer_load requires numeric/bool element type");
    }
    ReturnKind indexKind = inference_.inferExprReturnKind(expr.args()[1], params, locals);
    if (!isIntegerReturnKind(indexKind)) {
      return failGpuBufferDiagnostic("buffer_load requires integer index");
    }
    return true;
  }
  if (isSimpleCallName(expr, "buffer_store")) {
    handledOut = true;
    if (!state_.currentValidationState.context.definitionIsCompute &&
        !isStdlibBufferStoreWrapperDefinitionPath(
            state_.currentValidationState.context.definitionPath)) {
      return failGpuBufferDiagnostic("buffer_store requires a compute definition");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic("buffer_store does not accept template arguments");
    }
    if (expr.args().size() != 3) {
      return failGpuBufferDiagnostic("buffer_store requires buffer, index, and value arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("buffer_store does not accept block arguments");
    }
    if (!validateExpr(params, locals, expr.args()[0]) ||
        !validateExpr(params, locals, expr.args()[1]) ||
        !validateExpr(params, locals, expr.args()[2])) {
      return false;
    }
    std::string elemType;
    if (!resolveBufferElemType(expr.args()[0], elemType)) {
      return failGpuBufferDiagnostic("buffer_store requires Buffer input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (!isNumericOrBoolReturnKind(elemKind)) {
      return failGpuBufferDiagnostic("buffer_store requires numeric/bool element type");
    }
    ReturnKind indexKind = inference_.inferExprReturnKind(expr.args()[1], params, locals);
    if (!isIntegerReturnKind(indexKind)) {
      return failGpuBufferDiagnostic("buffer_store requires integer index");
    }
    ReturnKind valueKind = inference_.inferExprReturnKind(expr.args()[2], params, locals);
    if (valueKind != ReturnKind::Unknown && valueKind != elemKind) {
      return failGpuBufferDiagnostic("buffer_store value type mismatch");
    }
    return true;
  }
  if (isSimpleCallName(expr, "atomic_add_f32") || isSimpleCallName(expr, "atomic_add_i32")) {
    handledOut = true;
    const bool isFloat = isSimpleCallName(expr, "atomic_add_f32");
    const std::string callLabel = isFloat ? "atomic_add_f32" : "atomic_add_i32";
    const ReturnKind expectedElem = isFloat ? ReturnKind::Float32 : ReturnKind::Int;
    if (!state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic(callLabel + " requires a compute definition");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic(callLabel + " does not accept template arguments");
    }
    if (expr.args().size() != 3) {
      return failGpuBufferDiagnostic(callLabel + " requires buffer, index, and delta arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic(callLabel + " does not accept block arguments");
    }
    if (!validateExpr(params, locals, expr.args()[0]) ||
        !validateExpr(params, locals, expr.args()[1]) ||
        !validateExpr(params, locals, expr.args()[2])) {
      return false;
    }
    std::string elemType;
    if (!resolveBufferElemType(expr.args()[0], elemType)) {
      return failGpuBufferDiagnostic(callLabel + " requires Buffer input");
    }
    ReturnKind elemKind = returnKindForTypeName(elemType);
    if (elemKind != expectedElem) {
      return failGpuBufferDiagnostic(callLabel +
                                     (isFloat ? " requires Buffer<f32>" : " requires Buffer<i32>"));
    }
    ReturnKind indexKind = inference_.inferExprReturnKind(expr.args()[1], params, locals);
    if (!isIntegerReturnKind(indexKind)) {
      return failGpuBufferDiagnostic(callLabel + " requires integer index");
    }
    ReturnKind valueKind = inference_.inferExprReturnKind(expr.args()[2], params, locals);
    if (valueKind != ReturnKind::Unknown && valueKind != expectedElem) {
      return failGpuBufferDiagnostic(callLabel + " value type mismatch");
    }
    return true;
  }
  if (isSimpleCallName(expr, "has_raytracing")) {
    handledOut = true;
    if (state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic("has_raytracing is not allowed in compute definitions");
    }
    if (!effectChecker_.requireEffect("gpu_dispatch", effectCallerContext())) {
      return failGpuBufferDiagnostic("has_raytracing requires gpu_dispatch effect");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic("has_raytracing does not accept template arguments");
    }
    if (!expr.args().empty()) {
      return failGpuBufferDiagnostic("has_raytracing does not accept arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("has_raytracing does not accept block arguments");
    }
    return true;
  }
  if (isSimpleCallName(expr, "accel_intersect_triangles")) {
    handledOut = true;
    if (!state_.currentValidationState.context.definitionIsCompute) {
      return failGpuBufferDiagnostic("accel_intersect_triangles requires a compute definition");
    }
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic(
          "accel_intersect_triangles does not accept template arguments");
    }
    if (expr.args().size() != 17) {
      return failGpuBufferDiagnostic("accel_intersect_triangles requires 17 arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic("accel_intersect_triangles does not accept block arguments");
    }
    for (const auto &arg : expr.args()) {
      if (!validateExpr(params, locals, arg)) {
        return false;
      }
    }
    auto checkBuf = [&](size_t idx, ReturnKind expected, const char *label) -> bool {
      std::string elemType;
      if (!resolveBufferElemType(expr.args()[idx], elemType) ||
          returnKindForTypeName(elemType) != expected) {
        return failGpuBufferDiagnostic(std::string("accel_intersect_triangles ") + label);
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
      if (!isIntegerReturnKind(inference_.inferExprReturnKind(expr.args()[idx], params, locals))) {
        return failGpuBufferDiagnostic("accel_intersect_triangles requires integer index/count");
      }
    }
    for (size_t idx = 2; idx <= 9; ++idx) {
      const ReturnKind rk = inference_.inferExprReturnKind(expr.args()[idx], params, locals);
      if (rk != ReturnKind::Unknown && rk != ReturnKind::Float32) {
        return failGpuBufferDiagnostic("accel_intersect_triangles requires f32 ray parameters");
      }
    }
    return true;
  }

  if (const auto gpuMath = matchGpuMathCallName(expr.name(), expr.namespacePrefix())) {
    handledOut = true;
    const std::string label(gpuMath->stdPath);
    if (!expr.templateArgs().empty()) {
      return failGpuBufferDiagnostic(label + " does not accept template arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failGpuBufferDiagnostic(label + " does not accept block arguments");
    }
    if (expr.args().size() != gpuMath->arity) {
      return failGpuBufferDiagnostic(label + " requires " + std::to_string(gpuMath->arity) +
                                     " argument(s)");
    }
    for (const auto &arg : expr.args()) {
      if (!validateExpr(params, locals, arg)) {
        return false;
      }
      const ReturnKind rk = inference_.inferExprReturnKind(arg, params, locals);
      if (rk != ReturnKind::Unknown && rk != ReturnKind::Float32) {
        return failGpuBufferDiagnostic(label + " requires f32 arguments");
      }
    }
    return true;
  }

  return true;
}

} // namespace primec::semantics
