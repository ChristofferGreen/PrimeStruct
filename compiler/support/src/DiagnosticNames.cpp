#include "primec/support/DiagnosticNames.h"

#include "primec/support/TypeText.h"

#include <cctype>
#include <string_view>

namespace primec {
namespace {

bool isPathCharacter(char ch) {
  return std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_' || ch == '/';
}

bool isHexDigit(char ch) {
  return std::isxdigit(static_cast<unsigned char>(ch)) != 0;
}

// The end of the first `__t<hex digits>` in `token` at or after `from`, or npos.
size_t findGeneratedSuffixEnd(std::string_view token, size_t from) {
  size_t marker = token.find("__t", from);
  while (marker != std::string_view::npos) {
    size_t end = marker + 3;
    while (end < token.size() && isHexDigit(token[end])) {
      ++end;
    }
    if (end > marker + 3) {
      return end;
    }
    marker = token.find("__t", marker + 3);
  }
  return std::string_view::npos;
}

// `/pkg/Oops` is `Oops` and `Box</pkg/Oops>` is `Box<Oops>`: the namespaces of a type argument are dropped.
std::string dropNamespaces(const std::string &text) {
  std::string out;
  size_t index = 0;
  while (index < text.size()) {
    if (text[index] != '/') {
      out.push_back(text[index]);
      ++index;
      continue;
    }
    size_t end = index;
    while (end < text.size() && isPathCharacter(text[end])) {
      ++end;
    }
    const size_t lastSlash = text.rfind('/', end - 1);
    out.append(text, lastSlash + 1, end - lastSlash - 1);
    index = end;
  }
  return out;
}

std::string templateLeafWithoutArity(const std::string &templatePath) {
  const size_t slash = templatePath.find_last_of('/');
  std::string leaf = slash == std::string::npos ? templatePath : templatePath.substr(slash + 1);
  const size_t arity = leaf.rfind("__arity");
  if (arity != std::string::npos && arity + 7 < leaf.size()) {
    bool digits = true;
    for (size_t i = arity + 7; i < leaf.size(); ++i) {
      digits = digits && std::isdigit(static_cast<unsigned char>(leaf[i])) != 0;
    }
    if (digits) {
      leaf.erase(arity);
    }
  }
  return leaf;
}

// One path token of the text: its generated instances are spelled out, the rest stays.
std::string rewriteToken(const std::string &token, const TemplateInstanceLookup &lookup) {
  std::string out;
  size_t cursor = 0;
  while (cursor < token.size()) {
    const size_t end = findGeneratedSuffixEnd(token, cursor);
    if (end == std::string_view::npos) {
      break;
    }
    const std::string generatedPath = token.substr(0, end);
    const std::optional<TemplateInstanceName> instance = lookup(generatedPath);
    if (!instance.has_value()) {
      // Not an instance: keep the text up to the suffix and look for the next one.
      out.append(token, cursor, end - cursor);
      cursor = end;
      continue;
    }
    out = templateInstanceDisplayName(*instance, lookup);
    cursor = end;
    // The rest of the token (a member, a variant) is relative to the instance: `/Error`, `/push`.
    break;
  }
  out.append(token, cursor, std::string::npos);
  return out;
}

} // namespace

std::string templateInstanceDisplayName(const TemplateInstanceName &instance,
                                        const TemplateInstanceLookup &lookup) {
  std::string name = templateLeafWithoutArity(instance.templatePath);
  name += "<";
  for (size_t i = 0; i < instance.arguments.size(); ++i) {
    if (i != 0) {
      name += ", ";
    }
    name += dropNamespaces(userFacingDiagnosticText(instance.arguments[i], lookup));
  }
  name += ">";
  return name;
}

std::string userFacingDiagnosticText(const std::string &text,
                                     const TemplateInstanceLookup &lookup) {
  if (!lookup || text.find("__t") == std::string::npos) {
    return text;
  }
  std::string out;
  size_t index = 0;
  while (index < text.size()) {
    if (!isPathCharacter(text[index])) {
      out.push_back(text[index]);
      ++index;
      continue;
    }
    size_t end = index;
    while (end < text.size() && isPathCharacter(text[end])) {
      ++end;
    }
    out += rewriteToken(text.substr(index, end - index), lookup);
    index = end;
  }
  return out;
}

namespace {

bool isFunctionBoxLeaf(const std::string &leaf) {
  constexpr std::string_view Prefix = "__Function";
  return leaf.size() > Prefix.size() && leaf.compare(0, Prefix.size(), Prefix) == 0 &&
         leaf.find_first_not_of("0123456789", Prefix.size()) == std::string::npos;
}

bool containsClosureMarker(const std::string &text, const TypeDisplayOptions &options) {
  return !options.closureMarker.empty() && text.find(options.closureMarker) != std::string::npos;
}

std::string spellLeaf(const std::string &leaf, const TypeDisplayOptions &options) {
  if (options.spellFunctionBoxes && isFunctionBoxLeaf(leaf)) {
    return "Function";
  }
  return containsClosureMarker(leaf, options) ? std::string("closure") : leaf;
}

std::string joinTypeArguments(const std::vector<std::string> &arguments,
                              const TemplateInstanceLookup &lookup,
                              const TypeDisplayOptions &options) {
  std::string text;
  for (size_t i = 0; i < arguments.size(); ++i) {
    text += (i == 0 ? "" : ", ") + typeDisplayText(arguments[i], lookup, options);
  }
  return text;
}

} // namespace

std::string typeDisplayText(const std::string &typeText,
                            const TemplateInstanceLookup &lookup,
                            const TypeDisplayOptions &options) {
  const std::string normalized = options.normalizeType ? options.normalizeType(typeText) : typeText;
  std::string base;
  std::string argumentText;
  if (splitTemplateTypeName(normalized, base, argumentText)) {
    std::vector<std::string> arguments;
    if (splitTopLevelTemplateArgs(argumentText, arguments)) {
      return typeDisplayText(base, lookup, options) + "<" +
             joinTypeArguments(arguments, lookup, options) + ">";
    }
    return normalized;
  }
  if (containsClosureMarker(normalized, options)) {
    return "closure";
  }
  if (lookup) {
    if (const std::optional<TemplateInstanceName> instance = lookup(normalized);
        instance.has_value()) {
      const size_t slash = instance->templatePath.find_last_of('/');
      std::string leaf = slash == std::string::npos ? instance->templatePath
                                                    : instance->templatePath.substr(slash + 1);
      if (!options.keepTemplateArity) {
        leaf = templateLeafWithoutArity(leaf);
      }
      return spellLeaf(leaf, options) + "<" +
             joinTypeArguments(instance->arguments, lookup, options) + ">";
    }
  }
  if (!normalized.empty() && normalized.front() == '/') {
    return spellLeaf(normalized.substr(normalized.find_last_of('/') + 1), options);
  }
  return spellLeaf(normalized, options);
}

std::string definitionDisplayText(const TemplateInstanceName &instance,
                                  const TemplateInstanceLookup &lookup,
                                  const TypeDisplayOptions &options) {
  return instance.templatePath + "<" + joinTypeArguments(instance.arguments, lookup, options) + ">";
}

} // namespace primec
