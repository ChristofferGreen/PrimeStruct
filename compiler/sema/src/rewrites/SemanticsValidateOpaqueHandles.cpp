#include "rewrites/SemanticsValidateOpaqueHandles.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace primec::semantics {
namespace {

bool hasTransform(const Definition &def, const char *name) {
  return std::any_of(def.transforms.begin(), def.transforms.end(), [&](const Transform &transform) {
    return transform.name == name;
  });
}

// The text of the struct a handle stands for, wrapped in the namespaces of its path.
std::string handleSourceText(const std::string &fullPath, const std::string &destroyFunction) {
  std::vector<std::string> segments;
  std::string current;
  for (const char c : fullPath) {
    if (c == '/') {
      if (!current.empty()) {
        segments.push_back(current);
      }
      current.clear();
    } else {
      current.push_back(c);
    }
  }
  const std::string leaf = current;
  std::string text;
  for (size_t i = 0; i < segments.size(); ++i) {
    text += "namespace " + segments[i] + " {\n";
  }
  text += "[struct]\n" + leaf +
          "() {\n"
          "  [u64] address{0u64}\n"
          "  [return</std/ffi/RawPointer<c_void>> effects(none)]\n"
          "  raw() {\n"
          "    return(/std/ffi/RawPointer<c_void>{[address] this.address})\n"
          "  }\n"
          "  [unsafe return</std/text/String> effects(ffi, heap_alloc)]\n"
          "  text() {\n"
          "    return(/std/ffi/takeCStr(this.raw()))\n"
          "  }\n"
          "  [unsafe return<void> effects(ffi)]\n"
          "  Destroy() {\n"
          "    if(not_equal(this.address, 0u64)) {\n"
          "      " +
          destroyFunction +
          "(this.raw())\n"
          "    }\n"
          "  }\n"
          "}\n";
  for (size_t i = 0; i < segments.size(); ++i) {
    text += "}\n";
  }
  return text;
}

bool synthesizeHandle(Program &program, size_t index, std::vector<Definition> &generated, std::string &error) {
  Definition &def = program.definitions[index];
  const auto destroy = std::find_if(def.transforms.begin(), def.transforms.end(), [](const Transform &transform) {
    return transform.name == "destroy";
  });
  if (destroy == def.transforms.end() || destroy->arguments.size() != 1) {
    error = "opaque handle needs exactly one destroy(fn): " + def.fullPath;
    return false;
  }
  if (!def.statements.empty() || !def.parameters.empty()) {
    error = "opaque handle has no body or parameters: " + def.fullPath;
    return false;
  }
  const std::string text = handleSourceText(def.fullPath, destroy->arguments.front());
  Lexer lexer(text);
  Parser parser(lexer.tokenize(), true);
  Program parsed;
  std::string parseError;
  if (!parser.parse(parsed, parseError)) {
    error = "internal error: generated opaque handle does not parse: " + parseError;
    return false;
  }
  for (Definition &part : parsed.definitions) {
    if (part.fullPath == def.fullPath) {
      def.statements = std::move(part.statements);
    } else if (def.fullPath.size() > part.fullPath.size() &&
               def.fullPath.compare(0, part.fullPath.size() + 1, part.fullPath + "/") == 0) {
      // A namespace the generated text wrapped the struct in: the program already holds it.
      continue;
    } else {
      // The helpers stand where the handle is written and are as public as it is: a library interface lists a
      // definition by its source position and visibility.
      part.sourceLine = def.sourceLine;
      part.sourceColumn = def.sourceColumn;
      if (hasTransform(def, "public") && !hasTransform(part, "public")) {
        Transform visibility;
        visibility.name = "public";
        part.transforms.push_back(std::move(visibility));
      }
      generated.push_back(std::move(part));
    }
  }
  const bool hasHandle = hasTransform(def, "handle");
  std::vector<Transform> kept;
  for (Transform &transform : def.transforms) {
    if (transform.name != "opaque" && transform.name != "destroy" &&
        transform.name != "return") {
      kept.push_back(std::move(transform));
    }
  }
  if (!hasHandle) {
    Transform handleTransform;
    handleTransform.name = "handle";
    kept.push_back(std::move(handleTransform));
  }
  Transform structTransform;
  structTransform.name = "struct";
  kept.push_back(std::move(structTransform));
  def.transforms = std::move(kept);
  return true;
}

} // namespace

bool rewriteOpaqueHandles(Program &program, std::string &error) {
  std::vector<Definition> rewritten;
  rewritten.reserve(program.definitions.size());
  for (size_t i = 0; i < program.definitions.size(); ++i) {
    if (!hasTransform(program.definitions[i], "opaque")) {
      rewritten.push_back(std::move(program.definitions[i]));
      continue;
    }
    std::vector<Definition> generated;
    if (!synthesizeHandle(program, i, generated, error)) {
      return false;
    }
    // Nested definitions come before their parent (the AST ordering rule).
    for (Definition &part : generated) {
      rewritten.push_back(std::move(part));
    }
    rewritten.push_back(std::move(program.definitions[i]));
  }
  program.definitions = std::move(rewritten);
  return true;
}

} // namespace primec::semantics
