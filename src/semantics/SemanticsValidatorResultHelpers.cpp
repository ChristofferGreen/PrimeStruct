#include "TypeCheckerInference.h"
#include "NameResolver.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/support/Hash.h"
#include "StdlibCollectionSurfaceHelpers.h"
#include "SemanticsValidatorExprCaptureSplitStep.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

namespace {

bool parseTransformArgumentExpr(SemanticDiagnostics &diagnostics,
                                const std::string &text,
                                const std::string &namespacePrefix,
                                Expr &out) {
  Lexer lexer(text);
  Parser parser(lexer.tokenize());
  std::string parseError;
  if (!parser.parseExpression(out, namespacePrefix, parseError)) {
    return diagnostics.failUncontextualizedDiagnostic(
        parseError.empty() ? "invalid transform argument expression" : parseError);
  }
  return true;
}

std::string trimText(const std::string &text) {
  size_t start = 0;
  while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
    ++start;
  }
  size_t end = text.size();
  while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
    --end;
  }
  return text.substr(start, end - start);
}

std::string stripWhitespace(std::string text) {
  text.erase(
      std::remove_if(text.begin(),
                     text.end(),
                     [](unsigned char ch) { return std::isspace(ch) != 0; }),
      text.end());
  return text;
}

std::string canonicalKeyValueIdentity(const std::string &typeText) {
  std::string normalized = normalizeBindingTypeName(trimText(typeText));
  if (!normalized.empty() && normalized.front() != '/') {
    normalized.insert(normalized.begin(), '/');
  }
  const std::string keyValueRoot = keyValueBackingTypePathLocal();
  if (normalized == keyValueRoot ||
      normalized.rfind(keyValueRoot + "__", 0) == 0) {
    return stripWhitespace(std::move(normalized));
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalized, base, argText) ||
      !isKeyValueSurfaceTypeName(base)) {
    return {};
  }
  std::vector<std::string> args;
  if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 2) {
    return {};
  }

  std::ostringstream canonicalArgs;
  for (size_t index = 0; index < args.size(); ++index) {
    if (index != 0) {
      canonicalArgs << ",";
    }
    canonicalArgs << "type:" << stripWhitespace(args[index]);
  }

  std::ostringstream out;
  out << keyValueRoot << "__t" << std::hex << nameHash(canonicalArgs.str());
  return out.str();
}

bool isMapTryAtResultHelperCall(std::string_view resolvedPath,
                                const Expr &expr) {
  if (isSimpleCallName(expr, "tryAt") ||
      isSimpleCallName(expr, collection_helpers::kTryAtRef)) {
    return true;
  }
  const std::string canonicalTryAt =
      metadataBackedCanonicalKeyValueHelperPath("tryAt");
  const std::string canonicalTryAtRef =
      metadataBackedCanonicalKeyValueHelperPath(collection_helpers::kTryAtRef);
  if ((!canonicalTryAt.empty() && resolvedPath == canonicalTryAt) ||
      (!canonicalTryAtRef.empty() && resolvedPath == canonicalTryAtRef)) {
    return true;
  }
  const std::string rootAliasHelper =
      metadataBackedKeyValueHelperRootAliasMethodName(resolvedPath);
  return collection_helpers::isTryAtHelperName(rootAliasHelper);
}

bool isResultTypeBaseName(const std::string &base) {
  const std::string normalized = normalizeBindingTypeName(trimText(base));
  return normalized == "Result" || normalized == "/std/result/Result" ||
         normalized == "std/result/Result";
}

std::string sumVariantPayloadTypeText(const SumVariant &variant) {
  if (!variant.payloadTypeText.empty()) {
    return variant.payloadTypeText;
  }
  if (variant.payloadType.empty()) {
    return {};
  }
  if (variant.payloadTemplateArgs.empty()) {
    return variant.payloadType;
  }
  return variant.payloadType + "<" + joinTemplateArgs(variant.payloadTemplateArgs) + ">";
}

bool isStdlibResultSumPath(std::string path) {
  path = normalizeBindingTypeName(trimText(path));
  if (!path.empty() && path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  return path == "/std/result/Result" ||
         path.rfind("/std/result/Result__arity", 0) == 0;
}

bool resolveResultTypeFromStdlibResultSumDefinition(const Definition &sumDef,
                                                    ResultTypeInfo &out) {
  if (!isStdlibResultSumPath(sumDef.fullPath)) {
    return false;
  }

  const SumVariant *okVariant = nullptr;
  const SumVariant *errorVariant = nullptr;
  for (const auto &variant : sumDef.sumVariants) {
    if (variant.name == "ok") {
      okVariant = &variant;
    } else if (variant.name == "error") {
      errorVariant = &variant;
    }
  }
  if (okVariant == nullptr || errorVariant == nullptr || !errorVariant->hasPayload) {
    return false;
  }

  out = ResultTypeInfo{};
  out.isResult = true;
  out.hasValue = okVariant->hasPayload;
  out.valueType = okVariant->hasPayload ? sumVariantPayloadTypeText(*okVariant) : std::string{};
  out.errorType = sumVariantPayloadTypeText(*errorVariant);
  return !out.errorType.empty() && (!out.hasValue || !out.valueType.empty());
}

std::string_view normalizeFileResultMethodName(std::string_view methodName) {
  if (methodName == "readByte") {
    return "read_byte";
  }
  if (methodName == "writeLine") {
    return "write_line";
  }
  if (methodName == "writeByte") {
    return "write_byte";
  }
  if (methodName == "writeBytes") {
    return "write_bytes";
  }
  return methodName;
}

std::string_view normalizeFileErrorResultMethodName(std::string_view methodName) {
  if (methodName == "isEof") {
    return "is_eof";
  }
  return methodName;
}

} // namespace

bool TypeCheckerInference::resolveResultTypeFromTemplateArg(const std::string &templateArg,
                                                            ResultTypeInfo &out) const {
  out = ResultTypeInfo{};
  std::vector<std::string> parts;
  if (!splitTopLevelTemplateArgs(templateArg, parts)) {
    return false;
  }
  if (parts.size() == 1) {
    out.isResult = true;
    out.hasValue = false;
    out.errorType = trimText(parts.front());
    return true;
  }
  if (parts.size() == 2) {
    out.isResult = true;
    out.hasValue = true;
    out.valueType = trimText(parts[0]);
    out.errorType = trimText(parts[1]);
    return true;
  }
  return false;
}

bool TypeCheckerInference::resolveResultTypeFromTypeName(const std::string &typeName,
                                                         ResultTypeInfo &out) const {
  out = ResultTypeInfo{};
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(typeName, base, arg) && isResultTypeBaseName(base)) {
    return resolveResultTypeFromTemplateArg(arg, out);
  }
  if (const Definition *sumDef = nameResolver_.resolveSumDefinitionForTypeText(typeName, "")) {
    return resolveResultTypeFromStdlibResultSumDefinition(*sumDef, out);
  }
  return false;
}

bool TypeCheckerInference::resolveResultTypeForExpr(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    ResultTypeInfo &out) {
  out = ResultTypeInfo{};
  auto bindingTypeText = [](const BindingInfo &binding) {
    if (binding.typeTemplateArg.empty()) {
      return binding.typeName;
    }
    return binding.typeName + "<" + binding.typeTemplateArg + ">";
  };
  auto resolveDefinitionResultType = [&](const Definition &definition, ResultTypeInfo &resultOut) -> bool {
    for (const auto &transform : definition.transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      if (resolveResultTypeFromTypeName(transform.templateArgs.front(), resultOut)) {
        return true;
      }
    }
    BindingInfo inferredReturn;
    return inferDefinitionReturnBinding(definition, inferredReturn) &&
           resolveResultTypeFromTypeName(bindingTypeText(inferredReturn), resultOut);
  };
  auto resolveDirectResultOkType = [&](const Expr &candidate,
                                       const std::vector<ParameterInfo> &currentParams,
                                       const std::unordered_map<std::string, BindingInfo> &currentLocals,
                                       const std::string &preferredErrorType,
                                       ResultTypeInfo &resultOut) -> bool {
    resultOut = ResultTypeInfo{};
    if (candidate.kind() != Expr::Kind::Call || !candidate.isMethodCall ||
        candidate.name() != "ok" || !candidate.templateArgs().empty() ||
        candidate.hasBodyArguments || !candidate.bodyArguments().empty() ||
        candidate.args().empty()) {
      return false;
    }
    const Expr &receiver = candidate.args().front();
    if (receiver.kind() != Expr::Kind::Name ||
        normalizeBindingTypeName(receiver.name()) != "Result") {
      return false;
    }
    std::string errorType = preferredErrorType;
    if (errorType.empty() && state_.currentValidationState.context.resultType.has_value() &&
        state_.currentValidationState.context.resultType->isResult &&
        !state_.currentValidationState.context.resultType->errorType.empty()) {
      errorType = state_.currentValidationState.context.resultType->errorType;
    }
    if (errorType.empty() && state_.currentValidationState.context.onError.has_value() &&
        !state_.currentValidationState.context.onError->errorType.empty()) {
      errorType = state_.currentValidationState.context.onError->errorType;
    }
    if (errorType.empty()) {
      errorType = "_";
    }
    resultOut.isResult = true;
    resultOut.errorType = std::move(errorType);
    if (candidate.args().size() == 1) {
      resultOut.hasValue = false;
      return true;
    }
    if (candidate.args().size() != 2) {
      return false;
    }
    BindingInfo payloadBinding;
    if (!inferBindingTypeFromInitializer(
            candidate.args().back(), currentParams, currentLocals, payloadBinding)) {
      return false;
    }
    resultOut.hasValue = true;
    resultOut.valueType = bindingTypeText(payloadBinding);
    return !resultOut.valueType.empty();
  };
  auto resolveBindingTypeText = [&](const std::string &name, std::string &typeTextOut) -> bool {
    typeTextOut.clear();
    auto describeBindingType = [](const BindingInfo &binding) {
      if (binding.typeTemplateArg.empty()) {
        return binding.typeName;
      }
      return binding.typeName + "<" + binding.typeTemplateArg + ">";
    };
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      typeTextOut = describeBindingType(*paramBinding);
      return true;
    }
    auto it = locals.find(name);
    if (it != locals.end()) {
      typeTextOut = describeBindingType(it->second);
      return true;
    }
    return false;
  };
  auto resolveBuiltinKeyValueResultType = [&](const std::string &typeText) -> bool {
    const std::string normalizedTypeText = normalizeBindingTypeName(unwrapReferencePointerTypeText(typeText));
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(normalizedTypeText, base, argText) &&
        normalizeBindingTypeName(base) == "map") {
      std::vector<std::string> args;
      if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 2) {
        return false;
      }
      out.isResult = true;
      out.hasValue = true;
      out.valueType = args[1];
      out.errorType = "ContainerError";
      return true;
    }
    std::string resolvedPath = normalizedTypeText;
    if (!resolvedPath.empty() && resolvedPath.front() != '/') {
      resolvedPath.insert(resolvedPath.begin(), '/');
    }
    if (!isSpecializedExperimentalKeyValueBackingPath(resolvedPath)) {
      return false;
    }
    auto defIt = state_.defMap.find(resolvedPath);
    if (defIt == state_.defMap.end() || defIt->second == nullptr) {
      return false;
    }
    std::string valueType;
    for (const auto &fieldExpr : defIt->second->statements) {
      if (!fieldExpr.isBinding || fieldExpr.name() != "payloads") {
        continue;
      }
      BindingInfo fieldBinding;
      std::optional<std::string> restrictType;
      std::string parseError;
      if (!parseBindingInfo(fieldExpr,
                            defIt->second->namespacePrefix,
                            state_.structNames,
                            nameResolver_.importAliases(),
                            fieldBinding,
                            restrictType,
                            parseError)) {
        continue;
      }
      if (normalizeBindingTypeName(fieldBinding.typeName) != "vector" ||
          fieldBinding.typeTemplateArg.empty()) {
        continue;
      }
      std::vector<std::string> args;
      if (!splitTopLevelTemplateArgs(fieldBinding.typeTemplateArg, args) || args.size() != 1) {
        continue;
      }
      valueType = args.front();
      break;
    }
    if (valueType.empty()) {
      return false;
    }
    out.isResult = true;
    out.hasValue = true;
    out.valueType = valueType;
    out.errorType = "ContainerError";
    return true;
  };
  std::function<bool(const Expr &, std::string &)> resolveKeyValueReceiverTypeText;
  resolveKeyValueReceiverTypeText = [&](const Expr &receiverExpr, std::string &typeTextOut) -> bool {
    typeTextOut.clear();
    std::string accessName;
    if (receiverExpr.kind() == Expr::Kind::Call &&
        getBuiltinArrayAccessName(receiverExpr, accessName) && receiverExpr.args().size() == 2 &&
        !receiverExpr.args().empty()) {
      const Expr &accessReceiver = receiverExpr.args().front();
      if (accessReceiver.kind() != Expr::Kind::Name) {
        return false;
      }
      const BindingInfo *binding = findParamBinding(params, accessReceiver.name());
      if (!binding) {
        auto it = locals.find(accessReceiver.name());
        if (it != locals.end()) {
          binding = &it->second;
        }
      }
      if (binding == nullptr) {
        return false;
      }
      if (getArgsPackElementType(*binding, typeTextOut)) {
        return true;
      }
    }
    return inferQueryExprTypeText(receiverExpr, params, locals, typeTextOut);
  };
  auto seedLambdaLocals = [&](const Expr &lambdaExpr,
                              std::unordered_map<std::string, BindingInfo> &lambdaLocals) -> bool {
    lambdaLocals.clear();
    bool captureAll = false;
    std::vector<std::string> captureNames;
    captureNames.reserve(lambdaExpr.lambdaCaptures().size());
    for (const auto &capture : lambdaExpr.lambdaCaptures()) {
      const std::vector<std::string> tokens = runSemanticsValidatorExprCaptureSplitStep(capture);
      if (tokens.empty()) {
        return false;
      }
      if (tokens.size() == 1) {
        if (tokens[0] == "=" || tokens[0] == "&") {
          captureAll = true;
          continue;
        }
        captureNames.push_back(tokens[0]);
        continue;
      }
      captureNames.push_back(tokens.back());
    }
    auto addCapturedBinding = [&](const std::string &name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
        lambdaLocals.emplace(name, *paramBinding);
        return true;
      }
      auto localIt = locals.find(name);
      if (localIt != locals.end()) {
        lambdaLocals.emplace(name, localIt->second);
        return true;
      }
      return false;
    };
    if (captureAll) {
      for (const auto &param : params) {
        lambdaLocals.emplace(param.name, param.binding);
      }
      for (const auto &entry : locals) {
        lambdaLocals.emplace(entry.first, entry.second);
      }
    } else {
      for (const auto &name : captureNames) {
        (void)addCapturedBinding(name);
      }
    }
    for (const auto &param : lambdaExpr.args()) {
      if (!param.isBinding) {
        return false;
      }
      BindingInfo binding;
      std::optional<std::string> restrictType;
      if (!parseBindingInfo(param,
                            lambdaExpr.namespacePrefix(),
                            state_.structNames,
                            nameResolver_.importAliases(),
                            binding,
                            restrictType,
                            diagnostics_.error(),
                            &state_.sumNames)) {
        return false;
      }
      if (!hasExplicitBindingTypeTransform(param) && param.args().size() == 1) {
        (void)tryInferBindingTypeFromInitializer(
            param.args().front(), {}, {}, binding, nameResolver_.hasAnyMathImport());
      }
      lambdaLocals[param.name()] = std::move(binding);
    }
    return true;
  };
  auto inferLambdaBodyTypeText = [&](const Expr &lambdaExpr, std::string &typeTextOut) -> bool {
    typeTextOut.clear();
    if (!lambdaExpr.isLambda ||
        (!lambdaExpr.hasBodyArguments && lambdaExpr.bodyArguments().empty())) {
      return false;
    }
    std::unordered_map<std::string, BindingInfo> lambdaLocals;
    if (!seedLambdaLocals(lambdaExpr, lambdaLocals)) {
      return false;
    }
    const Expr *valueExpr = nullptr;
    for (const auto &bodyExpr : lambdaExpr.bodyArguments()) {
      if (bodyExpr.isBinding) {
        BindingInfo binding;
        std::optional<std::string> restrictType;
        if (!parseBindingInfo(bodyExpr,
                              bodyExpr.namespacePrefix(),
                              state_.structNames,
                              nameResolver_.importAliases(),
                              binding,
                              restrictType,
                              diagnostics_.error(),
                              &state_.sumNames)) {
          return false;
        }
        if (!hasExplicitBindingTypeTransform(bodyExpr) && bodyExpr.args().size() == 1) {
          (void)inferBindingTypeFromInitializer(
              bodyExpr.args().front(), {}, lambdaLocals, binding, &bodyExpr);
        }
        if (restrictType.has_value()) {
          const bool hasTemplate = !binding.typeTemplateArg.empty();
          if (!restrictMatchesBinding(*restrictType,
                                      binding.typeName,
                                      binding.typeTemplateArg,
                                      hasTemplate,
                                      bodyExpr.namespacePrefix())) {
            return false;
          }
        }
        lambdaLocals[bodyExpr.name()] = std::move(binding);
        continue;
      }
      if (isReturnCall(bodyExpr)) {
        if (bodyExpr.args().size() != 1) {
          return false;
        }
        valueExpr = &bodyExpr.args().front();
        break;
      }
      valueExpr = &bodyExpr;
    }
    if (valueExpr == nullptr) {
      return false;
    }
    BindingInfo inferredBinding;
    if (inferBindingTypeFromInitializer(*valueExpr, {}, lambdaLocals, inferredBinding)) {
      typeTextOut = bindingTypeText(inferredBinding);
      if (!typeTextOut.empty()) {
        return true;
      }
    }
    return inferQueryExprTypeText(*valueExpr, {}, lambdaLocals, typeTextOut) && !typeTextOut.empty();
  };
  auto inferLambdaBodyResultType = [&](const Expr &lambdaExpr,
                                       const std::string &preferredErrorType,
                                       ResultTypeInfo &resultOut) -> bool {
    resultOut = ResultTypeInfo{};
    if (!lambdaExpr.isLambda ||
        (!lambdaExpr.hasBodyArguments && lambdaExpr.bodyArguments().empty())) {
      return false;
    }
    std::unordered_map<std::string, BindingInfo> lambdaLocals;
    if (!seedLambdaLocals(lambdaExpr, lambdaLocals)) {
      return false;
    }
    const Expr *valueExpr = nullptr;
    for (const auto &bodyExpr : lambdaExpr.bodyArguments()) {
      if (bodyExpr.isBinding) {
        BindingInfo binding;
        std::optional<std::string> restrictType;
        if (!parseBindingInfo(bodyExpr,
                              bodyExpr.namespacePrefix(),
                              state_.structNames,
                              nameResolver_.importAliases(),
                              binding,
                              restrictType,
                              diagnostics_.error(),
                              &state_.sumNames)) {
          return false;
        }
        if (!hasExplicitBindingTypeTransform(bodyExpr) && bodyExpr.args().size() == 1) {
          (void)inferBindingTypeFromInitializer(
              bodyExpr.args().front(), {}, lambdaLocals, binding, &bodyExpr);
        }
        if (restrictType.has_value()) {
          const bool hasTemplate = !binding.typeTemplateArg.empty();
          if (!restrictMatchesBinding(*restrictType,
                                      binding.typeName,
                                      binding.typeTemplateArg,
                                      hasTemplate,
                                      bodyExpr.namespacePrefix())) {
            return false;
          }
        }
        lambdaLocals[bodyExpr.name()] = std::move(binding);
        continue;
      }
      if (isReturnCall(bodyExpr)) {
        if (bodyExpr.args().size() != 1) {
          return false;
        }
        valueExpr = &bodyExpr.args().front();
        break;
      }
      valueExpr = &bodyExpr;
    }
    if (valueExpr == nullptr) {
      return false;
    }
    if (resolveDirectResultOkType(*valueExpr, {}, lambdaLocals, preferredErrorType, resultOut)) {
      return true;
    }
    if (!resolveResultTypeForExpr(*valueExpr, {}, lambdaLocals, resultOut) || !resultOut.isResult) {
      return false;
    }
    if (!preferredErrorType.empty() && resultOut.errorType == "_") {
      resultOut.errorType = preferredErrorType;
    }
    return true;
  };
  auto preferredImageErrorHelperTarget = [&](std::string_view helperName) -> std::string {
    if (helperName == "why") {
      if (state_.defMap.count("/std/image/ImageError/why") > 0) {
        return "/std/image/ImageError/why";
      }
      if (state_.defMap.count("/ImageError/why") > 0) {
        return "/ImageError/why";
      }
      return "";
    }
    if (helperName == "status") {
      if (state_.defMap.count("/std/image/ImageError/status") > 0) {
        return "/std/image/ImageError/status";
      }
      if (state_.defMap.count("/ImageError/status") > 0) {
        return "/ImageError/status";
      }
      if (state_.defMap.count("/std/image/imageErrorStatus") > 0) {
        return "/std/image/imageErrorStatus";
      }
      return "";
    }
    if (helperName == "result") {
      if (state_.defMap.count("/std/image/ImageError/result") > 0) {
        return "/std/image/ImageError/result";
      }
      if (state_.defMap.count("/ImageError/result") > 0) {
        return "/ImageError/result";
      }
      if (state_.defMap.count("/std/image/imageErrorResult") > 0) {
        return "/std/image/imageErrorResult";
      }
      return "";
    }
    return "";
  };
  auto resolveMethodResultPath = [&]() -> std::string {
    if (!expr.isMethodCall || expr.args().empty()) {
      return "";
    }
    const BuiltinCollectionDispatchResolvers dispatchResolvers =
        nameResolver_.makeBuiltinCollectionDispatchResolvers(params, locals);
    std::string resolvedPath;
    if (nameResolver_.resolveLeadingNonCollectionAccessReceiverPath(
            params, locals, expr.args().front(), expr.name(), dispatchResolvers, resolvedPath)) {
      return resolvedPath;
    }
    const Expr &receiver = expr.args().front();
    auto resolveReceiverCallPath = [&](const Expr &receiverExpr) -> std::string {
      std::string resolvedReceiverPath = nameResolver_.resolveCalleePath(receiverExpr);
      if (receiverExpr.kind() != Expr::Kind::Call) {
        return resolvedReceiverPath;
      }
      if (receiverExpr.isMethodCall) {
        if (receiverExpr.args().empty()) {
          return resolvedReceiverPath;
        }
        bool isBuiltin = false;
        if (!nameResolver_.resolveMethodTarget(params,
                                               locals,
                                               receiverExpr.namespacePrefix(),
                                               receiverExpr.args().front(),
                                               receiverExpr.name(),
                                               resolvedReceiverPath,
                                               isBuiltin)) {
          return resolvedReceiverPath;
        }
      }
      return nameResolver_.resolveExprConcreteCallPath(
          params, locals, receiverExpr, resolvedReceiverPath);
    };
    // TODO-4751: a borrowed `Reference<T>` / `Pointer<T>` receiver
    // dispatches to `T`'s own methods, so resolve the Result type from the
    // pointee struct rather than the envelope name.
    auto receiverBindingTypeName = [](const BindingInfo &binding) -> std::string {
      const std::string envelope = normalizeBindingTypeName(binding.typeName);
      if ((envelope == "Reference" || envelope == "Pointer") &&
          !binding.typeTemplateArg.empty()) {
        return binding.typeTemplateArg;
      }
      return binding.typeName;
    };
    const std::string receiverTypeName = [&]() -> std::string {
      if (receiver.kind() == Expr::Kind::Name) {
        if (const BindingInfo *paramBinding = findParamBinding(params, receiver.name())) {
          return receiverBindingTypeName(*paramBinding);
        }
        auto localIt = locals.find(receiver.name());
        if (localIt != locals.end()) {
          return receiverBindingTypeName(localIt->second);
        }
        if (isPrimitiveBindingTypeName(receiver.name())) {
          return receiver.name();
        }
        const std::string rootReceiverPath = "/" + receiver.name();
        if (state_.defMap.find(rootReceiverPath) != state_.defMap.end() ||
            state_.structNames.count(rootReceiverPath) > 0) {
          return rootReceiverPath;
        }
        auto importIt = nameResolver_.importAliases().find(receiver.name());
        if (importIt != nameResolver_.importAliases().end()) {
          return importIt->second;
        }
        const std::string resolvedType =
            resolveStructTypePath(receiver.name(), receiver.namespacePrefix(), state_.structNames);
        if (!resolvedType.empty()) {
          return resolvedType;
        }
      }
      if (receiver.kind() == Expr::Kind::Call) {
        std::string inferredReceiverType;
        if (inferQueryExprTypeText(receiver, params, locals, inferredReceiverType) &&
            !inferredReceiverType.empty()) {
          return inferredReceiverType;
        }
        std::string collectionTypePath;
        if (nameResolver_.resolveCallCollectionTypePath(
                receiver, params, locals, collectionTypePath) &&
            !collectionTypePath.empty()) {
          return collectionTypePath;
        }
        const std::string resolvedReceiverPath = resolveReceiverCallPath(receiver);
        if (!resolvedReceiverPath.empty()) {
          return resolvedReceiverPath;
        }
      }
      return std::string();
    }();
    auto normalizedTypeLeafName = [](std::string value) {
      value = normalizeBindingTypeName(value);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(value, base, argText) && !base.empty()) {
        value = base;
      }
      if (!value.empty() && value.front() == '/') {
        value.erase(value.begin());
      }
      const size_t slash = value.find_last_of('/');
      return slash == std::string::npos ? value : value.substr(slash + 1);
    };
    auto typeMatches = [&](std::string_view candidate, std::string_view expected) {
      return candidate == expected || normalizedTypeLeafName(std::string(candidate)) == expected;
    };
    auto isCanonicalSoaWrapperMethodName = [](std::string_view methodName) {
      return collection_helpers::isCountHelperName(methodName) ||
             collection_helpers::isGetHelperName(methodName) ||
             collection_helpers::isRefHelperName(methodName) ||
             collection_helpers::isToAosHelperName(methodName) ||
             methodName == "push" || methodName == "reserve";
    };
    const std::string normalizedMethodName =
        std::string(normalizeFileResultMethodName(expr.name()));
    const std::string normalizedFileErrorMethodName =
        std::string(normalizeFileErrorResultMethodName(expr.name()));
    if (receiver.kind() == Expr::Kind::Name && receiver.name() == "FileError" &&
        (normalizedFileErrorMethodName == "why" || normalizedFileErrorMethodName == "is_eof" ||
         normalizedFileErrorMethodName == "eof" || normalizedFileErrorMethodName == "status" ||
         normalizedFileErrorMethodName == "result")) {
      return nameResolver_.preferredFileErrorHelperTarget(normalizedFileErrorMethodName);
    }
    if (typeMatches(receiverTypeName, "FileError") &&
        (normalizedFileErrorMethodName == "why" || normalizedFileErrorMethodName == "is_eof" ||
         normalizedFileErrorMethodName == "status" || normalizedFileErrorMethodName == "result")) {
      return nameResolver_.preferredFileErrorHelperTarget(normalizedFileErrorMethodName);
    }
    if (typeMatches(receiverTypeName, "ImageError") &&
        (expr.name() == "why" || expr.name() == "status" || expr.name() == "result")) {
      return preferredImageErrorHelperTarget(expr.name());
    }
    if (typeMatches(receiverTypeName, "ContainerError") &&
        (expr.name() == "why" || expr.name() == "status" || expr.name() == "result")) {
      return nameResolver_.preferredContainerErrorHelperTarget(expr.name());
    }
    if (typeMatches(receiverTypeName, "GfxError") &&
        (expr.name() == "why" || expr.name() == "status" || expr.name() == "result")) {
      return nameResolver_.preferredGfxErrorHelperTarget(
          expr.name(),
          resolveStructTypePath(receiverTypeName, receiver.namespacePrefix(), state_.structNames));
    }
    if (receiverTypeName.empty() || typeMatches(receiverTypeName, "File")) {
      return "";
    }
    if (isPrimitiveBindingTypeName(receiverTypeName)) {
      return "/" + normalizeBindingTypeName(receiverTypeName) + "/" + expr.name();
    }
    std::string resolvedType;
    if (!receiverTypeName.empty() && receiverTypeName.front() == '/') {
      resolvedType = receiverTypeName;
    } else {
      resolvedType =
          resolveStructTypePath(receiverTypeName, receiver.namespacePrefix(), state_.structNames);
      if (resolvedType.empty()) {
        auto importIt = nameResolver_.importAliases().find(receiverTypeName);
        if (importIt != nameResolver_.importAliases().end()) {
          resolvedType = importIt->second;
        }
      }
      if (resolvedType.empty()) {
        resolvedType = resolveTypePath(receiverTypeName, receiver.namespacePrefix());
      }
    }
    if (resolvedType.empty()) {
      return "";
    }
    if (resolvedType.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0 &&
        isCanonicalSoaWrapperMethodName(normalizedMethodName)) {
      return nameResolver_.preferredSoaHelperTargetForCollectionType(
          normalizedMethodName, collection_helpers::kRootedSoa);
    }
    return resolvedType + "/" + expr.name();
  };
  if (expr.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, expr.name())) {
      if (resolveResultTypeFromTypeName(bindingTypeText(*paramBinding), out)) {
        return true;
      }
    }
    auto it = locals.find(expr.name());
    if (it != locals.end() && resolveResultTypeFromTypeName(bindingTypeText(it->second), out)) {
      return true;
    }
    return false;
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  if (expr.isFieldAccess && expr.args().size() == 1) {
    BindingInfo fieldBinding;
    if (nameResolver_.resolveStructFieldBinding(
            params, locals, expr.args().front(), expr.name(), fieldBinding)) {
      return resolveResultTypeFromTypeName(bindingTypeText(fieldBinding), out);
    }
  }
  if (resolveDirectResultOkType(expr, params, locals, "", out)) {
    return true;
  }
  if (!expr.isMethodCall && isSimpleCallName(expr, "File") && expr.templateArgs().size() == 1) {
    out.isResult = true;
    out.hasValue = true;
    out.valueType = "File<" + expr.templateArgs().front() + ">";
    out.errorType = "FileError";
    return true;
  }
  if (isSimpleCallName(expr, "dereference") && expr.args().size() == 1) {
    std::string pointeeType;
    const Expr &target = expr.args().front();
    if (target.kind() == Expr::Kind::Name) {
      if (resolveBindingTypeText(target.name(), pointeeType)) {
        return resolveResultTypeFromTypeName(unwrapReferencePointerTypeText(pointeeType), out);
      }
    }
    std::string accessName;
    if (getBuiltinArrayAccessName(target, accessName) && target.args().size() == 2 &&
        !target.args().empty()) {
      const Expr &receiver = target.args().front();
      if (receiver.kind() == Expr::Kind::Name &&
          resolveBindingTypeText(receiver.name(), pointeeType)) {
        std::string elemType;
        if (resolveResultTypeFromTypeName(unwrapReferencePointerTypeText(pointeeType), out)) {
          return true;
        }
        if (const BindingInfo *binding = findParamBinding(params, receiver.name())) {
          if (getArgsPackElementType(*binding, elemType)) {
            return resolveResultTypeFromTypeName(unwrapReferencePointerTypeText(elemType), out);
          }
        } else if (auto it = locals.find(receiver.name()); it != locals.end()) {
          if (getArgsPackElementType(it->second, elemType)) {
            return resolveResultTypeFromTypeName(unwrapReferencePointerTypeText(elemType), out);
          }
        }
      }
    }
  }
  std::string accessName;
  if (getBuiltinArrayAccessName(expr, accessName) && expr.args().size() == 2 &&
      !expr.args().empty()) {
    const Expr &receiver = expr.args().front();
    if (receiver.kind() == Expr::Kind::Name) {
      const BindingInfo *binding = findParamBinding(params, receiver.name());
      if (!binding) {
        auto it = locals.find(receiver.name());
        if (it != locals.end()) {
          binding = &it->second;
        }
      }
      std::string elemType;
      if (binding != nullptr && getArgsPackElementType(*binding, elemType)) {
        return resolveResultTypeFromTypeName(unwrapReferencePointerTypeText(elemType), out);
      }
    }
  }
  if (expr.isMethodCall ||
      isSimpleCallName(expr, "Result.map") ||
      isSimpleCallName(expr, "Result.and_then") ||
      isSimpleCallName(expr, "Result.map2")) {
    const bool resultReceiverMethod =
        expr.isMethodCall && !expr.args().empty() &&
        expr.args().front().kind() == Expr::Kind::Name &&
        normalizeBindingTypeName(expr.args().front().name()) == "Result";
    const auto isStaticResultCall = [&](std::string_view methodName) {
      const std::string qualifiedName = "Result." + std::string(methodName);
      return !expr.isMethodCall &&
             (isSimpleCallName(expr, qualifiedName.c_str()) ||
              nameResolver_.resolveCalleePath(expr) == "/result/" + std::string(methodName) ||
              nameResolver_.resolveCalleePath(expr) == "/Result/" + std::string(methodName));
    };
    if (resultReceiverMethod || isStaticResultCall("map") ||
        isStaticResultCall("and_then") || isStaticResultCall("map2")) {
      if (((resultReceiverMethod && (expr.name() == "map" || expr.name() == "and_then") &&
            expr.args().size() == 3) ||
           ((!resultReceiverMethod &&
             (isStaticResultCall("map") || isStaticResultCall("and_then"))) &&
            expr.args().size() == 2))) {
        const bool isMap = resultReceiverMethod ? expr.name() == "map" : isStaticResultCall("map");
        const size_t sourceIndex = resultReceiverMethod ? 1u : 0u;
        const size_t lambdaIndex = resultReceiverMethod ? 2u : 1u;
        ResultTypeInfo argResult;
        if (!resolveResultTypeForExpr(expr.args()[sourceIndex], params, locals, argResult) ||
            !argResult.isResult || !argResult.hasValue) {
          return false;
        }
        if (isMap) {
          std::string mappedType;
          if (!inferLambdaBodyTypeText(expr.args()[lambdaIndex], mappedType) ||
              mappedType.empty()) {
            return false;
          }
          out.isResult = true;
          out.hasValue = true;
          out.valueType = std::move(mappedType);
          out.errorType = argResult.errorType;
          return true;
        }
        ResultTypeInfo chainedResult;
        if (!inferLambdaBodyResultType(
                expr.args()[lambdaIndex], argResult.errorType, chainedResult) ||
            !chainedResult.isResult) {
          return false;
        }
        if (!chainedResult.errorType.empty() && !argResult.errorType.empty() &&
            !errorTypesMatch(
                chainedResult.errorType, argResult.errorType, expr.namespacePrefix())) {
          return false;
        }
        out = std::move(chainedResult);
        return true;
      }
      if (((resultReceiverMethod && expr.name() == "map2" && expr.args().size() == 4) ||
           (!resultReceiverMethod && isStaticResultCall("map2") && expr.args().size() == 3))) {
        const size_t leftIndex = resultReceiverMethod ? 1u : 0u;
        const size_t rightIndex = resultReceiverMethod ? 2u : 1u;
        const size_t lambdaIndex = resultReceiverMethod ? 3u : 2u;
        ResultTypeInfo leftResult;
        ResultTypeInfo rightResult;
        if (!resolveResultTypeForExpr(expr.args()[leftIndex], params, locals, leftResult) ||
            !leftResult.isResult || !leftResult.hasValue ||
            !resolveResultTypeForExpr(expr.args()[rightIndex], params, locals, rightResult) ||
            !rightResult.isResult || !rightResult.hasValue) {
          return false;
        }
        if (!errorTypesMatch(leftResult.errorType, rightResult.errorType, expr.namespacePrefix())) {
          return false;
        }
        std::string mappedType;
        if (!inferLambdaBodyTypeText(expr.args()[lambdaIndex], mappedType) || mappedType.empty()) {
          return false;
        }
        out.isResult = true;
        out.hasValue = true;
        out.valueType = std::move(mappedType);
        out.errorType = leftResult.errorType;
        return true;
      }
    }
    // A method the receiver's own type defines wins over the File helper names.
    const std::string resolvedMethodPath =
        nameResolver_.resolveExprConcreteCallPath(params, locals, expr, resolveMethodResultPath());
    if (!resolvedMethodPath.empty()) {
      auto it = state_.defMap.find(resolvedMethodPath);
      if (it != state_.defMap.end() && it->second != nullptr) {
        return resolveDefinitionResultType(*it->second, out);
      }
    }
    const std::string normalizedMethodName =
        std::string(normalizeFileResultMethodName(expr.name()));
    if (normalizedMethodName == "write" || normalizedMethodName == "write_line" ||
        normalizedMethodName == "write_byte" || normalizedMethodName == "read_byte" ||
        normalizedMethodName == "write_bytes" || normalizedMethodName == "flush" ||
        normalizedMethodName == "close") {
      out.isResult = true;
      out.hasValue = false;
      out.errorType = "FileError";
      return true;
    }
    if (expr.name() == "tryAt" && !expr.args().empty()) {
      std::string receiverTypeText;
      if (resolveKeyValueReceiverTypeText(expr.args().front(), receiverTypeText) &&
          resolveBuiltinKeyValueResultType(receiverTypeText)) {
        return true;
      }
    }
  }
  if (!expr.isMethodCall) {
    const std::string resolved = nameResolver_.resolveCalleePath(expr);
    auto it = state_.defMap.find(resolved);
    if (it != state_.defMap.end() && it->second != nullptr) {
      return resolveDefinitionResultType(*it->second, out);
    }
    if (isMapTryAtResultHelperCall(resolved, expr) && !expr.args().empty()) {
      const Expr *receiverExpr = &expr.args().front();
      if (hasNamedArguments(expr.argNames())) {
        for (size_t i = 0; i < expr.args().size(); ++i) {
          if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
              *expr.argNames()[i] == "values") {
            receiverExpr = &expr.args()[i];
            break;
          }
        }
      }
      std::string receiverTypeText;
      if (resolveKeyValueReceiverTypeText(*receiverExpr, receiverTypeText) &&
          resolveBuiltinKeyValueResultType(receiverTypeText)) {
        return true;
      }
    }
  }
  return false;
}

bool TypeCheckerInference::errorTypesMatch(const std::string &left,
                                           const std::string &right,
                                           const std::string &namespacePrefix) const {
  const auto stripInnerWhitespace = [](const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char ch : text) {
      if (!std::isspace(ch)) {
        out.push_back(static_cast<char>(ch));
      }
    }
    return out;
  };
  const auto normalizeType = [&](const std::string &name) -> std::string {
    const std::string trimmed = trimText(name);
    const std::string normalized = normalizeBindingTypeName(trimmed);
    std::string base;
    std::string arg;
    if (splitTemplateTypeName(normalized, base, arg)) {
      if (isResultTypeBaseName(base)) {
        return "Result<" + stripInnerWhitespace(arg) + ">";
      }
      if (isBuiltinTemplateTypeName(base) || base == "array" || base == "vector" || base == "soa" ||
          base == "map" || base == "File") {
        return stripInnerWhitespace(normalized);
      }
    }
    if (normalized != trimmed || isPrimitiveBindingTypeName(trimmed)) {
      return stripInnerWhitespace(normalized);
    }
    if (!trimmed.empty() && trimmed[0] == '/') {
      return stripInnerWhitespace(trimmed);
    }
    if (auto aliasIt = nameResolver_.importAliases().find(trimmed);
        aliasIt != nameResolver_.importAliases().end()) {
      return stripInnerWhitespace(aliasIt->second);
    }
    return stripInnerWhitespace(resolveTypePath(trimmed, namespacePrefix));
  };
  const std::string normalizedLeft = normalizeType(left);
  const std::string normalizedRight = normalizeType(right);
  if (normalizedLeft == normalizedRight) {
    return true;
  }
  const std::string leftKeyValueIdentity =
      canonicalKeyValueIdentity(normalizedLeft);
  if (!leftKeyValueIdentity.empty() &&
      leftKeyValueIdentity == canonicalKeyValueIdentity(normalizedRight)) {
    return true;
  }
  auto isUnresolvedRelativeRootMatch = [&](const std::string &rawRelative,
                                           const std::string &normalizedRelative,
                                           const std::string &normalizedAbsolute) {
    const std::string trimmed = stripInnerWhitespace(trimText(rawRelative));
    return normalizedRelative.empty() &&
           !trimmed.empty() &&
           trimmed.front() != '/' &&
           normalizedAbsolute == "/" + trimmed;
  };
  auto rawRootMatch = [&](const std::string &rawAbsolute, const std::string &rawRelative) {
    const std::string absolute = stripInnerWhitespace(trimText(rawAbsolute));
    const std::string relative = stripInnerWhitespace(trimText(rawRelative));
    return !absolute.empty() &&
           absolute.front() == '/' &&
           !relative.empty() &&
           relative.front() != '/' &&
           absolute == "/" + relative;
  };
  return isUnresolvedRelativeRootMatch(left, normalizedLeft, normalizedRight) ||
         isUnresolvedRelativeRootMatch(right, normalizedRight, normalizedLeft) ||
         rawRootMatch(left, right) ||
         rawRootMatch(right, left);
}

bool TypeCheckerInference::parseOnErrorTransform(const std::vector<Transform> &transforms,
                                                 const std::string &namespacePrefix,
                                                 const std::string &context,
                                                 std::optional<OnErrorHandler> &out) {
  out.reset();
  auto failOnErrorTransformDiagnostic = [&](std::string message) -> bool {
    if (diagnostics_.currentDefinition() != nullptr) {
      return diagnostics_.failDefinitionDiagnostic(*diagnostics_.currentDefinition(),
                                                   std::move(message));
    }
    return diagnostics_.failUncontextualizedDiagnostic(std::move(message));
  };
  for (const auto &transform : transforms) {
    if (transform.name != "on_error") {
      continue;
    }
    // A handler whose shape is wrong is reported at the `on_error` transform that names it.
    auto failOnErrorHandlerShape = [&](const Definition &handlerDef, std::string message) -> bool {
      if (diagnostics_.error().empty()) {
        diagnostics_.clearStructuredDiagnosticContext();
      }
      diagnostics_.capturePrimarySpanIfUnset(transform.sourceLine, transform.sourceColumn);
      diagnostics_.captureRelatedSpan(
          handlerDef.sourceLine, handlerDef.sourceColumn, "definition: " + handlerDef.fullPath);
      return diagnostics_.failDiagnosticMessage(std::move(message));
    };
    if (out.has_value()) {
      return failOnErrorTransformDiagnostic("duplicate on_error transform on " + context);
    }
    if (transform.templateArgs.size() != 2) {
      return failOnErrorTransformDiagnostic("on_error requires exactly two template arguments on " +
                                            context);
    }
    OnErrorHandler handler;
    handler.errorType = transform.templateArgs.front();
    Expr handlerExpr;
    handlerExpr.setKind(Expr::Kind::Name);
    handlerExpr.setName(transform.templateArgs[1]);
    handlerExpr.setNamespacePrefix(namespacePrefix);
    handler.handlerPath = nameResolver_.resolveCalleePath(handlerExpr);
    if (state_.defMap.count(handler.handlerPath) == 0) {
      return failOnErrorTransformDiagnostic("unknown on_error handler: " + handler.handlerPath);
    }
    auto paramIt = state_.paramsByDef.find(handler.handlerPath);
    if (paramIt == state_.paramsByDef.end() || paramIt->second.empty()) {
      return failOnErrorTransformDiagnostic("on_error handler requires an error parameter: " +
                                            handler.handlerPath);
    }
    const BindingInfo &paramBinding = paramIt->second.front().binding;
    if (!errorTypesMatch(handler.errorType, paramBinding.typeName, namespacePrefix)) {
      return failOnErrorHandlerShape(
          *state_.defMap.at(handler.handlerPath),
          "on_error handler error type mismatch: " + handler.handlerPath + " takes " +
              paramBinding.typeName + " as its first parameter, expected the error type " +
              handler.errorType);
    }
    const size_t expectedParams = 1 + transform.arguments.size();
    if (paramIt->second.size() != expectedParams) {
      return failOnErrorHandlerShape(
          *state_.defMap.at(handler.handlerPath),
          "on_error handler argument count mismatch: " + handler.handlerPath + " takes " +
              std::to_string(paramIt->second.size()) + " parameters, expected " +
              std::to_string(expectedParams) + " (the error of type " + handler.errorType +
              " and " + std::to_string(transform.arguments.size()) + " bound arguments)");
    }
    handler.boundArgs.reserve(transform.arguments.size());
    for (const auto &argText : transform.arguments) {
      Expr argExpr;
      if (!parseTransformArgumentExpr(diagnostics_, argText, namespacePrefix, argExpr)) {
        if (diagnostics_.error().empty()) {
          return failOnErrorTransformDiagnostic("invalid on_error argument on " +
                                                context);
        }
        return false;
      }
      handler.boundArgs.push_back(std::move(argExpr));
    }
    out = std::move(handler);
  }
  return true;
}

} // namespace primec::semantics
