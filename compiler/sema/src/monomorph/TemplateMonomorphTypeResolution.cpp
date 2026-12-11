#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "primec/support/Ascii.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
#include "monomorph/TemplateMonomorphDefinitionBindingSetup.h"
#include "monomorph/collections/TemplateMonomorphDefinitionExperimentalCollectionRewrites.h"
#include "monomorph/TemplateMonomorphDefinitionReturnOrchestration.h"
#include "monomorph/rewrites/TemplateMonomorphDefinitionRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExecutionRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionArgumentRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTargetValueRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionRewrite.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphFinalOrchestration.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphMethodTargets.h"
#include "monomorph/TemplateMonomorphTemplateSpecialization.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "helpers/SemanticsHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "monomorph/TemplateMonomorphCoreUtilities.h"
#include "monomorph/TemplateMonomorphSetupUtilities.h"
#include "monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.h"
#include "monomorph/TemplateMonomorphSourceDefinitionSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorPaths.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <sstream>


namespace primec {

namespace {

// `Slice<T, Read>` and `Slice<T, Write>` name the read and write views of the stdlib's slice module
// (docs/spec/strings-and-views.md): the capability argument picks the struct (`ReadSlice<T>` or
// `WriteSlice<T>`), so a read view has no write operations at all. Rewrites `name` and drops the
// capability from `args`; leaves them alone for anything else.
void rewriteSliceCapabilityAlias(std::string &name, std::vector<std::string> &args) {
  const bool namesSlice = name == "Slice" || (name.size() > 6 && name.compare(name.size() - 6, 6, "/Slice") == 0);
  if (args.size() != 2 || !namesSlice) {
    return;
  }
  const std::string &capabilityText = args.back();
  const size_t capabilitySlash = capabilityText.find_last_of('/');
  const std::string capability =
      capabilitySlash == std::string::npos ? capabilityText : capabilityText.substr(capabilitySlash + 1);
  const char *viewName = capability == "Read" ? "ReadSlice"
                         : (capability == "Write" || capability == "ReadWrite") ? "WriteSlice"
                                                                                : nullptr;
  if (viewName != nullptr) {
    name.replace(name.size() - 5, 5, viewName);
    args.pop_back();
  }
}

} // namespace

bool splitTypePackExpansionText(const std::string &input, std::string &packNameOut) {
  const std::string trimmed = trimAscii(input);
  if (trimmed.size() <= 3 || trimmed.compare(trimmed.size() - 3, 3, "...") != 0) {
    return false;
  }
  packNameOut = trimAscii(trimmed.substr(0, trimmed.size() - 3));
  return !packNameOut.empty();
}

bool splitTypePackIndexText(const std::string &input,
                            std::string &packNameOut,
                            std::string &indexTextOut) {
  const std::string trimmed = trimAscii(input);
  if (trimmed.size() < 4 || trimmed.back() != ']') {
    return false;
  }
  int templateDepth = 0;
  for (size_t i = 0; i < trimmed.size(); ++i) {
    const char ch = trimmed[i];
    if (ch == '<') {
      ++templateDepth;
      continue;
    }
    if (ch == '>' && templateDepth > 0) {
      --templateDepth;
      continue;
    }
    if (ch != '[' || templateDepth != 0) {
      continue;
    }
    packNameOut = trimAscii(trimmed.substr(0, i));
    indexTextOut = trimAscii(trimmed.substr(i + 1, trimmed.size() - i - 2));
    return !packNameOut.empty() && !indexTextOut.empty() &&
           indexTextOut.find('[') == std::string::npos &&
           indexTextOut.find(']') == std::string::npos;
  }
  return false;
}

bool parseUnsignedTemplateIndex(std::string_view text, uint64_t &valueOut) {
  if (!isUnsignedIntegerTemplateArgText(text)) {
    return false;
  }
  uint64_t value = 0;
  if (text.size() > 2 && text[0] == '0' &&
      (text[1] == 'x' || text[1] == 'X')) {
    for (size_t i = 2; i < text.size(); ++i) {
      const char c = text[i];
      if (c == '_') {
        continue;
      }
      uint64_t digit = 0;
      if (c >= '0' && c <= '9') {
        digit = static_cast<uint64_t>(c - '0');
      } else if (c >= 'a' && c <= 'f') {
        digit = static_cast<uint64_t>(10 + c - 'a');
      } else if (c >= 'A' && c <= 'F') {
        digit = static_cast<uint64_t>(10 + c - 'A');
      } else {
        return false;
      }
      if (value > (UINT64_MAX - digit) / 16) {
        return false;
      }
      value = value * 16 + digit;
    }
    valueOut = value;
    return true;
  }
  for (char c : text) {
    if (c == '_') {
      continue;
    }
    if (c < '0' || c > '9') {
      return false;
    }
    const uint64_t digit = static_cast<uint64_t>(c - '0');
    if (value > (UINT64_MAX - digit) / 10) {
      return false;
    }
    value = value * 10 + digit;
  }
  valueOut = value;
  return true;
}

bool resolveTemplateIndexText(const std::string &indexText,
                              const SubstMap &mapping,
                              uint64_t &indexOut) {
  std::string resolved = trimAscii(indexText);
  const auto mappedIt = mapping.find(resolved);
  if (mappedIt != mapping.end()) {
    resolved = trimAscii(mappedIt->second);
  }
  return parseUnsignedTemplateIndex(resolved, indexOut);
}

const TemplatePackBinding *findTemplatePackBinding(const Definition &def,
                                                   const std::string &name) {
  for (const TemplatePackBinding &binding : def.templatePackBindings) {
    if (binding.parameterName == name) {
      return &binding;
    }
  }
  return nullptr;
}

const TemplatePackBinding *findTemplatePackBindingForCurrentDefinition(const Context &ctx,
                                                                       const std::string &name) {
  if (ctx.currentRewriteDefinition != nullptr) {
    if (const TemplatePackBinding *binding =
            findTemplatePackBinding(*ctx.currentRewriteDefinition, name)) {
      return binding;
    }
  }
  auto defIt = ctx.sourceDefs.find(ctx.currentDefinitionPath);
  if (defIt == ctx.sourceDefs.end()) {
    return nullptr;
  }
  return findTemplatePackBinding(defIt->second, name);
}

bool isUnqualifiedStructArgument(const std::string &text,
                                 const std::string &arg,
                                 const SubstMap &mapping,
                                 const std::unordered_set<std::string> &allowedParams) {
  return !text.empty() && text.front() != '/' && text.find_first_of("<,/") == std::string::npos &&
         mapping.count(arg) == 0 && allowedParams.count(arg) == 0;
}

std::string qualifyStructArgument(const std::string &text,
                                  const std::string &namespacePrefix,
                                  const Context &ctx) {
  // A struct named without its namespace is a different spelling of the same type from another namespace: the
  // template's instance is keyed by the argument text and its body resolves names in its own namespace, so the
  // argument is written with the struct's path (`Channel<Job>` in `/zed` is `Channel</zed/Job>`). A method of a
  // struct names a struct of the struct's namespace, so the enclosing namespaces are tried outward.
  // A name the root namespace resolves to the same struct (a root struct, or one an import brings in) is already
  // the same in every namespace and keeps its spelling; only a struct visible from its own namespace is written out.
  const std::string rootPath = resolveNameToPath(
      text, std::string(), scopedImportAliasesForNamespace(std::string(), ctx), ctx.sourceDefs);
  // A struct of a namespace that its module does not mark `public` is not brought in by an import: the root
  // resolves its name through the wildcard import, but the instance body (in another namespace) cannot, so
  // that struct is written with its path as well.
  const auto isHiddenFromImports = [&](const std::string &path) {
    const auto defIt = ctx.sourceDefs.find(path);
    if (defIt == ctx.sourceDefs.end() || path.find('/', 1) == std::string::npos) {
      return false;
    }
    for (const Transform &transform : defIt->second.transforms) {
      if (transform.name == "public") {
        return false;
      }
    }
    return true;
  };
  std::string scope = namespacePrefix;
  while (true) {
    const std::string path =
        resolveNameToPath(text, scope, scopedImportAliasesForNamespace(scope, ctx), ctx.sourceDefs);
    if ((path != rootPath || isHiddenFromImports(path)) && ctx.sourceDefs.count(path) > 0 &&
        ctx.templateDefs.count(path) == 0) {
      return path;
    }
    if (scope.empty()) {
      return text;
    }
    const size_t slash = scope.find_last_of('/');
    scope = slash == std::string::npos || slash == 0 ? std::string{} : scope.substr(0, slash);
  }
}

// The struct a name stands for, written with its path: the name tried in the enclosing namespaces outward, then the
// root namespace with its imports. Empty when no non-generic definition answers to the name.
std::string
structPathOfName(const std::string &name, const std::string &namespacePrefix, const Context &ctx) {
  std::string scope = namespacePrefix;
  while (true) {
    const std::string path =
        resolveNameToPath(name, scope, scopedImportAliasesForNamespace(scope, ctx), ctx.sourceDefs);
    const auto defIt = ctx.sourceDefs.find(path);
    if (defIt != ctx.sourceDefs.end() && ctx.templateDefs.count(path) == 0 &&
        isStructDefinition(defIt->second)) {
      return path;
    }
    if (scope.empty()) {
      return {};
    }
    const size_t slash = scope.find_last_of('/');
    scope = slash == std::string::npos || slash == 0 ? std::string{} : scope.substr(0, slash);
  }
}

// A `Function` type is keyed by the text of its arguments, so every struct in them is written with its path: the
// same type spelled bare (through an import) and with its path is one type, at any depth (`Reference<Request>`).
std::string writeStructPathsOut(const std::string &text,
                                const std::string &namespacePrefix,
                                const Context &ctx) {
  std::string out;
  size_t i = 0;
  while (i < text.size()) {
    const char ch = text[i];
    const bool identStart = std::isalpha(static_cast<unsigned char>(ch)) != 0 || ch == '_';
    if (!identStart) {
      // A path or a number is copied as it is: a path is already canonical.
      size_t j = i + 1;
      if (ch == '/' || std::isdigit(static_cast<unsigned char>(ch)) != 0) {
        while (j < text.size() && (std::isalnum(static_cast<unsigned char>(text[j])) != 0 ||
                                   text[j] == '_' || text[j] == '/')) {
          ++j;
        }
      }
      out.append(text, i, j - i);
      i = j;
      continue;
    }
    size_t j = i;
    while (j < text.size() &&
           (std::isalnum(static_cast<unsigned char>(text[j])) != 0 || text[j] == '_')) {
      ++j;
    }
    const std::string token = text.substr(i, j - i);
    const bool generic = j < text.size() && text[j] == '<';
    const std::string path =
        generic ? std::string() : structPathOfName(token, namespacePrefix, ctx);
    out += path.empty() ? token : path;
    i = j;
  }
  return out;
}

bool appendResolvedTemplateArg(const std::string &arg,
                               const SubstMap &mapping,
                               const std::unordered_set<std::string> &allowedParams,
                               const std::string &namespacePrefix,
                               Context &ctx,
                               std::string &error,
                               std::unordered_set<std::string> &substitutionStack,
                               std::vector<std::string> &resolvedArgs,
                               bool &allConcrete) {
  std::string packName;
  if (splitTypePackExpansionText(arg, packName)) {
    const TemplatePackBinding *packBinding =
        findTemplatePackBindingForCurrentDefinition(ctx, packName);
    if (packBinding == nullptr) {
      error = "unknown type-pack parameter for type expansion: " + packName;
      return false;
    }
    for (const std::string &packArg : packBinding->arguments) {
      if (!appendResolvedTemplateArg(packArg,
                                     mapping,
                                     allowedParams,
                                     namespacePrefix,
                                     ctx,
                                     error,
                                     substitutionStack,
                                     resolvedArgs,
                                     allConcrete)) {
        return false;
      }
    }
    return true;
  }

  ResolvedType resolved =
      resolveTypeStringImpl(arg, mapping, allowedParams, namespacePrefix, ctx, error, substitutionStack);
  if (!error.empty()) {
    return false;
  }
  if (!resolved.concrete) {
    allConcrete = false;
  } else if (isUnqualifiedStructArgument(resolved.text, arg, mapping, allowedParams)) {
    resolved.text = qualifyStructArgument(resolved.text, namespacePrefix, ctx);
  }
  resolvedArgs.push_back(resolved.text);
  return true;
}

bool resolveTemplateArgumentList(std::vector<std::string> &args,
                                 const SubstMap &mapping,
                                 const std::unordered_set<std::string> &allowedParams,
                                 const std::string &namespacePrefix,
                                 Context &ctx,
                                 std::string &error,
                                 bool &allConcreteOut) {
  std::vector<std::string> resolvedArgs;
  resolvedArgs.reserve(args.size());
  bool allConcrete = true;
  std::unordered_set<std::string> substitutionStack;
  for (const auto &arg : args) {
    if (!appendResolvedTemplateArg(arg,
                                   mapping,
                                   allowedParams,
                                   namespacePrefix,
                                   ctx,
                                   error,
                                   substitutionStack,
                                   resolvedArgs,
                                   allConcrete)) {
      return false;
    }
  }
  args = std::move(resolvedArgs);
  allConcreteOut = allConcrete;
  return true;
}

bool isRequirementSubstitutionIdentChar(char ch) {
  return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_';
}

std::string rewriteRequirementArgumentText(const std::string &text,
                                           const SubstMap &mapping) {
  std::string out;
  out.reserve(text.size());
  bool inString = false;
  char stringDelimiter = '\0';
  for (std::size_t i = 0; i < text.size();) {
    const char ch = text[i];
    if (inString) {
      out.push_back(ch);
      if (ch == '\\' && i + 1 < text.size()) {
        out.push_back(text[i + 1]);
        i += 2;
        continue;
      }
      if (ch == stringDelimiter) {
        inString = false;
        stringDelimiter = '\0';
      }
      ++i;
      continue;
    }
    if (ch == '"' || ch == '\'') {
      inString = true;
      stringDelimiter = ch;
      out.push_back(ch);
      ++i;
      continue;
    }
    if (!isRequirementSubstitutionIdentChar(ch) ||
        std::isdigit(static_cast<unsigned char>(ch))) {
      out.push_back(ch);
      ++i;
      continue;
    }
    const std::size_t start = i;
    while (i < text.size() && isRequirementSubstitutionIdentChar(text[i])) {
      ++i;
    }
    const std::string token = text.substr(start, i - start);
    auto mappedIt = mapping.find(token);
    out.append(mappedIt == mapping.end() ? token : mappedIt->second);
  }
  return out;
}

ResolvedType resolveTypeStringImpl(std::string input,
                                   const SubstMap &mapping,
                                   const std::unordered_set<std::string> &allowedParams,
                                   const std::string &namespacePrefix,
                                   Context &ctx,
                                   std::string &error,
                                   std::unordered_set<std::string> &substitutionStack) {
  ResolvedType result;
  std::string trimmed = trimAscii(input);
  if (trimmed.empty()) {
    result.text = input;
    result.concrete = true;
    return result;
  }
  std::string packIndexName;
  std::string packIndexText;
  if (splitTypePackIndexText(trimmed, packIndexName, packIndexText)) {
    const TemplatePackBinding *packBinding =
        findTemplatePackBindingForCurrentDefinition(ctx, packIndexName);
    if (packBinding == nullptr) {
      error = "unknown type-pack parameter for type index: " + packIndexName;
      result.text.clear();
      result.concrete = false;
      return result;
    }
    uint64_t packIndex = 0;
    if (!resolveTemplateIndexText(packIndexText, mapping, packIndex)) {
      error = "type-pack index must resolve to an integer template argument: " +
              packIndexText;
      result.text.clear();
      result.concrete = false;
      return result;
    }
    if (packIndex >= packBinding->arguments.size()) {
      error = "type-pack index out of range: " + packIndexName + "[" +
              packIndexText + "] has " +
              std::to_string(packBinding->arguments.size()) + " elements";
      result.text.clear();
      result.concrete = false;
      return result;
    }
    return resolveTypeStringImpl(packBinding->arguments[static_cast<size_t>(packIndex)],
                                 mapping,
                                 allowedParams,
                                 namespacePrefix,
                                 ctx,
                                 error,
                                 substitutionStack);
  }
  if (isUnsignedIntegerTemplateArgText(trimmed)) {
    result.text = trimmed;
    result.concrete = true;
    return result;
  }
  if (allowedParams.count(trimmed) > 0) {
    result.text = trimmed;
    result.concrete = false;
    return result;
  }
  auto mapIt = mapping.find(trimmed);
  if (mapIt != mapping.end()) {
    if (isUnsignedIntegerTemplateArgText(mapIt->second)) {
      error = "integer template argument cannot be used as a type: " + trimmed;
      result.text.clear();
      result.concrete = false;
      return result;
    }
    const std::string mapped = trimAscii(mapIt->second);
    if (mapped == trimmed || !substitutionStack.insert(trimmed).second) {
      result.text = trimmed;
      result.concrete = !isEnclosingTemplateParamName(trimmed, namespacePrefix, ctx);
      return result;
    }
    ResolvedType resolved =
        resolveTypeStringImpl(mapIt->second, mapping, allowedParams, namespacePrefix, ctx, error, substitutionStack);
    substitutionStack.erase(trimmed);
    return resolved;
  }
  if (isEnclosingTypePackParamName(trimmed, namespacePrefix, ctx)) {
    error = "type-pack parameter requires expansion support from TODO-4275: " +
            trimmed;
    result.text.clear();
    result.concrete = false;
    return result;
  }
  std::string base;
  std::string argText;
  if (!semantics::splitTemplateTypeName(trimmed, base, argText)) {
    if (isEnclosingTemplateParamName(trimmed, namespacePrefix, ctx)) {
      result.text = trimmed;
      result.concrete = false;
      return result;
    }
    std::string resolvedPath =
        resolveNameToPath(trimmed, namespacePrefix, scopedImportAliasesForNamespace(namespacePrefix, ctx), ctx.sourceDefs);
    if (ctx.templateDefs.count(resolvedPath) > 0) {
      error = "template arguments required for " + resolvedPath;
      result.text.clear();
      result.concrete = false;
      return result;
    }
    result.text = trimmed;
    result.concrete = true;
    return result;
  }
  if (allowedParams.count(base) > 0) {
    error = "template parameters cannot be templated: " + base;
    result.text.clear();
    result.concrete = false;
    return result;
  }
  std::vector<std::string> args;
  if (!semantics::splitTopLevelTemplateArgs(argText, args)) {
    error = "invalid template arguments for " + base;
    result.text.clear();
    result.concrete = false;
    return result;
  }
  rewriteSliceCapabilityAlias(base, args);
  std::vector<std::string> resolvedArgs;
  resolvedArgs.reserve(args.size());
  bool allConcrete = true;
  for (const auto &arg : args) {
    if (!appendResolvedTemplateArg(arg,
                                   mapping,
                                   allowedParams,
                                   namespacePrefix,
                                   ctx,
                                   error,
                                   substitutionStack,
                                   resolvedArgs,
                                   allConcrete)) {
      result.text.clear();
      result.concrete = false;
      return result;
    }
  }
  const auto explicitTemplateArgFactKey = [&](const std::string &targetPath) {
    return targetPath + "<" + semantics::joinTemplateArgs(resolvedArgs) + ">";
  };
  const auto consumeExplicitTemplateArgFact = [&](const std::string &targetPath, ResolvedType &resolvedOut) {
    const std::string factKey = explicitTemplateArgFactKey(targetPath);
    const auto factIt = ctx.explicitTemplateArgInferenceFacts.find(factKey);
    if (factIt == ctx.explicitTemplateArgInferenceFacts.end()) {
      return false;
    }
    resolvedOut.text = factIt->second.resolvedTypeText;
    resolvedOut.concrete = factIt->second.resolvedConcrete;
    ++ctx.explicitTemplateArgInferenceFactHitsForTesting;
    return true;
  };
  const auto publishExplicitTemplateArgFact = [&](const std::string &targetPath, const ResolvedType &resolvedType) {
    ctx.explicitTemplateArgInferenceFacts[explicitTemplateArgFactKey(targetPath)] =
        ExplicitTemplateArgInferenceFact{resolvedType.text, resolvedType.concrete};
  };
  const auto recordExplicitTemplateArgFact = [&](const std::string &targetPath,
                                                 const ResolvedType &resolvedType) {
    if (!ctx.collectExplicitTemplateArgFactsForTesting) {
      return;
    }
    ctx.explicitTemplateArgFactsForTesting.push_back(
        semantics::ExplicitTemplateArgResolutionFactForTesting{
            namespacePrefix,
            targetPath,
            semantics::joinTemplateArgs(resolvedArgs),
            resolvedType.text,
            resolvedType.concrete,
        });
  };
  // Resolves a generic type's base name, looking outward through the enclosing namespaces when the
  // nearest definition of that name is not a generic one (a struct body names its own struct).
  const auto resolveGenericTypeBasePath = [&](const std::string &name) {
    std::string path =
        resolveNameToPath(name, namespacePrefix, scopedImportAliasesForNamespace(namespacePrefix, ctx), ctx.sourceDefs);
    std::string scope = namespacePrefix;
    while (ctx.templateDefs.count(path) == 0 && ctx.genericTypeOverloads.count(path) == 0 && !scope.empty()) {
      const size_t slash = scope.find_last_of('/');
      scope = slash == std::string::npos || slash == 0 ? std::string{} : scope.substr(0, slash);
      const std::string outer =
          resolveNameToPath(name, scope, scopedImportAliasesForNamespace(scope, ctx), ctx.sourceDefs);
      if (ctx.templateDefs.count(outer) > 0 || ctx.genericTypeOverloads.count(outer) > 0) {
        return outer;
      }
    }
    return path;
  };
  std::string overloadBasePath = resolveGenericTypeBasePath(base);
  if (ctx.genericTypeOverloads.count(overloadBasePath) > 0) {
    if (!selectGenericTypeOverloadPath(overloadBasePath,
                                       resolvedArgs.size(),
                                       ctx,
                                       overloadBasePath,
                                       error)) {
      result.text.clear();
      result.concrete = false;
      return result;
    }
    if (!allConcrete) {
      result.text = base + "<" + semantics::joinTemplateArgs(resolvedArgs) + ">";
      result.concrete = false;
      recordExplicitTemplateArgFact(overloadBasePath, result);
      return result;
    }
    if (consumeExplicitTemplateArgFact(overloadBasePath, result)) {
      recordExplicitTemplateArgFact(overloadBasePath, result);
      return result;
    }
    std::string specializedPath;
    if (!instantiateTemplate(overloadBasePath, resolvedArgs, ctx, error, specializedPath)) {
      result.text.clear();
      result.concrete = false;
      return result;
    }
    result.text = specializedPath;
    result.concrete = true;
    publishExplicitTemplateArgFact(overloadBasePath, result);
    recordExplicitTemplateArgFact(overloadBasePath, result);
    return result;
  }
  if (isBuiltinTemplateContainer(base) || isBuiltinCollectionTemplateBase(base, resolvedArgs.size())) {
    const std::string normalizedBase = isBuiltinTemplateContainer(base)
                                           ? base
                                           : normalizeBuiltinCollectionTemplateBase(base);
    if (allConcrete && consumeExplicitTemplateArgFact(normalizedBase, result)) {
      recordExplicitTemplateArgFact(normalizedBase, result);
      return result;
    }
    result.text = normalizedBase + "<" + semantics::joinTemplateArgs(resolvedArgs) + ">";
    result.concrete = allConcrete;
    if (allConcrete) {
      publishExplicitTemplateArgFact(normalizedBase, result);
    }
    recordExplicitTemplateArgFact(normalizedBase, result);
    return result;
  }
  std::string resolvedBasePath = resolveGenericTypeBasePath(base);
  if (!selectGenericTypeOverloadPath(resolvedBasePath,
                                     resolvedArgs.size(),
                                     ctx,
                                     resolvedBasePath,
                                     error)) {
    result.text.clear();
    result.concrete = false;
    return result;
  }
  if (ctx.templateDefs.count(resolvedBasePath) == 0) {
    error = "template arguments are only supported on templated definitions: " + resolvedBasePath;
    result.text.clear();
    result.concrete = false;
    return result;
  }
  if (!allConcrete) {
    result.text = base + "<" + semantics::joinTemplateArgs(resolvedArgs) + ">";
    result.concrete = false;
    recordExplicitTemplateArgFact(resolvedBasePath, result);
    return result;
  }
  if (resolvedBasePath.rfind("/__Function", 0) == 0) {
    writeFunctionTypeArgumentPathsOut(resolvedArgs, namespacePrefix, ctx);
  }
  if (consumeExplicitTemplateArgFact(resolvedBasePath, result)) {
    recordExplicitTemplateArgFact(resolvedBasePath, result);
    return result;
  }
  std::string specializedPath;
  if (!instantiateTemplate(resolvedBasePath, resolvedArgs, ctx, error, specializedPath)) {
    result.text.clear();
    result.concrete = false;
    return result;
  }
  result.text = specializedPath;
  result.concrete = true;
  publishExplicitTemplateArgFact(resolvedBasePath, result);
  recordExplicitTemplateArgFact(resolvedBasePath, result);
  return result;
}

void writeFunctionTypeArgumentPathsOut(std::vector<std::string> &args,
                                       const std::string &namespacePrefix,
                                       const Context &ctx) {
  for (std::string &arg : args) {
    arg = writeStructPathsOut(arg, namespacePrefix, ctx);
  }
}

ResolvedType resolveTypeString(std::string input,
                               const SubstMap &mapping,
                               const std::unordered_set<std::string> &allowedParams,
                               const std::string &namespacePrefix,
                               Context &ctx,
                               std::string &error) {
  std::unordered_set<std::string> substitutionStack;
  return resolveTypeStringImpl(input, mapping, allowedParams, namespacePrefix, ctx, error, substitutionStack);
}

bool rewriteTransforms(std::vector<Transform> &transforms,
                       const SubstMap &mapping,
                       const std::unordered_set<std::string> &allowedParams,
                       const std::string &namespacePrefix,
                       Context &ctx,
                       std::string &error) {
  for (auto &transform : transforms) {
    if (transform.isPackExpansion) {
      error = "type-pack expansion is only supported in struct field declarations: " +
              transform.name;
      return false;
    }
    if (!isNonTypeTransformName(transform.name)) {
      if (transform.templateArgs.empty()) {
        ResolvedType resolvedName = resolveTypeString(transform.name, mapping, allowedParams, namespacePrefix, ctx, error);
        if (!error.empty()) {
          return false;
        }
        if (resolvedName.text != transform.name) {
          std::string base;
          std::string argText;
          if (semantics::splitTemplateTypeName(resolvedName.text, base, argText)) {
            if (!transform.templateArgs.empty()) {
              error = "template arguments cannot be combined on " + transform.name;
              return false;
            }
            std::vector<std::string> args;
            if (!semantics::splitTopLevelTemplateArgs(argText, args)) {
              error = "invalid template arguments for " + resolvedName.text;
              return false;
            }
            transform.name = base;
            transform.templateArgs = std::move(args);
          } else {
            transform.name = resolvedName.text;
          }
        }
      } else {
        rewriteSliceCapabilityAlias(transform.name, transform.templateArgs);
        bool allConcreteTemplateArgs = true;
        if (!resolveTemplateArgumentList(transform.templateArgs,
                                         mapping,
                                         allowedParams,
                                         namespacePrefix,
                                         ctx,
                                         error,
                                         allConcreteTemplateArgs)) {
          return false;
        }

        std::string resolvedPath =
            resolveNameToPath(transform.name,
                              namespacePrefix,
                              scopedImportAliasesForNamespace(namespacePrefix, ctx),
                              ctx.sourceDefs);
        // A method is written in its struct's namespace but sees the names around the struct: `Holder<i32>` in a
        // parameter of `/Meter/measure` is the generic struct `/Holder`, not `/Meter/Holder`.
        for (std::string scope = namespacePrefix;
             ctx.templateDefs.count(resolvedPath) == 0 && ctx.genericTypeOverloads.count(resolvedPath) == 0 &&
             !scope.empty();) {
          const size_t slash = scope.find_last_of('/');
          scope = slash == std::string::npos || slash == 0 ? std::string{} : scope.substr(0, slash);
          const std::string outer = resolveNameToPath(
              transform.name, scope, scopedImportAliasesForNamespace(scope, ctx), ctx.sourceDefs);
          if (ctx.templateDefs.count(outer) > 0 || ctx.genericTypeOverloads.count(outer) > 0) {
            resolvedPath = outer;
            break;
          }
        }
        if (!selectGenericTypeOverloadPath(resolvedPath,
                                           transform.templateArgs.size(),
                                           ctx,
                                           resolvedPath,
                                           error)) {
          return false;
        }
        const bool isImportedGfxBufferTemplate =
            resolvedPath == "/std/gfx/Buffer" || resolvedPath == "/std/gfx/experimental/Buffer";
        if (isImportedGfxBufferTemplate && allConcreteTemplateArgs) {
          std::string specializedPath;
          if (!instantiateTemplate(resolvedPath, transform.templateArgs, ctx, error, specializedPath)) {
            return false;
          }
          transform.name = resolvedPath;
          continue;
        }
        const bool canResolveTemplatedName =
            isBuiltinTemplateContainer(transform.name) || ctx.templateDefs.count(resolvedPath) > 0;
        // TODO-4751: a bare `Map` spelling used to be classified as the
        // builtin key/value storage type. Now that it resolves like any
        // ordinary struct name, a templated `Map` spelling with no visible
        // `Map` struct (stdlib wrapper or user struct) must stay a semantic
        // error instead of reaching IR lowering with an unspecialized
        // collection type.
        if (!canResolveTemplatedName && transform.name == "Map") {
          error = "template arguments are only supported on templated definitions: " + resolvedPath;
          return false;
        }
        if (canResolveTemplatedName) {
          std::string templatedName = transform.name + "<" + semantics::joinTemplateArgs(transform.templateArgs) + ">";
          ResolvedType resolvedName = resolveTypeString(templatedName, mapping, allowedParams, namespacePrefix, ctx, error);
          if (!error.empty()) {
            return false;
          }

          std::string base;
          std::string argText;
          if (semantics::splitTemplateTypeName(resolvedName.text, base, argText)) {
            std::vector<std::string> args;
            if (!semantics::splitTopLevelTemplateArgs(argText, args)) {
              error = "invalid template arguments for " + resolvedName.text;
              return false;
            }
            transform.name = base;
            transform.templateArgs = std::move(args);
          } else {
            transform.name = resolvedName.text;
            transform.templateArgs.clear();
          }
        }
      }
    }
    bool ignoredAllConcrete = true;
    if (!resolveTemplateArgumentList(transform.templateArgs,
                                     mapping,
                                     allowedParams,
                                     namespacePrefix,
                                     ctx,
                                     error,
                                     ignoredAllConcrete)) {
      return false;
    }
    if (transform.name == "require") {
      for (std::string &argument : transform.arguments) {
        argument = rewriteRequirementArgumentText(argument, mapping);
      }
    }
  }
  return true;
}

std::string resolveCalleePath(const Expr &expr,
                              const std::string &namespacePrefix,
                              const Context &ctx,
                              const LocalTypeMap *locals,
                              const std::vector<semantics::ParameterInfo> *params) {
  auto rewriteBuiltinCollectionImportAlias = [&](const std::string &resolvedPath) -> std::string {
    if (expr.isMethodCall) {
      return resolvedPath;
    }
    std::string builtinCollection;
    if (!semantics::getBuiltinCollectionName(expr, builtinCollection)) {
      return resolvedPath;
    }
    if (expr.name() != builtinCollection) {
      return resolvedPath;
    }
    if (std::string constructorPath =
            metadataBackedKeyValueConstructorAliasRewritePath(resolvedPath);
        !constructorPath.empty()) {
      return constructorPath;
    }
    return resolvedPath;
  };
  auto rewriteCanonicalCollectionConstructorPath = [&](const std::string &resolvedPath) -> std::string {
    if (expr.isMethodCall) {
      return resolvedPath;
    }
    if (metadataBackedKeyValueConstructorAliasRewritePath(resolvedPath) == resolvedPath &&
        (ctx.sourceDefs.count(resolvedPath) > 0 || ctx.helperOverloads.count(resolvedPath) > 0)) {
      return resolvedPath;
    }
    const StdlibSurfaceMetadata *vectorCtorMetadata =
        semantics::vectorConstructorSurfaceMetadata();
    const std::string vectorConstructorPath =
        vectorCtorMetadata == nullptr
            ? semantics::canonicalVectorCompatibilityHelperPathOrFallback("vector")
            : std::string(vectorCtorMetadata->canonicalPath);
    const std::string vectorTypePath =
        semantics::canonicalVectorCompatibilityPrefixOrFallback() + "/Vector";
    if (resolvedPath == vectorTypePath &&
        ctx.sourceDefs.count(vectorTypePath) == 0 &&
        (ctx.sourceDefs.count(vectorConstructorPath) > 0 ||
         ctx.helperOverloads.count(vectorConstructorPath) > 0)) {
      return vectorConstructorPath;
    }
    return resolvedPath;
  };
  auto finalizeResolvedPath = [&](const std::string &resolvedPath) -> std::string {
    return selectHelperOverloadPath(
        expr, rewriteCanonicalCollectionConstructorPath(resolvedPath), ctx, locals, params);
  };
  auto resolveStdlibSurfaceCompatibilityAlias = [&]() -> std::string {
    if (expr.isMethodCall || !usesStdlibScopedImportAliases(namespacePrefix, ctx)) {
      return {};
    }
    for (const StdlibSurfaceMetadata &metadata : stdlibSurfaceRegistry()) {
      if (metadata.shape == StdlibSurfaceShape::ConstructorFamily) {
        continue;
      }
      auto findVisibleSpelling = [&](std::span<const std::string_view> spellings) {
        for (const std::string_view spelling : spellings) {
          const size_t slash = spelling.find_last_of('/');
          const std::string_view spellingLeaf =
              slash == std::string_view::npos ? spelling : spelling.substr(slash + 1);
          if (spelling.empty() || spelling.front() != '/' ||
              (spellingLeaf != expr.name() &&
               resolveStdlibSurfaceMemberName(metadata, spelling) != expr.name())) {
            continue;
          }
          const std::string path(spelling);
          if (ctx.sourceDefs.count(path) > 0 ||
              ctx.helperOverloads.count(path) > 0) {
            return path;
          }
        }
        return std::string{};
      };
      if (std::string path = findVisibleSpelling(metadata.compatibilitySpellings);
          !path.empty()) {
        return path;
      }
      if (std::string path = findVisibleSpelling(metadata.loweringSpellings);
          !path.empty()) {
        return path;
      }
    }
    return {};
  };
  auto resolveRootedStdlibSurfaceCompatibilityPath =
      [&](const std::string &resolvedPath) -> std::string {
    if (!usesStdlibScopedImportAliases(namespacePrefix, ctx) ||
        ctx.sourceDefs.count(resolvedPath) > 0 ||
        ctx.helperOverloads.count(resolvedPath) > 0) {
      return {};
    }
    const StdlibSurfaceMetadata *metadata =
        findStdlibSurfaceMetadataByResolvedPath(resolvedPath);
    if (metadata == nullptr || metadata->shape == StdlibSurfaceShape::ConstructorFamily) {
      return {};
    }
    auto containsSpelling = [&](std::span<const std::string_view> spellings) {
      return std::find(spellings.begin(), spellings.end(), resolvedPath) !=
             spellings.end();
    };
    if (!containsSpelling(metadata->compatibilitySpellings) &&
        !containsSpelling(metadata->loweringSpellings)) {
      return {};
    }
    const std::string_view memberName =
        resolveStdlibSurfaceMemberName(*metadata, resolvedPath);
    if (memberName.empty()) {
      return {};
    }
    const std::string canonicalPath =
        std::string(metadata->canonicalPath) + "/" + std::string(memberName);
    if (ctx.sourceDefs.count(canonicalPath) > 0 ||
        ctx.helperOverloads.count(canonicalPath) > 0) {
      return canonicalPath;
    }
    return {};
  };
  if (expr.name().empty()) {
    return "";
  }
  auto isExplicitRemovedKeyValueCompatibilityPath = [&](std::string_view path) -> bool {
    const std::string helperName =
        metadataBackedKeyValueHelperRootAliasMethodName(path);
    return !helperName.empty() &&
           isRemovedKeyValueCompatibilityHelper(
               keyValueCompatibilityHelperBase(helperName));
  };
  // Shared collection-spelling classifier consultation
  // (docs/architecture/CompatPathResolutionConsolidation.md Step 2a). Direct-call
  // shapes only: method-call retirement/rejection (Mechanism B) is
  // validator-owned, and the classifier deliberately never canonicalizes
  // method shapes. Bare /soa/* spellings are deliberately NOT consulted
  // here: they are the same-path helper family the rewrite pipeline
  // itself synthesizes and consumes mid-monomorphization, and their
  // canonicalization is publication-stage behavior (what fact the
  // validator reports), not resolution-stage behavior (which definition
  // executes) - redirecting them here breaks the stdlib SOA template
  // machinery. The prefix pre-filter also keeps the (family-aware, hence
  // linear-scan) definition callback off the hot path for ordinary calls.
  auto classifierCanonicalCollectionPath =
      [&](const std::string &rootedPath) -> std::string {
    if (expr.isMethodCall) {
      return {};
    }
    if (!isResolutionStageCollectionSpellingPrefix(rootedPath)) {
      return {};
    }
    const CompatSpellingDecision decision = classifyCollectionHelperSpelling(
        rootedPath,
        CollectionCallShape::DirectCall,
        CollectionReceiverFamily::None,
        [&](std::string_view path) {
          const std::string key(path);
          if (ctx.sourceDefs.count(key) > 0 ||
              ctx.templateDefs.count(key) > 0 ||
              ctx.helperOverloads.count(key) > 0) {
            return true;
          }
          const std::string templatedPrefix = key + "<";
          const std::string specializedPrefix = key + "__t";
          const std::string overloadPrefix = key + "__ov";
          for (const auto &[definedPath, def] : ctx.sourceDefs) {
            (void)def;
            if (definedPath.rfind(templatedPrefix, 0) == 0 ||
                definedPath.rfind(specializedPrefix, 0) == 0 ||
                definedPath.rfind(overloadPrefix, 0) == 0) {
              return true;
            }
          }
          return false;
        });
    return decision.disposition == CompatSpellingDisposition::Canonicalize
               ? decision.canonicalPath
               : std::string{};
  };
  std::string builtinCollection;
  if (!expr.isMethodCall && semantics::getBuiltinCollectionName(expr, builtinCollection) &&
      expr.name() == builtinCollection) {
    if (const std::string *importAlias =
            lookupScopedImportAliasForNamespace(expr.name(), namespacePrefix, ctx);
        importAlias != nullptr) {
      const std::string constructorAlias =
          metadataBackedKeyValueConstructorAliasRewritePath(*importAlias);
      if (!constructorAlias.empty()) {
        return finalizeResolvedPath(constructorAlias);
      }
    }
    return finalizeResolvedPath("/" + builtinCollection);
  }
  if (!expr.name().empty() && expr.name()[0] == '/') {
    if (!usesStdlibScopedImportAliases(namespacePrefix, ctx) &&
        isExplicitRemovedKeyValueCompatibilityPath(expr.name())) {
      return finalizeResolvedPath(expr.name());
    }
    if (std::string stdlibSurfacePath = resolveRootedStdlibSurfaceCompatibilityPath(expr.name());
        !stdlibSurfacePath.empty()) {
      return finalizeResolvedPath(stdlibSurfacePath);
    }
    if (std::string classifierPath = classifierCanonicalCollectionPath(expr.name());
        !classifierPath.empty()) {
      return finalizeResolvedPath(classifierPath);
    }
    return finalizeResolvedPath(expr.name());
  }
  if (expr.name().find('/') != std::string::npos) {
    const std::string rootedPath = "/" + expr.name();
    if (!usesStdlibScopedImportAliases(namespacePrefix, ctx) &&
        isExplicitRemovedKeyValueCompatibilityPath(rootedPath)) {
      return finalizeResolvedPath(rootedPath);
    }
    if (std::string stdlibSurfacePath =
            resolveRootedStdlibSurfaceCompatibilityPath(rootedPath);
        !stdlibSurfacePath.empty()) {
      return finalizeResolvedPath(stdlibSurfacePath);
    }
    if (std::string classifierPath =
            classifierCanonicalCollectionPath(rootedPath);
        !classifierPath.empty()) {
      return finalizeResolvedPath(classifierPath);
    }
    return finalizeResolvedPath(rootedPath);
  }
  if (namespacePrefix.empty() && !ctx.currentDefinitionPath.empty()) {
    const std::string localDefinitionPath = ctx.currentDefinitionPath + "/" + expr.name();
    if (ctx.sourceDefs.count(localDefinitionPath) > 0 ||
        ctx.helperOverloads.count(localDefinitionPath) > 0) {
      return finalizeResolvedPath(localDefinitionPath);
    }
  }
  if (!namespacePrefix.empty()) {
    const size_t lastSlash = namespacePrefix.find_last_of('/');
    const std::string_view suffix = lastSlash == std::string::npos
                                        ? std::string_view(namespacePrefix)
                                        : std::string_view(namespacePrefix).substr(lastSlash + 1);
    if (suffix == expr.name() && ctx.sourceDefs.count(namespacePrefix) > 0) {
      return finalizeResolvedPath(namespacePrefix);
    }
    std::string prefix = namespacePrefix;
    while (!prefix.empty()) {
      std::string candidate = prefix + "/" + expr.name();
      if (ctx.sourceDefs.count(candidate) > 0 || ctx.helperOverloads.count(candidate) > 0) {
        return finalizeResolvedPath(candidate);
      }
      const size_t slash = prefix.find_last_of('/');
      if (slash == std::string::npos) {
        break;
      }
      prefix = prefix.substr(0, slash);
    }
    // The walk above stops before the root scope: a struct method (`/Box/call`) or namespaced definition calling a
    // root-level template (`/ident`) must still find it.
    if (const std::string rootCandidate = "/" + expr.name();
        ctx.sourceDefs.count(rootCandidate) > 0 || ctx.helperOverloads.count(rootCandidate) > 0) {
      return finalizeResolvedPath(rootCandidate);
    }
    if (const std::string *importAlias =
            lookupScopedImportAliasForNamespace(expr.name(), namespacePrefix, ctx);
        importAlias != nullptr) {
      return finalizeResolvedPath(rewriteBuiltinCollectionImportAlias(*importAlias));
    }
    if (std::string stdlibSurfaceAlias = resolveStdlibSurfaceCompatibilityAlias();
        !stdlibSurfaceAlias.empty()) {
      return finalizeResolvedPath(stdlibSurfaceAlias);
    }
    return finalizeResolvedPath(
        rewriteBuiltinCollectionImportAlias(namespacePrefix + "/" + expr.name()));
  }
  std::string root = "/" + expr.name();
  if (ctx.sourceDefs.count(root) > 0) {
    return finalizeResolvedPath(root);
  }
  if (const std::string *importAlias =
          lookupScopedImportAliasForNamespace(expr.name(), namespacePrefix, ctx);
      importAlias != nullptr) {
    return finalizeResolvedPath(rewriteBuiltinCollectionImportAlias(*importAlias));
  }
  if (std::string stdlibSurfaceAlias = resolveStdlibSurfaceCompatibilityAlias();
      !stdlibSurfaceAlias.empty()) {
    return finalizeResolvedPath(stdlibSurfaceAlias);
  }
  return finalizeResolvedPath(rewriteBuiltinCollectionImportAlias(root));
}

} // namespace primec
