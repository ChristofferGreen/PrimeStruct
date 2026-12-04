#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace primec {

// Builtin generic types that need template arguments (`Task<T>`, `File<Mode>`, `Buffer<T>`, `Pointer<T>`,
// `Reference<T>`). A program may define its own struct of one of these names: the bare spelling then names that struct and the templated spelling stays the
// builtin (docs/spec/type-system.md, "User Types Named Like Builtin Types"). Every site that matches one of these
// names by spelling alone goes through the helpers below, so a further name is added here and nowhere else.
inline constexpr std::array<std::string_view, 5> BuiltinGenericTypeNames = {
    "Task", "File", "Buffer", "Pointer", "Reference"};

inline bool isBuiltinGenericTypeName(std::string_view name) {
  for (const std::string_view candidate : BuiltinGenericTypeNames) {
    if (candidate == name) {
      return true;
    }
  }
  return false;
}

// True when a spelling written with `templateArgCount` template arguments can name the builtin generic type `name`
// given whether the program defines a visible struct of that name: only the templated spelling is the builtin when
// such a struct exists.
inline bool spellingNamesBuiltinGenericType(std::string_view name,
                                            std::size_t templateArgCount,
                                            bool userStructVisible) {
  return isBuiltinGenericTypeName(name) && (templateArgCount > 0 || !userStructVisible);
}

// True when a call written with `templateArgCount` template arguments and resolved to the root path `resolvedPath`
// is the construction of the builtin file handle `File<Mode>(path)`, even though the path names a program's own
// non-generic `File` struct. The struct takes no template arguments, so only the bare `File{...}` constructs it.
inline bool isBuiltinFileHandleCall(std::size_t templateArgCount, std::string_view resolvedPath) {
  return templateArgCount > 0 && resolvedPath == "/File";
}

} // namespace primec
