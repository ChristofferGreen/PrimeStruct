#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"

#include <algorithm>
#include <array>
#include <functional>
#include <string_view>

#include "helpers/StdlibCollectionSurfaceHelpers.h"

namespace primec::semantics {

bool TypeChecker::buildParameters() {
  state_.entryArgsName.clear();
  struct HelperSuffixInfo {
    std::string_view suffix;
    std::string_view placement;
  };
  auto isLifecycleHelper =
      [](const std::string &fullPath, std::string &parentOut, std::string &placementOut) -> bool {
    static const std::array<HelperSuffixInfo, 10> suffixes = {{
        {"Create", ""},
        {"Destroy", ""},
        {"Copy", ""},
        {"Move", ""},
        {"CreateStack", "stack"},
        {"DestroyStack", "stack"},
        {"CreateHeap", "heap"},
        {"DestroyHeap", "heap"},
        {"CreateBuffer", "buffer"},
        {"DestroyBuffer", "buffer"},
    }};
    for (const auto &info : suffixes) {
      const std::string_view suffix = info.suffix;
      if (fullPath.size() < suffix.size() + 1) {
        continue;
      }
      const size_t suffixStart = fullPath.size() - suffix.size();
      if (fullPath[suffixStart - 1] != '/') {
        continue;
      }
      if (fullPath.compare(suffixStart, suffix.size(), suffix.data(), suffix.size()) != 0) {
        continue;
      }
      parentOut = fullPath.substr(0, suffixStart - 1);
      placementOut = std::string(info.placement);
      return true;
    }
    return false;
  };
  auto isCopyHelperName = [](const std::string &fullPath) -> bool {
    static constexpr std::string_view copySuffix = "/Copy";
    static constexpr std::string_view moveSuffix = "/Move";
    if (fullPath.size() <= copySuffix.size()) {
      return false;
    }
    if (fullPath.compare(fullPath.size() - copySuffix.size(),
                         copySuffix.size(),
                         copySuffix.data(),
                         copySuffix.size()) == 0) {
      return true;
    }
    if (fullPath.size() <= moveSuffix.size()) {
      return false;
    }
    return fullPath.compare(fullPath.size() - moveSuffix.size(),
                            moveSuffix.size(),
                            moveSuffix.data(),
                            moveSuffix.size()) == 0;
  };
  auto isLifecycleSelfReferenceParam =
      [](const BindingInfo &binding, const std::string &parentPath) {
    return binding.typeName == "Reference" &&
           (binding.typeTemplateArg == parentPath ||
            binding.typeTemplateArg == "Self");
  };
  auto isStructHelperDefinition = [&](const Definition &def, std::string &parentOut) -> bool {
    parentOut.clear();
    if (!def.isNested) {
      return false;
    }
    if (state_.structNames.count(def.fullPath) > 0) {
      return false;
    }
    const size_t slash = def.fullPath.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
      return false;
    }
    const std::string parent = def.fullPath.substr(0, slash);
    if (state_.structNames.count(parent) == 0) {
      return false;
    }
    parentOut = parent;
    return true;
  };
  auto hasStaticTransform = [](const Definition &def) -> bool {
    for (const auto &transform : def.transforms) {
      if (transform.name == "static") {
        return true;
      }
    }
    return false;
  };

  for (const auto &def : state_.program.definitions) {
    SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, def);
    ValidationState definitionValidationState;
    definitionValidationState.context.definitionPath = def.fullPath;
    for (const auto &transform : def.transforms) {
      if (transform.name == "compute") {
        definitionValidationState.context.definitionIsCompute = true;
      } else if (transform.name == "unsafe" || transform.name == "unsafe_api") {
        definitionValidationState.context.definitionIsUnsafe = true;
      } else if (transform.name == "return" && transform.templateArgs.size() == 1) {
        ResultTypeInfo resultInfo;
        if (inference_.resolveResultTypeFromTypeName(transform.templateArgs.front(), resultInfo)) {
          definitionValidationState.context.resultType = std::move(resultInfo);
        }
      }
    }
    definitionValidationState.context.activeEffects =
        effectChecker_.resolveEffects(def.transforms, def.fullPath == state_.entryPath);
    ValidationStateScope validationContextScope(state_.currentValidationState,
                                                std::move(definitionValidationState));
    std::unordered_set<std::string> seen;
    std::vector<ParameterInfo> params;
    params.reserve(def.parameters.size());
    auto bindingTypeText = [](const BindingInfo &binding) {
      if (binding.typeTemplateArg.empty()) {
        return binding.typeName;
      }
      return binding.typeName + "<" + binding.typeTemplateArg + ">";
    };
    auto defaultResolvesToDefinition = [&](const Expr &candidate) -> bool {
      return candidate.kind() == Expr::Kind::Call &&
             state_.defMap.find(nameResolver_.resolveCalleePath(candidate)) != state_.defMap.end();
    };
    auto typeTextIsExperimentalKeyValue = [](const std::string &typeText) {
      std::string normalizedType = normalizeBindingTypeName(typeText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizedType, base, argText)) {
        normalizedType = normalizeBindingTypeName(base);
      }
      if (!normalizedType.empty() && normalizedType.front() == '/') {
        normalizedType.erase(normalizedType.begin());
      }
      return isKeyValueSurfaceTypeName(normalizedType);
    };
    auto typeTextCarriesExperimentalKeyValue = [&](const std::string &typeText) {
      if (typeTextIsExperimentalKeyValue(typeText)) {
        return true;
      }
      ResultTypeInfo resultInfo;
      return inference_.resolveResultTypeFromTypeName(typeText, resultInfo) &&
             resultInfo.hasValue && typeTextIsExperimentalKeyValue(resultInfo.valueType);
    };
    auto bindingCarriesExperimentalKeyValue = [&](const BindingInfo &binding) {
      return typeTextCarriesExperimentalKeyValue(bindingTypeText(binding));
    };
    std::string parentPath;
    std::string placement;
    std::string helperParent;
    const bool isLifecycle = isLifecycleHelper(def.fullPath, parentPath, placement);
    if (!isLifecycle) {
      (void)isStructHelperDefinition(def, helperParent);
      if (!helperParent.empty()) {
        parentPath = helperParent;
      }
    }
    const bool isStructHelper = isLifecycle || !helperParent.empty();
    const bool isStaticHelper = isStructHelper && !isLifecycle && hasStaticTransform(def);
    auto isResolvedExperimentalKeyValueConstructorPath = [](const std::string &resolvedPath) {
      std::string normalizedPath = resolvedPath;
      const size_t specializationSuffix = normalizedPath.find("__t");
      if (specializationSuffix != std::string::npos) {
        normalizedPath.erase(specializationSuffix);
      }
      const size_t overloadSuffix = normalizedPath.find("__ov");
      if (overloadSuffix != std::string::npos) {
        normalizedPath.erase(overloadSuffix);
      }
      // The public wrapper constructors allocate exactly like the key/value
      // constructors, so they are accepted as defaults the same way.
      if (isResolvedKeyValueWrapperConstructorPath(normalizedPath)) {
        return true;
      }
      return isResolvedKeyValueConstructorPath(normalizedPath);
    };
    auto isBuiltinResultOkPayloadCall = [](const Expr &candidate) {
      if (candidate.kind() != Expr::Kind::Call || !candidate.isMethodCall ||
          candidate.name() != "ok" || candidate.args().size() != 2) {
        return false;
      }
      const Expr &receiver = candidate.args().front();
      return receiver.kind() == Expr::Kind::Name &&
             normalizeBindingTypeName(receiver.name()) == "Result";
    };
    std::function<bool(const Expr &)> isAllowedExperimentalKeyValueDefaultExpr = [&](const Expr &candidate) {
      if (isDefaultExprAllowed(candidate, defaultResolvesToDefinition)) {
        return true;
      }
      if (candidate.isBinding || candidate.kind() != Expr::Kind::Call) {
        return false;
      }
      if (hasNamedArguments(candidate.argNames()) || candidate.hasBodyArguments ||
          !candidate.bodyArguments().empty()) {
        return false;
      }
      if (isBuiltinResultOkPayloadCall(candidate)) {
        return isAllowedExperimentalKeyValueDefaultExpr(candidate.args().back());
      }
      const std::string resolvedPath = nameResolver_.resolveCalleePath(candidate);
      const bool isDirectExperimentalKeyValueConstructor = isResolvedExperimentalKeyValueConstructorPath(resolvedPath);
      if (isDirectExperimentalKeyValueConstructor) {
        return true;
      }
      if (!isDirectExperimentalKeyValueConstructor) {
        for (const auto &arg : candidate.args()) {
          if (!isAllowedExperimentalKeyValueDefaultExpr(arg)) {
            return false;
          }
        }
      }
      if (!isDirectExperimentalKeyValueConstructor && candidate.args().size() == 1) {
        auto isKeyValueConstructorExpr = [&](const Expr &expr) {
          if (expr.kind() != Expr::Kind::Call) {
            return false;
          }
          const std::string resolvedExprPath = nameResolver_.resolveCalleePath(expr);
          if (isResolvedExperimentalKeyValueConstructorPath(resolvedExprPath)) {
            return true;
          }
          auto pathHasMember = [](std::string_view path, std::string_view member) {
            return path == member ||
                   (path.size() > member.size() &&
                    path.compare(path.size() - member.size(),
                                 member.size(),
                                 member) == 0 &&
                    path[path.size() - member.size() - 1] == '/');
          };
          if (pathHasMember(expr.name(), "map") || pathHasMember(resolvedExprPath, "map")) {
            return true;
          }
          return false;
        };
        auto argCarriesExperimentalKeyValue = [&]() {
          const Expr &argExpr = candidate.args().front();
          if (isKeyValueConstructorExpr(argExpr)) {
            return true;
          }
          BindingInfo argBinding;
          return (inference_.inferBindingTypeFromInitializer(argExpr, {}, {}, argBinding) &&
                  bindingCarriesExperimentalKeyValue(argBinding)) ||
                 (tryInferBindingTypeFromInitializer(
                      argExpr, {}, {}, argBinding, nameResolver_.hasAnyMathImport()) &&
                  bindingCarriesExperimentalKeyValue(argBinding));
        };
        auto stripSpecialization = [](std::string path) {
          const size_t suffix = path.find("__t");
          if (suffix != std::string::npos) {
            path.erase(suffix);
          }
          return path;
        };
        auto findDefinitionForCallPath = [&](const std::string &path) {
          auto it = state_.defMap.find(path);
          if (it != state_.defMap.end()) {
            return it;
          }
          const std::string basePath = stripSpecialization(path);
          it = state_.defMap.find(basePath);
          if (it != state_.defMap.end()) {
            return it;
          }
          const std::string specializedPrefix = basePath + "__t";
          return std::find_if(state_.defMap.begin(), state_.defMap.end(), [&](const auto &entry) {
            return entry.first.rfind(specializedPrefix, 0) == 0;
          });
        };
        auto defIt = findDefinitionForCallPath(resolvedPath);
        if (defIt == state_.defMap.end()) {
          defIt = findDefinitionForCallPath(candidate.name());
        }
        const bool returnsExperimentalKeyValue =
            defIt != state_.defMap.end() && defIt->second != nullptr &&
            std::any_of(defIt->second->transforms.begin(),
                        defIt->second->transforms.end(),
                        [&](const Transform &transform) {
                          return transform.name == "return" &&
                                 transform.templateArgs.size() == 1 &&
                                 typeTextCarriesExperimentalKeyValue(transform.templateArgs.front());
                        });
        if (returnsExperimentalKeyValue && argCarriesExperimentalKeyValue()) {
          return true;
        }
        const bool returnsSingleParameterValue =
            defIt != state_.defMap.end() && defIt->second != nullptr &&
            defIt->second->parameters.size() == 1 &&
            std::any_of(defIt->second->transforms.begin(),
                        defIt->second->transforms.end(),
                        [&](const Transform &transform) {
                          if (transform.name != "return" ||
                              transform.templateArgs.size() != 1) {
                            return false;
                          }
                          BindingInfo paramBinding;
                          std::optional<std::string> paramRestrictType;
                          std::string paramParseError;
                          if (!parseBindingInfo(defIt->second->parameters.front(),
                                                defIt->second->namespacePrefix,
                                                state_.structNames,
                                                nameResolver_.importAliases(),
                                                paramBinding,
                                                paramRestrictType,
                                                paramParseError,
                                                &state_.sumNames)) {
                            return false;
                          }
                          return normalizeBindingTypeName(transform.templateArgs.front()) ==
                                 normalizeBindingTypeName(paramBinding.typeName);
                        });
        if (returnsSingleParameterValue && argCarriesExperimentalKeyValue()) {
          return true;
        }
        const bool returnsTemplateParam =
            defIt != state_.defMap.end() && defIt->second != nullptr &&
            std::any_of(defIt->second->transforms.begin(),
                        defIt->second->transforms.end(),
                        [](const Transform &transform) {
                          return transform.name == "return" &&
                                 transform.templateArgs.size() == 1 &&
                                 !transform.templateArgs.front().empty();
                        });
        if (returnsTemplateParam && argCarriesExperimentalKeyValue()) {
          return true;
        }
      }
      BindingInfo inferredBinding;
      if (!inference_.inferBindingTypeFromInitializer(candidate, {}, {}, inferredBinding) ||
          !bindingCarriesExperimentalKeyValue(inferredBinding)) {
        BindingInfo fallbackBinding;
        if (!tryInferBindingTypeFromInitializer(
                candidate, {}, {}, fallbackBinding, nameResolver_.hasAnyMathImport()) ||
            !bindingCarriesExperimentalKeyValue(fallbackBinding)) {
          return false;
        }
        inferredBinding = std::move(fallbackBinding);
      }
      if (state_.defMap.find(resolvedPath) != state_.defMap.end()) {
        return true;
      }
      if (!isDirectExperimentalKeyValueConstructor) {
        return false;
      }
      return true;
    };
    for (const auto &param : def.parameters) {
      auto failParameterDiagnostic = [&](std::string message) -> bool {
        return diagnostics_.failExprDiagnostic(param, std::move(message));
      };
      if (!param.isBinding) {
        return failParameterDiagnostic("parameters must use binding syntax: " +
                                       def.fullPath);
      }
      if (param.hasBodyArguments || !param.bodyArguments().empty()) {
        return failParameterDiagnostic("parameter does not accept block arguments: " +
                                       param.name());
      }
      if (!seen.insert(param.name()).second) {
        return failParameterDiagnostic("duplicate parameter: " + param.name());
      }
      BindingInfo binding;
      std::optional<std::string> restrictType;
      if (!parseBindingInfo(param,
                            def.namespacePrefix,
                            state_.structNames,
                            nameResolver_.importAliases(),
                            binding,
                            restrictType,
                            diagnostics_.error(),
                            &state_.sumNames,
                            nullptr,
                            /*allowCapabilityArg=*/true)) {
        return diagnostics_.failExprDiagnostic(param, diagnostics_.error());
      }
      if (binding.typeName == "uninitialized") {
        return failParameterDiagnostic("uninitialized storage is not allowed on parameters: " +
                                       param.name());
      }
      if (param.args().size() > 1) {
        return failParameterDiagnostic("parameter defaults accept at most one argument: " +
                                       param.name());
      }
      if (param.args().size() == 1 &&
          !isDefaultExprAllowed(param.args().front(), defaultResolvesToDefinition) &&
          !isAllowedExperimentalKeyValueDefaultExpr(param.args().front())) {
        if (param.args().front().kind() == Expr::Kind::Call &&
            hasNamedArguments(param.args().front().argNames())) {
          return failParameterDiagnostic("parameter default does not accept named arguments: " +
                                         param.name());
        } else {
          return failParameterDiagnostic(
              "parameter default must be a literal or pure expression: " + param.name());
        }
      }
      if (!hasExplicitBindingTypeTransform(param) && param.args().size() == 1) {
        const bool isCopy = binding.isCopy;
        const bool isMove = binding.isMove;
        BindingInfo inferredBinding;
        if (inference_.inferBindingTypeFromInitializer(
                param.args().front(), {}, {}, inferredBinding, &param)) {
          binding = std::move(inferredBinding);
        } else {
          (void)tryInferBindingTypeFromInitializer(
              param.args().front(), {}, {}, binding, nameResolver_.hasAnyMathImport());
        }
        binding.isCopy = isCopy;
        binding.isMove = isMove;
      }
      if (isLifecycle && isCopyHelperName(def.fullPath) &&
          !hasExplicitBindingTypeTransform(param) && param.args().empty()) {
        binding.typeName = "Reference";
        binding.typeTemplateArg = parentPath;
      }
      if (!validateBuiltinComparableKeyType(binding, &def.templateArgs, diagnostics_.error())) {
        return diagnostics_.failExprDiagnostic(param, diagnostics_.error());
      }
      std::string argsPackElementType;
      if (getArgsPackElementType(binding, argsPackElementType)) {
        std::string elementBase;
        std::string elementArg;
        if (splitTemplateTypeName(normalizeBindingTypeName(argsPackElementType), elementBase, elementArg)) {
          const std::string normalizedElementBase = normalizeBindingTypeName(elementBase);
          if ((normalizedElementBase == "Pointer" || normalizedElementBase == "Reference") &&
              normalizeBindingTypeName(elementArg) == "string") {
            return failParameterDiagnostic(
                "variadic args<T> does not support string pointers or references");
          }
        }
      }
      ParameterInfo info;
      info.name = param.name();
      info.binding = std::move(binding);
      if (param.args().size() == 1) {
        info.defaultExpr = &param.args().front();
      }
      if (restrictType.has_value()) {
        const bool hasTemplate = !info.binding.typeTemplateArg.empty();
        if (!restrictMatchesBinding(*restrictType,
                                    info.binding.typeName,
                                    info.binding.typeTemplateArg,
                                    hasTemplate,
                                    def.namespacePrefix)) {
          return failParameterDiagnostic(
              "restrict type does not match binding type");
        }
      }
      params.push_back(std::move(info));
    }
    bool sawMut = false;
    auto failBuildParameterDefinitionDiagnostic = [&](std::string message) -> bool {
      return diagnostics_.failDefinitionDiagnostic(def, std::move(message));
    };
    for (const auto &transform : def.transforms) {
      if (transform.name != "mut") {
        continue;
      }
      if (sawMut) {
        return failBuildParameterDefinitionDiagnostic(
            "duplicate mut transform on " + def.fullPath);
      }
      sawMut = true;
      if (!transform.templateArgs.empty()) {
        return failBuildParameterDefinitionDiagnostic(
            "mut transform does not accept template arguments on " +
            def.fullPath);
      }
      if (!transform.arguments.empty()) {
        return failBuildParameterDefinitionDiagnostic(
            "mut transform does not accept arguments on " + def.fullPath);
      }
    }
    if (sawMut && !isStructHelper) {
      // A definition without parameters whose body is only bindings is a struct's field list, so a nested
      // `[mut] touch() { [i32] x{1i32} }` is read as a struct named `touch`, not as a method.
      bool bodyIsOnlyBindings = !def.statements.empty() && def.parameters.empty() &&
                                !def.hasReturnStatement && !def.returnExpr.has_value();
      for (const Expr &stmt : def.statements) {
        bodyIsOnlyBindings = bodyIsOnlyBindings && stmt.isBinding;
      }
      for (const Transform &transform : def.transforms) {
        bodyIsOnlyBindings = bodyIsOnlyBindings && transform.name != "return";
      }
      return failBuildParameterDefinitionDiagnostic(
          "mut transform is only supported on struct helpers: " + def.fullPath +
          (bodyIsOnlyBindings ? " (a body of only bindings is read as the fields of a struct; add "
                                "a statement or a return<T> "
                                "transform to make it a method)"
                              : ""));
    }
    if (sawMut && isStaticHelper) {
      return failBuildParameterDefinitionDiagnostic(
          "mut transform is not allowed on static helpers: " + def.fullPath);
    }

    if (isLifecycle) {
      if (isCopyHelperName(def.fullPath)) {
        if (params.size() != 1) {
          return failBuildParameterDefinitionDiagnostic(
              "Copy/Move helpers require exactly one parameter: " +
              def.fullPath);
        }
        const auto &copyParam = params.front();
        if (!isLifecycleSelfReferenceParam(copyParam.binding, parentPath)) {
          return failBuildParameterDefinitionDiagnostic(
              "Copy/Move helpers require [Reference<Self>] parameter: " +
              def.fullPath);
        }
      }
    }
    if (isStructHelper && !isStaticHelper) {
      if (!seen.insert("this").second) {
        return failBuildParameterDefinitionDiagnostic(
            "duplicate parameter: this");
      }
      ParameterInfo info;
      info.name = "this";
      info.binding.typeName = "Reference";
      info.binding.typeTemplateArg = parentPath;
      info.binding.isMutable = sawMut;
      params.insert(params.begin(), std::move(info));
    }
    if (def.fullPath == state_.entryPath) {
      if (params.size() == 1 && params.front().binding.typeName == "array" &&
          params.front().binding.typeTemplateArg == "string") {
        state_.entryArgsName = params.front().name;
      }
    }
    state_.paramsByDef[def.fullPath] = std::move(params);
  }
  return true;
}

}  // namespace primec::semantics
