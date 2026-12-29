#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec::semantics {
namespace {

ReturnKind normalizeMemoryIndexKind(ReturnKind kind) {
  if (kind == ReturnKind::Bool) {
    return ReturnKind::Int;
  }
  return kind;
}

bool isSupportedMemoryIndexKind(ReturnKind kind) {
  return isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind);
}

} // namespace

bool TypeCheckerExprs::validateExprScalarPointerMemoryBuiltins(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    bool &handledOut) {
  handledOut = false;
  auto returnKindForBinding = [](const BindingInfo &binding) -> ReturnKind {
    if (binding.typeName == "Reference") {
      std::string base;
      std::string arg;
      if (splitTemplateTypeName(binding.typeTemplateArg, base, arg) && base == "array") {
        std::vector<std::string> args;
        if (splitTopLevelTemplateArgs(arg, args) && args.size() == 1) {
          return ReturnKind::Array;
        }
      }
      return returnKindForTypeName(binding.typeTemplateArg);
    }
    return returnKindForTypeName(binding.typeName);
  };
  auto failScalarPointerMemoryBuiltin = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  auto isIntegerExpr = [&](const Expr &arg) -> bool {
    ReturnKind kind = inference_.inferExprReturnKind(arg, params, locals);
    if (isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind)) {
      return true;
    }
    if (kind == ReturnKind::Bool || kind == ReturnKind::Float32 || kind == ReturnKind::Float64 ||
        kind == ReturnKind::String || kind == ReturnKind::Void || kind == ReturnKind::Array) {
      return false;
    }
    if (kind == ReturnKind::Unknown) {
      if (arg.kind() == Expr::Kind::FloatLiteral || arg.kind() == Expr::Kind::StringLiteral ||
          arg.kind() == Expr::Kind::BoolLiteral) {
        return false;
      }
      if (isPointerExpr(arg, params, locals)) {
        return false;
      }
      if (arg.kind() == Expr::Kind::Name) {
        if (const BindingInfo *paramBinding = findParamBinding(params, arg.name())) {
          ReturnKind paramKind = returnKindForBinding(*paramBinding);
          return isSignedIntegerReturnKind(paramKind) || isUnsignedIntegerReturnKind(paramKind);
        }
        auto it = locals.find(arg.name());
        if (it != locals.end()) {
          ReturnKind localKind = returnKindForBinding(it->second);
          return isSignedIntegerReturnKind(localKind) || isUnsignedIntegerReturnKind(localKind);
        }
      }
      return true;
    }
    return false;
  };
  auto isConvertibleExpr = [&](const Expr &arg) -> bool {
    ReturnKind kind = inference_.inferExprReturnKind(arg, params, locals);
    if (isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind) ||
        kind == ReturnKind::Float32 || kind == ReturnKind::Float64 || kind == ReturnKind::Bool ||
        kind == ReturnKind::Integer || kind == ReturnKind::Decimal || kind == ReturnKind::Complex) {
      return true;
    }
    if (kind == ReturnKind::Void || kind == ReturnKind::Array) {
      return false;
    }
    if (arg.kind() == Expr::Kind::StringLiteral) {
      return false;
    }
    if (isPointerExpr(arg, params, locals)) {
      return false;
    }
    if (arg.kind() == Expr::Kind::Call) {
      std::string collection;
      if (state_.defMap.find(nameResolver_.resolveCalleePath(arg)) == state_.defMap.end() &&
          getBuiltinCollectionName(arg, collection)) {
        return false;
      }
    }
    if (arg.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, arg.name())) {
        ReturnKind paramKind = returnKindForBinding(*paramBinding);
        return isSignedIntegerReturnKind(paramKind) || isUnsignedIntegerReturnKind(paramKind) ||
               paramKind == ReturnKind::Float32 || paramKind == ReturnKind::Float64 ||
               paramKind == ReturnKind::Bool || paramKind == ReturnKind::Integer ||
               paramKind == ReturnKind::Decimal || paramKind == ReturnKind::Complex;
      }
      auto it = locals.find(arg.name());
      if (it != locals.end()) {
        ReturnKind localKind = returnKindForBinding(it->second);
        return isSignedIntegerReturnKind(localKind) || isUnsignedIntegerReturnKind(localKind) ||
               localKind == ReturnKind::Float32 || localKind == ReturnKind::Float64 ||
               localKind == ReturnKind::Bool || localKind == ReturnKind::Integer ||
               localKind == ReturnKind::Decimal || localKind == ReturnKind::Complex;
      }
    }
    return true;
  };
  auto isDeclaredPointerLikeCall = [&](const Expr &candidate) -> bool {
    if (candidate.kind() != Expr::Kind::Call) {
      return false;
    }
    auto isPointerLikeBinding = [](const BindingInfo &binding) {
      const std::string normalizedType = normalizeBindingTypeName(binding.typeName);
      return normalizedType == "Pointer" || normalizedType == "Reference";
    };
    auto isImplicitSoaRefMethod = [&]() {
      const std::string normalizedName =
          !candidate.name().empty() && candidate.name().front() == '/' ? candidate.name().substr(1)
                                                                       : candidate.name();
      if (!candidate.isMethodCall || normalizedName != "ref" || candidate.args().empty()) {
        return false;
      }
      std::string elemType;
      const Expr &receiver = candidate.args().front();
      if (receiver.kind() == Expr::Kind::Name) {
        if (const BindingInfo *paramBinding = findParamBinding(params, receiver.name())) {
          return nameResolver_.extractExperimentalSoaVectorElementType(*paramBinding, elemType);
        }
        auto localIt = locals.find(receiver.name());
        return localIt != locals.end() &&
               nameResolver_.extractExperimentalSoaVectorElementType(localIt->second, elemType);
      }
      BindingInfo receiverBinding;
      std::string receiverTypeText;
      if (!inference_.inferQueryExprTypeText(receiver, params, locals, receiverTypeText)) {
        return false;
      }
      std::string base;
      std::string argText;
      const std::string normalizedType = normalizeBindingTypeName(receiverTypeText);
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        receiverBinding.typeName = normalizeBindingTypeName(base);
        receiverBinding.typeTemplateArg = argText;
      } else {
        receiverBinding.typeName = normalizedType;
        receiverBinding.typeTemplateArg.clear();
      }
      return nameResolver_.extractExperimentalSoaVectorElementType(receiverBinding, elemType);
    };
    if (isImplicitSoaRefMethod()) {
      return true;
    }
    std::string resolvedPath = nameResolver_.resolveCalleePath(candidate);
    if (candidate.isMethodCall) {
      if (candidate.args().empty()) {
        return false;
      }
      bool isBuiltin = false;
      if (!nameResolver_.resolveMethodTarget(params,
                                             locals,
                                             candidate.namespacePrefix(),
                                             candidate.args().front(),
                                             candidate.name(),
                                             resolvedPath,
                                             isBuiltin)) {
        return false;
      }
    }
    resolvedPath =
        nameResolver_.resolveExprConcreteCallPath(params, locals, candidate, resolvedPath);
    BindingInfo inferredReturn;
    if (inference_.inferResolvedDirectCallBindingType(resolvedPath, inferredReturn) &&
        isPointerLikeBinding(inferredReturn)) {
      return true;
    }
    if (inference_.inferBindingTypeFromInitializer(candidate, params, locals, inferredReturn) &&
        isPointerLikeBinding(inferredReturn)) {
      return true;
    }
    auto defIt = state_.defMap.find(resolvedPath);
    return defIt != state_.defMap.end() && defIt->second != nullptr &&
           inference_.inferDefinitionReturnBinding(*defIt->second, inferredReturn) &&
           isPointerLikeBinding(inferredReturn);
  };

  auto validateMemoryTargetType = [&](const std::string &targetType) -> bool {
    std::string targetBase;
    std::string targetArg;
    if (splitTemplateTypeName(targetType, targetBase, targetArg) &&
        normalizeBindingTypeName(targetBase) == "array") {
      return failScalarPointerMemoryBuiltin("unsupported pointer target type: " + targetType);
    }
    Expr bindingExpr;
    bindingExpr.setKind(Expr::Kind::Call);
    bindingExpr.setName("__memory_target");
    bindingExpr.setNamespacePrefix(expr.namespacePrefix());
    Transform pointerTransform;
    pointerTransform.name = "Pointer";
    pointerTransform.templateArgs.push_back(targetType);
    bindingExpr.mutableTransforms().push_back(std::move(pointerTransform));
    BindingInfo bindingInfo;
    std::optional<std::string> restrictType;
    std::string parseError;
    if (!parseBindingInfo(bindingExpr,
                          expr.namespacePrefix(),
                          state_.structNames,
                          nameResolver_.importAliases(),
                          bindingInfo,
                          restrictType,
                          parseError,
                          &state_.sumNames)) {
      return failScalarPointerMemoryBuiltin(std::move(parseError));
    }
    return true;
  };

  std::string builtinName;
  auto isKeyValueLikeCollectionExpr = [&](const Expr &candidate) -> bool {
    std::string keyType;
    std::string valueType;
    if (candidate.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, candidate.name())) {
        return extractKeyValueCollectionTypes(*paramBinding, keyType, valueType);
      }
      auto it = locals.find(candidate.name());
      return it != locals.end() &&
             extractKeyValueCollectionTypes(it->second, keyType, valueType);
    }
    if (candidate.kind() != Expr::Kind::Call) {
      return false;
    }
    std::string collectionName;
    if (getBuiltinCollectionName(candidate, collectionName) &&
        isKeyValueSurfaceTypeName(collectionName) && candidate.templateArgs().size() == 2) {
      return true;
    }
    auto defIt = state_.defMap.find(nameResolver_.resolveCalleePath(candidate));
    if (defIt != state_.defMap.end() && defIt->second != nullptr) {
      BindingInfo inferredReturn;
      if (inference_.inferDefinitionReturnBinding(*defIt->second, inferredReturn) &&
          extractKeyValueCollectionTypes(inferredReturn, keyType, valueType)) {
        return true;
      }
    }
    std::string inferredTypeText;
    return inference_.inferQueryExprTypeText(candidate, params, locals, inferredTypeText) &&
           returnsKeyValueCollectionType(inferredTypeText);
  };
  if (getBuiltinConvertName(expr, builtinName)) {
    handledOut = true;
    if (expr.templateArgs().size() != 1) {
      return failScalarPointerMemoryBuiltin("convert requires exactly one template argument");
    }
    const std::string &typeName = expr.templateArgs()[0];
    if (typeName != "int" && typeName != "i32" && typeName != "i64" && typeName != "u64" &&
        typeName != "u8" && typeName != "i8" && typeName != "i16" && typeName != "u16" &&
        typeName != "u32" && typeName != "bool" && typeName != "float" && typeName != "f32" &&
        typeName != "f64") {
      return failScalarPointerMemoryBuiltin("unsupported convert target type: " + typeName);
    }
    if (expr.args().size() != 1) {
      return failScalarPointerMemoryBuiltin("argument count mismatch for builtin " + builtinName);
    }
    if (!validateExpr(params, locals, expr.args().front())) {
      return false;
    }
    // The address of a pointer as a `u64`: only unsafe code may turn a pointer into a number (the way back is
    // `reinterpret`), so a `RawPointer<T>` can carry a valid pointer to foreign code.
    const bool pointerAddress =
        typeName == "u64" && isPointerExpr(expr.args().front(), params, locals);
    if (pointerAddress && !state_.currentValidationState.context.definitionIsUnsafe) {
      return failScalarPointerMemoryBuiltin("convert of a pointer requires an unsafe definition");
    }
    if (!pointerAddress && !isConvertibleExpr(expr.args().front())) {
      return failScalarPointerMemoryBuiltin("convert requires numeric or bool operand");
    }
    return true;
  }

  PrintBuiltin printBuiltin;
  if (getPrintBuiltin(expr, printBuiltin)) {
    handledOut = true;
    return failScalarPointerMemoryBuiltin(printBuiltin.name + " is only supported as a statement");
  }

  if (getBuiltinPointerName(expr, builtinName)) {
    handledOut = true;
    if (hasNamedArguments(expr.argNames())) {
      return failScalarPointerMemoryBuiltin("named arguments not supported for builtin calls");
    }
    if (!expr.templateArgs().empty()) {
      return failScalarPointerMemoryBuiltin("pointer helpers do not accept template arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failScalarPointerMemoryBuiltin("pointer helpers do not accept block arguments");
    }
    if (expr.args().size() != 1) {
      return failScalarPointerMemoryBuiltin("argument count mismatch for builtin " + builtinName);
    }
    if (builtinName == "location") {
      const Expr &target = expr.args().front();
      if (target.kind() != Expr::Kind::Name || host_.isEntryArgsName(target.name()) ||
          (locals.count(target.name()) == 0 && !isParam(params, target.name()))) {
        return failScalarPointerMemoryBuiltin("location requires a local binding");
      }
    }
    if (builtinName == "dereference" && isRawPointerOperand(expr.args().front(), params, locals)) {
      return failScalarPointerMemoryBuiltin("RawPointer<T> cannot be dereferenced in safe code");
    }
    if (builtinName == "dereference" && !isPointerLikeExpr(expr.args().front(), params, locals) &&
        !isDeclaredPointerLikeCall(expr.args().front())) {
      return failScalarPointerMemoryBuiltin("dereference requires a pointer or reference");
    }
    skipMutBorrowPlaceCheck_ = builtinName == "location";
    if (!validateExpr(params, locals, expr.args().front())) {
      return false;
    }
    return true;
  }

  if (getBuiltinMemoryName(expr, builtinName)) {
    if ((builtinName == "at" || builtinName == "at_unsafe") && expr.args().size() == 2 &&
        (expr.templateArgs().size() == 2 || isKeyValueLikeCollectionExpr(expr.args().front()) ||
         isKeyValueLikeCollectionExpr(expr.args()[1]))) {
      return true;
    }
    handledOut = true;
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failScalarPointerMemoryBuiltin(builtinName + " does not accept block arguments");
    }
    if (hasNamedArguments(expr.argNames())) {
      return failScalarPointerMemoryBuiltin(builtinName + " does not accept named arguments");
    }
    if (builtinName == "size_of") {
      if (expr.templateArgs().size() != 1) {
        return failScalarPointerMemoryBuiltin("size_of requires exactly one template argument");
      }
      if (!expr.args().empty()) {
        return failScalarPointerMemoryBuiltin("size_of does not take value arguments");
      }
      if (!validateMemoryTargetType(expr.templateArgs().front())) {
        return false;
      }
      return true;
    }
    if (builtinName == "alloc") {
      if (expr.templateArgs().size() != 1) {
        return failScalarPointerMemoryBuiltin("alloc requires exactly one template argument");
      }
      if (expr.args().size() != 1) {
        return failScalarPointerMemoryBuiltin("argument count mismatch for builtin alloc");
      }
      if (!validateMemoryTargetType(expr.templateArgs().front())) {
        return false;
      }
      if (!effectChecker_.requireEffect("heap_alloc", effectCallerContext())) {
        return failScalarPointerMemoryBuiltin("alloc requires heap_alloc effect");
      }
      if (!validateExpr(params, locals, expr.args().front())) {
        return false;
      }
      if (!isIntegerExpr(expr.args().front())) {
        return failScalarPointerMemoryBuiltin("alloc requires integer element count");
      }
      return true;
    }
    if (builtinName == "at") {
      if (!expr.templateArgs().empty()) {
        return failScalarPointerMemoryBuiltin("at does not accept template arguments");
      }
      if (expr.args().size() != 3) {
        return failScalarPointerMemoryBuiltin("argument count mismatch for builtin at");
      }
      if (!validateExpr(params, locals, expr.args().front())) {
        return false;
      }
      if (!isPointerExpr(expr.args().front(), params, locals)) {
        return failScalarPointerMemoryBuiltin("at requires pointer target");
      }
      if (!validateExpr(params, locals, expr.args()[1])) {
        return false;
      }
      ReturnKind indexKind =
          normalizeMemoryIndexKind(inference_.inferExprReturnKind(expr.args()[1], params, locals));
      if (!isSupportedMemoryIndexKind(indexKind)) {
        return failScalarPointerMemoryBuiltin("at requires integer index");
      }
      if (!validateExpr(params, locals, expr.args()[2])) {
        return false;
      }
      ReturnKind countKind =
          normalizeMemoryIndexKind(inference_.inferExprReturnKind(expr.args()[2], params, locals));
      if (!isSupportedMemoryIndexKind(countKind)) {
        return failScalarPointerMemoryBuiltin("at requires integer element count");
      }
      if (countKind != indexKind) {
        return failScalarPointerMemoryBuiltin(
            "at requires matching integer index and element count kinds");
      }
      return true;
    }
    // Freeing, resizing, unchecked indexing and reinterpreting can reach freed or foreign memory;
    // only unsafe code may use them (docs/spec/pointers-and-references.md, heap intrinsics).
    if ((builtinName == "at_unsafe" || builtinName == "reinterpret" || builtinName == "free" ||
         builtinName == "realloc") &&
        !state_.currentValidationState.context.definitionIsUnsafe) {
      return failScalarPointerMemoryBuiltin(builtinName + " requires an unsafe definition");
    }
    if (builtinName == "at_unsafe") {
      if (!expr.templateArgs().empty()) {
        return failScalarPointerMemoryBuiltin("at_unsafe does not accept template arguments");
      }
      if (expr.args().size() != 2) {
        return failScalarPointerMemoryBuiltin("argument count mismatch for builtin at_unsafe");
      }
      if (!validateExpr(params, locals, expr.args().front())) {
        return false;
      }
      if (!isPointerExpr(expr.args().front(), params, locals)) {
        return failScalarPointerMemoryBuiltin("at_unsafe requires pointer target");
      }
      if (!validateExpr(params, locals, expr.args()[1])) {
        return false;
      }
      ReturnKind indexKind =
          normalizeMemoryIndexKind(inference_.inferExprReturnKind(expr.args()[1], params, locals));
      if (!isSupportedMemoryIndexKind(indexKind)) {
        return failScalarPointerMemoryBuiltin("at_unsafe requires integer index");
      }
      return true;
    }
    if (builtinName == "reinterpret") {
      if (expr.templateArgs().size() != 1) {
        return failScalarPointerMemoryBuiltin("reinterpret requires exactly one template argument");
      }
      if (expr.args().size() != 1) {
        return failScalarPointerMemoryBuiltin("argument count mismatch for builtin reinterpret");
      }
      if (!validateMemoryTargetType(expr.templateArgs().front())) {
        return false;
      }
      if (!validateExpr(params, locals, expr.args().front())) {
        return false;
      }
      // A pointer, or the `u64` address of a `RawPointer<T>` (/std/ffi), which only an unsafe definition may turn into
      // a pointer.
      if (!isPointerExpr(expr.args().front(), params, locals) &&
          inference_.inferExprReturnKind(expr.args().front(), params, locals) !=
              ReturnKind::UInt64) {
        return failScalarPointerMemoryBuiltin("reinterpret requires pointer target");
      }
      return true;
    }
    if (!expr.templateArgs().empty()) {
      return failScalarPointerMemoryBuiltin(builtinName + " does not accept template arguments");
    }
    const size_t expectedArgs = builtinName == "free" ? 1 : 2;
    if (expr.args().size() != expectedArgs) {
      return failScalarPointerMemoryBuiltin("argument count mismatch for builtin " + builtinName);
    }
    if (!validateExpr(params, locals, expr.args().front())) {
      return false;
    }
    if (!isPointerExpr(expr.args().front(), params, locals)) {
      return failScalarPointerMemoryBuiltin(builtinName + " requires pointer target");
    }
    if (!effectChecker_.requireEffect("heap_alloc", effectCallerContext())) {
      return failScalarPointerMemoryBuiltin(builtinName + " requires heap_alloc effect");
    }
    if (builtinName == "realloc") {
      if (!validateExpr(params, locals, expr.args()[1])) {
        return false;
      }
      if (!isIntegerExpr(expr.args()[1])) {
        return failScalarPointerMemoryBuiltin("realloc requires integer element count");
      }
    }
    return true;
  }

  return true;
}

} // namespace primec::semantics
