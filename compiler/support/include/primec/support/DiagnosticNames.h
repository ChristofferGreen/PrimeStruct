#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace primec {

// A generated definition is the instance of a template: `/pkg/Box__t4f2a9c1d` is `Box<i32>`.
// The path carries a hash of the arguments, so it cannot be read back; the instance records what it came from.
struct TemplateInstanceName {
  // The template as the definition was written (`/std/result/Result`; a sum type carries its arity, `Result__arity2`).
  std::string templatePath;
  // The resolved template arguments, as written in a type (`i32`, `/pkg/Oops`, `Box<i32>`).
  std::vector<std::string> arguments;
};

// Tells whether `path` is a generated instance and what it instantiates. Returns nothing for any other path.
using TemplateInstanceLookup =
    std::function<std::optional<TemplateInstanceName>(const std::string &path)>;

// `Result<i32, Oops>` for an instance of `/std/result/Result__arity2` with the arguments `i32` and `/pkg/Oops`: the
// leaf of the template without its arity, the arguments with their namespaces dropped and the generated names inside
// them spelled out in turn.
std::string templateInstanceDisplayName(const TemplateInstanceName &instance,
                                        const TemplateInstanceLookup &lookup);

// Rewrites each generated path in `text` (`/std/result/Result__arity2__ta77c/Error` becomes `Result<i32, Oops>/Error`)
// as the program spells it. Text without a generated path, and a generated path `lookup` does not know, stay as they
// are.
std::string userFacingDiagnosticText(const std::string &text, const TemplateInstanceLookup &lookup);

// How a type or a definition reads in a diagnostic of the semantics, which spells a type as it is written in the
// program rather than as its text. Every option is off by default.
struct TypeDisplayOptions {
  // Applied to each type text before it is read (`int` is `i32`); empty reads the text as it is.
  std::function<std::string(const std::string &typeText)> normalizeType;
  // A type whose text contains this reads `closure`, instance or not (`main__lambda0__t4f2` is `closure`, not
  // `main__lambda0<i32>`); empty leaves lambda types as they are.
  std::string closureMarker;
  // The generated box of a `Function` value (`__Function1`, also as the template of an instance) reads `Function`.
  bool spellFunctionBoxes = false;
  // The template of an instance keeps its arity suffix (`Result__arity2<i32, Oops>`) instead of dropping it.
  bool keepTemplateArity = false;
};

// `Pointer<Function<i32>>` for the text `Pointer</__Function1__t4f2>`: `typeText` read structurally. Template
// arguments are joined with `, `; a generated instance (as `lookup` knows it) reads `Leaf<arguments>` with its
// namespace dropped; a rooted type name reads as its leaf and any other name as it is.
std::string typeDisplayText(const std::string &typeText,
                            const TemplateInstanceLookup &lookup,
                            const TypeDisplayOptions &options);

// `/pkg/run<closure>` for an instance of the template `/pkg/run`: the template as the definition was written,
// namespace and arity kept, with its arguments read by `typeDisplayText`.
std::string definitionDisplayText(const TemplateInstanceName &instance,
                                  const TemplateInstanceLookup &lookup,
                                  const TypeDisplayOptions &options);

} // namespace primec
