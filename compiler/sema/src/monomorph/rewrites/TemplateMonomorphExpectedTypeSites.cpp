#include "monomorph/rewrites/TemplateMonomorphExpectedTypeSites.h"

#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace primec {

namespace {

// A declared type spelled as text (`Function<i32, i32>`, a `return<...>` or `args<...>` argument) as a transform.
std::optional<Transform> transformFromTypeText(const std::string &text) {
  Transform type;
  type.name = text;
  std::string base;
  std::string argText;
  if (semantics::splitTemplateTypeName(text, base, argText)) {
    std::vector<std::string> args;
    if (!semantics::splitTopLevelTemplateArgs(argText, args)) {
      return std::nullopt;
    }
    type.name = base;
    type.templateArgs = std::move(args);
  }
  return type;
}

// The conversions that may target a declared type.
std::vector<const ExpectedTypeConversion *> conversionsFor(const std::vector<const ExpectedTypeConversion *> &active,
                                                           const std::string &typeName) {
  std::vector<const ExpectedTypeConversion *> matching;
  for (const ExpectedTypeConversion *conversion : active) {
    if (conversion->mayBeTarget(typeName)) {
      matching.push_back(conversion);
    }
  }
  return matching;
}

bool convertAt(Expr &arg,
               const std::vector<const ExpectedTypeConversion *> &conversions,
               const std::vector<const ExpectedType *> &expected,
               const ExpectedTypeScope &scope,
               std::string &error) {
  for (const ExpectedTypeConversion *conversion : conversions) {
    if (!conversion->convert(arg, expected, scope, error)) {
      return false;
    }
  }
  return true;
}

bool convertAtSingle(Expr &arg,
                     const std::vector<const ExpectedTypeConversion *> &active,
                     const ExpectedType &expected,
                     const ExpectedTypeScope &scope,
                     std::string &error) {
  const std::vector<const ExpectedTypeConversion *> conversions = conversionsFor(active, expected.type.name);
  return conversions.empty() || convertAt(arg, conversions, {&expected}, scope, error);
}

// The type a variadic parameter (`[args<T>] values`) expects of each value; null for any other parameter.
std::optional<Transform> variadicElementType(const Expr &param) {
  const Transform *type = bindingTypeTransform(param);
  if (type == nullptr || type->name != "args" || type->templateArgs.size() != 1) {
    return std::nullopt;
  }
  return transformFromTypeText(type->templateArgs.front());
}

// Whether any binding (parameter or field) is declared with a type a conversion may target: the cheap test before
// matching arguments.
bool declaresTargetBinding(const std::vector<Expr> &bindings,
                           const std::vector<const ExpectedTypeConversion *> &active) {
  for (const Expr &binding : bindings) {
    if (!binding.isBinding) {
      continue;
    }
    const Transform *type = bindingTypeTransform(binding);
    if (type == nullptr) {
      continue;
    }
    const std::string &name =
        type->name == "args" && type->templateArgs.size() == 1 ? type->templateArgs.front() : type->name;
    for (const ExpectedTypeConversion *conversion : active) {
      if (conversion->mayBeTarget(name)) {
        return true;
      }
    }
  }
  return false;
}

// The struct a receiver's type name stands for, seen from `namespacePrefix`: a name written bare in a method of a struct
// is the struct of the enclosing namespace (`Compiler` in `/std/build/Build` is `/std/build/Compiler`), so the
// namespaces around the method are tried from the innermost out.
std::string resolveReceiverTypePath(const std::string &typeName,
                                    const std::string &namespacePrefix,
                                    const Context &ctx) {
  std::string scope = namespacePrefix;
  while (true) {
    const std::string path =
        resolveStructLikeTypePathForTemplatedVectorFallback(typeName, scope, ctx);
    if (!path.empty() || scope.empty()) {
      return path;
    }
    const size_t slash = scope.rfind('/');
    scope = slash == std::string::npos ? std::string() : scope.substr(0, slash);
  }
}

// The struct path of a receiver expression (through a `Reference` or `Pointer`); empty when it is not known.
std::string receiverStructPath(const Expr &receiver, const ExpectedTypeScope &scope) {
  Context &ctx = scope.ctx;
  std::string receiverPath = resolveStructLikeExprPathForTemplatedVectorFallback(
      receiver, scope.locals, scope.namespacePrefix, ctx, scope.allowMathBare);
  if (receiverPath.empty()) {
    semantics::BindingInfo receiverInfo;
    if (!inferBindingTypeForMonomorph(
            receiver, scope.params, scope.locals, scope.allowMathBare, ctx, receiverInfo)) {
      return {};
    }
    const bool borrowed =
        receiverInfo.typeName == "Reference" || receiverInfo.typeName == "Pointer";
    receiverPath =
        resolveReceiverTypePath(borrowed ? receiverInfo.typeTemplateArg : receiverInfo.typeName,
                                scope.namespacePrefix,
                                ctx);
  }
  if (receiverPath.empty() || receiverPath.front() != '/') {
    return {};
  }
  return receiverPath;
}

// The path of the definition (or overload family) a call or method call names; empty when it is not known.
std::string conversionCalleePath(const Expr &expr, const ExpectedTypeScope &scope) {
  Context &ctx = scope.ctx;
  std::string path;
  if (expr.isMethodCall) {
    const std::string receiverPath = receiverStructPath(expr.args().front(), scope);
    if (receiverPath.empty()) {
      return {};
    }
    path = receiverPath + "/" + expr.name();
    // Inside an instance of a generic struct the receiver `this` is the instance (`/Reg__t1a2b`), whose methods are
    // still the source struct's (`/Reg/add`).
    const bool isThis =
        expr.args().front().kind() == Expr::Kind::Name && expr.args().front().name() == "this";
    const size_t instance = receiverPath.rfind("__t");
    if (isThis && instance != std::string::npos && instance > receiverPath.rfind('/') + 1 &&
        ctx.sourceDefs.find(path) == ctx.sourceDefs.end() &&
        ctx.helperOverloads.find(path) == ctx.helperOverloads.end()) {
      path = receiverPath.substr(0, instance) + "/" + expr.name();
    }
  } else {
    path = resolveCalleePath(expr, scope.namespacePrefix, ctx, &scope.locals, &scope.params);
  }
  return path;
}

// The definitions a call or method call can target, before monomorphization: one, or the same-arity overloads of a
// family in overload order. A generic candidate is null (its parameter types are not known here).
std::vector<const Definition *> conversionCallees(const Expr &expr,
                                                  const ExpectedTypeScope &scope) {
  Context &ctx = scope.ctx;
  const std::string path = conversionCalleePath(expr, scope);
  if (path.empty()) {
    return {};
  }
  auto genericOrNull = [](const Definition &def) { return def.templateArgs.empty() ? &def : nullptr; };
  if (auto defIt = ctx.sourceDefs.find(path); defIt != ctx.sourceDefs.end()) {
    return {genericOrNull(defIt->second)};
  }
  auto overloadIt = ctx.helperOverloads.find(path);
  if (overloadIt == ctx.helperOverloads.end()) {
    return {};
  }
  // An overload's arity counts the receiver of a method (`this` or `self`), as the call's arguments do.
  const size_t argumentCount = expr.args().size();
  std::vector<const Definition *> candidates;
  for (const HelperOverloadEntry &entry : overloadIt->second) {
    if (entry.isVariadic || entry.parameterCount != argumentCount) {
      continue;
    }
    auto defIt = ctx.sourceDefs.find(entry.internalPath);
    if (defIt == ctx.sourceDefs.end()) {
      continue;
    }
    candidates.push_back(genericOrNull(defIt->second));
  }
  return candidates;
}

// The parameter type `callee` expects of each argument of `expr`; unset where it is not known.
//
// `receiverScope` is set for a call on `this`: the callee is then a method of the struct whose instance the scope is
// rewriting, so its parameter types name the template parameters the scope's mapping resolves.
std::vector<std::optional<ExpectedType>> expectedParameterTypes(
    const Expr &expr, const Definition &callee, const ExpectedTypeScope *receiverScope) {
  const SubstMap *mapping = receiverScope == nullptr ? nullptr : &receiverScope->mapping;
  const std::unordered_set<std::string> *allowedParams =
      receiverScope == nullptr ? nullptr : &receiverScope->allowedParams;
  std::vector<std::optional<ExpectedType>> expected(expr.args().size());
  size_t offset = 0;
  if (expr.isMethodCall &&
      (callee.parameters.size() < expr.args().size() || callee.parameters.empty() ||
       callee.parameters.front().name() != "self")) {
    offset = 1;  // the receiver is the implicit `this`
  }
  std::optional<Transform> variadic;
  if (!callee.parameters.empty()) {
    variadic = variadicElementType(callee.parameters.back());
  }
  size_t positional = 0;
  for (size_t i = offset; i < expr.args().size(); ++i) {
    if (expr.args()[i].isSpread) {
      break;
    }
    const Expr *param = nullptr;
    if (i < expr.argNames().size() && expr.argNames()[i].has_value()) {
      for (const Expr &candidate : callee.parameters) {
        if (candidate.name() == *expr.argNames()[i]) {
          param = &candidate;
          break;
        }
      }
    } else if (variadic.has_value() && positional + 1 >= callee.parameters.size()) {
      expected[i] = ExpectedType{*variadic, callee.namespacePrefix, mapping, allowedParams};
      ++positional;
      continue;
    } else if (positional < callee.parameters.size()) {
      param = &callee.parameters[positional++];
    }
    const Transform *type = param == nullptr ? nullptr : bindingTypeTransform(*param);
    if (type != nullptr) {
      expected[i] = ExpectedType{*type, callee.namespacePrefix, mapping, allowedParams};
    }
  }
  return expected;
}

// The parameter types a generic method (`push<T>([Box<T> mut] values, [T move] value)`) expects of the arguments of
// a method call whose receiver type spells the template argument (`Box<String>`): the method's own `T` replaced by
// that spelling, which resolves in the caller's namespace. Empty entries where the type is not known.
std::vector<std::optional<ExpectedType>>
genericMethodParameterTypes(const Expr &expr, const ExpectedTypeScope &scope) {
  std::vector<std::optional<ExpectedType>> none(expr.args().size());
  // A call that names its template arguments (`gen<String>("abc")`): a parameter typed by a template parameter of the
  // callee expects the argument spelled at the call.
  if (!expr.isMethodCall && !expr.templateArgs().empty()) {
    const std::string callee = conversionCalleePath(expr, scope);
    const auto defIt =
        callee.empty() ? scope.ctx.sourceDefs.end() : scope.ctx.sourceDefs.find(callee);
    if (defIt == scope.ctx.sourceDefs.end() || isStructDefinition(defIt->second) ||
        defIt->second.templateArgs.size() != expr.templateArgs().size() ||
        defIt->second.parameters.size() != expr.args().size()) {
      return none;
    }
    std::vector<std::optional<ExpectedType>> expected(expr.args().size());
    for (size_t i = 0; i < expr.args().size(); ++i) {
      const Transform *type = bindingTypeTransform(defIt->second.parameters[i]);
      if (type == nullptr || !type->templateArgs.empty()) {
        continue;
      }
      for (size_t j = 0; j < defIt->second.templateArgs.size(); ++j) {
        if (type->name == defIt->second.templateArgs[j] &&
            expr.templateArgs()[j].find('<') == std::string::npos) {
          Transform replaced = *type;
          replaced.name = expr.templateArgs()[j];
          expected[i] = ExpectedType{replaced, scope.namespacePrefix, nullptr, nullptr};
        }
      }
    }
    return expected;
  }
  if (!expr.isMethodCall || expr.args().empty()) {
    return none;
  }
  // The builtin vector has no definition: its `push` takes an element of the vector's own element type.
  if (expr.name() == "push" && expr.args().size() == 2) {
    semantics::BindingInfo vectorInfo;
    if (inferBindingTypeForMonomorph(expr.args().front(),
                                     scope.params,
                                     scope.locals,
                                     scope.allowMathBare,
                                     scope.ctx,
                                     vectorInfo)) {
      std::string element;
      if (vectorInfo.typeName == "vector" && !vectorInfo.typeTemplateArg.empty()) {
        element = vectorInfo.typeTemplateArg;
      } else if (vectorInfo.typeName == "Reference" || vectorInfo.typeName == "Pointer") {
        std::string base;
        std::string argument;
        if (semantics::splitTemplateTypeName(vectorInfo.typeTemplateArg, base, argument) &&
            base == "vector") {
          element = argument;
        }
      }
      if (!element.empty() && element.find(',') == std::string::npos) {
        Transform type;
        type.name = element;
        none[1] = ExpectedType{type, scope.namespacePrefix, nullptr, nullptr};
        return none;
      }
    }
  }
  std::string path = conversionCalleePath(expr, scope);
  if (path.empty()) {
    return none;
  }
  auto defIt = scope.ctx.sourceDefs.find(path);
  if (defIt == scope.ctx.sourceDefs.end()) {
    // A method written beside its struct (`/ns/push` for a `Box` of `/ns`) is a function of the namespace.
    const std::string receiverPath = receiverStructPath(expr.args().front(), scope);
    const size_t slash = receiverPath.rfind('/');
    if (slash == std::string::npos) {
      return none;
    }
    path = receiverPath.substr(0, slash) + "/" + expr.name();
    defIt = scope.ctx.sourceDefs.find(path);
  }
  if (defIt == scope.ctx.sourceDefs.end()) {
    return none;
  }
  const Definition &callee = defIt->second;
  if (callee.templateArgs.size() != 1 || callee.parameters.empty() || isStructDefinition(callee)) {
    return none;
  }
  const Transform *selfType = bindingTypeTransform(callee.parameters.front());
  if (selfType == nullptr || selfType->templateArgs.size() != 1 ||
      selfType->templateArgs.front() != callee.templateArgs.front()) {
    return none;
  }
  semantics::BindingInfo receiverInfo;
  if (!inferBindingTypeForMonomorph(expr.args().front(),
                                    scope.params,
                                    scope.locals,
                                    scope.allowMathBare,
                                    scope.ctx,
                                    receiverInfo)) {
    return none;
  }
  std::string argument = receiverInfo.typeTemplateArg;
  if (argument.empty()) {
    // The receiver is an instance already (`Box__t31..`): the specialization it was made for names its argument.
    for (const auto &entry : scope.ctx.specializationCache) {
      const size_t open = entry.first.find('<');
      if (entry.second == receiverInfo.typeName && open != std::string::npos &&
          entry.first.back() == '>') {
        argument = entry.first.substr(open + 1, entry.first.size() - open - 2);
        // A type argument of the key is spelled `type:Name`.
        argument = argument.rfind("type:", 0) == 0 ? argument.substr(5) : std::string();
        break;
      }
    }
  }
  if (receiverInfo.typeName == "Reference" || receiverInfo.typeName == "Pointer") {
    std::string base;
    if (!semantics::splitTemplateTypeName(receiverInfo.typeTemplateArg, base, argument)) {
      return none;
    }
  }
  if (argument.empty() || argument.find(',') != std::string::npos) {
    return none;
  }
  // The method is a function of the namespace: its first parameter is the receiver, then one parameter per argument.
  std::vector<std::optional<ExpectedType>> expected(expr.args().size());
  if (callee.parameters.size() != expr.args().size()) {
    return none;
  }
  for (size_t i = 1; i < expr.args().size(); ++i) {
    const Transform *type = bindingTypeTransform(callee.parameters[i]);
    if (type != nullptr && type->name == callee.templateArgs.front() &&
        type->templateArgs.empty()) {
      Transform replaced = *type;
      replaced.name = argument;
      expected[i] = ExpectedType{replaced, scope.namespacePrefix, nullptr, nullptr};
    }
  }
  return expected;
}

bool rewriteCallSite(Expr &expr,
                     const std::vector<const ExpectedTypeConversion *> &active,
                     const ExpectedTypeScope &scope,
                     std::string &error) {
  // Resolve the callee only when an argument may need a conversion.
  bool anyCandidateArgument = false;
  for (size_t i = expr.isMethodCall ? 1 : 0; i < expr.args().size() && !anyCandidateArgument; ++i) {
    for (const ExpectedTypeConversion *conversion : active) {
      if (conversion->mayConvert(expr.args()[i], scope)) {
        anyCandidateArgument = true;
        break;
      }
    }
  }
  if (!anyCandidateArgument) {
    return true;
  }
  std::vector<const Definition *> callees = conversionCallees(expr, scope);
  std::vector<std::optional<ExpectedType>> genericTypes;
  if (callees.empty() || (callees.size() == 1 && callees.front() == nullptr)) {
    genericTypes = genericMethodParameterTypes(expr, scope);
    if (callees.empty() && !genericTypes.empty()) {
      callees.push_back(nullptr);
    }
  }
  bool anyTarget =
      !genericTypes.empty() &&
      std::any_of(
          genericTypes.begin(), genericTypes.end(), [&](const std::optional<ExpectedType> &type) {
            return type.has_value() && !conversionsFor(active, type->type.name).empty();
          });
  for (const Definition *callee : callees) {
    if (callee != nullptr && !isStructDefinition(*callee) && declaresTargetBinding(callee->parameters, active)) {
      anyTarget = true;
    }
  }
  if (!anyTarget) {
    return true;
  }
  const bool callsThis = expr.isMethodCall && expr.args().front().kind() == Expr::Kind::Name &&
                         expr.args().front().name() == "this";
  std::vector<std::vector<std::optional<ExpectedType>>> perCallee;
  perCallee.reserve(callees.size());
  for (const Definition *callee : callees) {
    if (callee == nullptr && !genericTypes.empty()) {
      perCallee.push_back(genericTypes);
    } else if (callee == nullptr || isStructDefinition(*callee)) {
      perCallee.emplace_back(expr.args().size());
    } else {
      perCallee.push_back(expectedParameterTypes(expr, *callee, callsThis ? &scope : nullptr));
    }
  }
  for (size_t i = expr.isMethodCall ? 1 : 0; i < expr.args().size(); ++i) {
    std::vector<const ExpectedType *> expected;
    std::vector<const ExpectedTypeConversion *> conversions;
    for (const auto &types : perCallee) {
      const std::optional<ExpectedType> &type = types[i];
      expected.push_back(type.has_value() ? &*type : nullptr);
      if (!type.has_value()) {
        continue;
      }
      for (const ExpectedTypeConversion *conversion : conversionsFor(active, type->type.name)) {
        if (std::find(conversions.begin(), conversions.end(), conversion) == conversions.end()) {
          conversions.push_back(conversion);
        }
      }
    }
    if (!conversions.empty() &&
        !convertAt(expr.mutableArgs()[i], conversions, expected, scope, error)) {
      return false;
    }
  }
  return true;
}

// Whether a brace constructor's only argument is a value block whose statements are its positional values.
bool constructorBlockValues(const Expr &expr) {
  if (expr.args().size() != 1 ||
      (!expr.argNames().empty() && expr.argNames().front().has_value())) {
    return false;
  }
  const Expr &block = expr.args().front();
  if (block.kind() != Expr::Kind::Call || block.name() != "block" || !block.hasBodyArguments ||
      !block.args().empty() || !block.templateArgs().empty()) {
    return false;
  }
  return std::none_of(block.bodyArguments().begin(),
                      block.bodyArguments().end(),
                      [](const Expr &value) { return value.isBinding; });
}

// Whether a field's declared type names a template parameter of its struct. A generic struct converts only at the
// other fields: the type of such a field is the same in every instance.
bool fieldTypeNamesTemplateParam(const Definition &structDef, const Transform &type) {
  if (structDef.templateArgs.empty()) {
    return false;
  }
  std::vector<std::string> texts{type.name};
  texts.insert(texts.end(), type.templateArgs.begin(), type.templateArgs.end());
  for (const std::string &text : texts) {
    size_t pos = 0;
    while (pos < text.size()) {
      if (!(std::isalnum(static_cast<unsigned char>(text[pos])) || text[pos] == '_')) {
        ++pos;
        continue;
      }
      const size_t start = pos;
      while (pos < text.size() &&
             (std::isalnum(static_cast<unsigned char>(text[pos])) || text[pos] == '_')) {
        ++pos;
      }
      if (std::find(structDef.templateArgs.begin(),
                    structDef.templateArgs.end(),
                    text.substr(start, pos - start)) != structDef.templateArgs.end()) {
        return true;
      }
    }
  }
  return false;
}

bool rewriteBraceConstructorSite(Expr &expr,
                                 const std::vector<const ExpectedTypeConversion *> &conversions,
                                 const ExpectedTypeScope &scope,
                                 std::string &error) {
  std::vector<const ExpectedTypeConversion *> active;
  for (const ExpectedTypeConversion *conversion : conversions) {
    if (!conversion->skipsConstructor(expr.name())) {
      active.push_back(conversion);
    }
  }
  if (active.empty()) {
    return true;
  }
  const std::string path = resolveCalleePath(expr, scope.namespacePrefix, scope.ctx, &scope.locals, &scope.params);
  auto defIt = scope.ctx.sourceDefs.find(path);
  if (defIt == scope.ctx.sourceDefs.end() || !isStructDefinition(defIt->second) ||
      !declaresTargetBinding(defIt->second.statements, active)) {
    return true;
  }
  const Definition &structDef = defIt->second;
  std::vector<const Expr *> fields;
  for (const Expr &stmt : structDef.statements) {
    bool isStatic = false;
    for (const Transform &transform : stmt.transforms()) {
      isStatic = isStatic || transform.name == "static";
    }
    if (stmt.isBinding && !isStatic) {
      fields.push_back(&stmt);
    }
  }
  // One positional value is parsed as a value block (`Counter{5}` is `Counter(block() { 5 })`); the validator reads the
  // block's statements as the positional values, so they take the fields' types in order.
  const bool blockValues = constructorBlockValues(expr);
  std::vector<Expr> &values =
      blockValues ? expr.mutableArgs().front().mutableBodyArguments() : expr.mutableArgs();
  const std::vector<std::optional<std::string>> noNames;
  const std::vector<std::optional<std::string>> &names = blockValues ? noNames : expr.argNames();
  size_t positional = 0;
  for (size_t i = 0; i < values.size(); ++i) {
    const Expr *field = nullptr;
    if (i < names.size() && names[i].has_value()) {
      for (const Expr *candidate : fields) {
        if (candidate->name() == *names[i]) {
          field = candidate;
          break;
        }
      }
    } else if (positional < fields.size()) {
      field = fields[positional++];
    }
    const Transform *type = field == nullptr ? nullptr : bindingTypeTransform(*field);
    if (type != nullptr && !fieldTypeNamesTemplateParam(structDef, *type) &&
        !convertAtSingle(
            values[i], active, ExpectedType{*type, structDef.namespacePrefix}, scope, error)) {
      return false;
    }
  }
  return true;
}

bool rewriteReturnSite(Expr &expr,
                       const std::vector<const ExpectedTypeConversion *> &active,
                       const ExpectedTypeScope &scope,
                       std::string &error) {
  const Definition *current = scope.ctx.currentRewriteDefinition;
  if (current == nullptr) {
    return true;
  }
  for (const Transform &transform : current->transforms) {
    // The return type is `return<T>` or, in the surface form, the bare type transform `[T]`.
    const bool bareType = transform.templateArgs.empty() && transform.arguments.empty() &&
                          !isFieldQualifierTransformName(transform.name) &&
                          !conversionsFor(active, transform.name).empty();
    if (!bareType && (transform.name != "return" || transform.templateArgs.size() != 1)) {
      continue;
    }
    const std::string &typeText = bareType ? transform.name : transform.templateArgs.front();
    if (conversionsFor(active, typeText).empty()) {
      continue;
    }
    std::optional<Transform> type = transformFromTypeText(typeText);
    if (!type.has_value()) {
      return true;
    }
    const ExpectedType expected{*type, scope.namespacePrefix, &scope.mapping, &scope.allowedParams};
    if (!convertAtSingle(expr.mutableArgs().front(), active, expected, scope, error)) {
      return false;
    }
  }
  return true;
}

bool rewriteAssignmentSite(Expr &expr,
                           const std::vector<const ExpectedTypeConversion *> &active,
                           const ExpectedTypeScope &scope,
                           std::string &error) {
  const semantics::BindingInfo *target = nullptr;
  if (auto localIt = scope.locals.find(expr.args().front().name()); localIt != scope.locals.end()) {
    target = &localIt->second;
  } else {
    for (const semantics::ParameterInfo &param : scope.params) {
      if (param.name == expr.args().front().name()) {
        target = &param.binding;
        break;
      }
    }
  }
  if (target == nullptr) {
    return true;
  }
  ExpectedType expected;
  expected.type.name = target->typeName;
  if (!target->typeTemplateArg.empty()) {
    expected.type.templateArgs.push_back(target->typeTemplateArg);
  }
  expected.typeNamespace = scope.namespacePrefix;
  expected.resolved = true;
  return convertAtSingle(expr.mutableArgs()[1], active, expected, scope, error);
}

// `receiver.field = value`: the field's declared type, in its struct's namespace.
bool rewriteFieldAssignmentSite(Expr &expr,
                                const std::vector<const ExpectedTypeConversion *> &active,
                                const ExpectedTypeScope &scope,
                                std::string &error) {
  Expr &value = expr.mutableArgs()[1];
  if (std::none_of(active.begin(), active.end(), [&](const ExpectedTypeConversion *conversion) {
        return conversion->mayConvert(value, scope);
      })) {
    return true;
  }
  const Expr &target = expr.args().front();
  const std::string structPath = receiverStructPath(target.args().front(), scope);
  auto defIt =
      structPath.empty() ? scope.ctx.sourceDefs.end() : scope.ctx.sourceDefs.find(structPath);
  if (defIt == scope.ctx.sourceDefs.end() || !isStructDefinition(defIt->second)) {
    return true;
  }
  const Definition &structDef = defIt->second;
  for (const Expr &field : structDef.statements) {
    if (!field.isBinding || field.name() != target.name()) {
      continue;
    }
    const Transform *type = bindingTypeTransform(field);
    if (type == nullptr || fieldTypeNamesTemplateParam(structDef, *type)) {
      return true;
    }
    return convertAtSingle(
        value, active, ExpectedType{*type, structDef.namespacePrefix}, scope, error);
  }
  return true;
}

} // namespace

bool isFieldQualifierTransformName(const std::string &name) {
  return name == "mut" || name == "public" || name == "private" || name == "static" ||
         name == "ctor_only" || name == "copy" || name == "move" || name == "restrict" ||
         name == "unsafe";
}

const Transform *bindingTypeTransform(const Expr &binding) {
  for (const Transform &transform : binding.transforms()) {
    if (!isFieldQualifierTransformName(transform.name)) {
      return &transform;
    }
  }
  return nullptr;
}

std::string expectedTypePathLeaf(const std::string &path) {
  const size_t slash = path.rfind('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool rewriteExpectedTypeSites(Expr &expr,
                              const std::vector<const ExpectedTypeConversion *> &conversions,
                              const ExpectedTypeScope &scope,
                              std::string &error) {
  if (expr.kind() != Expr::Kind::Call || expr.args().empty()) {
    return true;
  }
  std::vector<const ExpectedTypeConversion *> active;
  for (const ExpectedTypeConversion *conversion : conversions) {
    if (conversion->enabled(scope.ctx)) {
      active.push_back(conversion);
    }
  }
  if (active.empty()) {
    return true;
  }
  // `[T mut] name{value}`: the binding's own type, already rewritten.
  if (expr.isBinding) {
    if (expr.args().size() == 1) {
      if (const Transform *type = bindingTypeTransform(expr)) {
        const ExpectedType expected{*type, scope.namespacePrefix, &scope.mapping, &scope.allowedParams};
        return convertAtSingle(expr.mutableArgs().front(), active, expected, scope, error);
      }
    }
    return true;
  }
  if (expr.isFieldAccess || expr.isLambda) {
    return true;
  }
  if (!expr.isMethodCall && !expr.isBraceConstructor && expr.args().size() == 1 &&
      expr.name() == "return") {
    return rewriteReturnSite(expr, active, scope, error);
  }
  if (!expr.isMethodCall && !expr.isBraceConstructor && expr.args().size() == 2 &&
      expr.name() == "assign" && expr.args().front().kind() == Expr::Kind::Name) {
    return rewriteAssignmentSite(expr, active, scope, error);
  }
  if (!expr.isMethodCall && !expr.isBraceConstructor && expr.args().size() == 2 &&
      expr.name() == "assign" && expr.args().front().kind() == Expr::Kind::Call &&
      expr.args().front().isFieldAccess && expr.args().front().args().size() == 1) {
    return rewriteFieldAssignmentSite(expr, active, scope, error);
  }
  if (expr.isBraceConstructor) {
    return rewriteBraceConstructorSite(expr, active, scope, error);
  }
  if (expr.name().empty()) {
    return true;
  }
  return rewriteCallSite(expr, active, scope, error);
}

} // namespace primec
