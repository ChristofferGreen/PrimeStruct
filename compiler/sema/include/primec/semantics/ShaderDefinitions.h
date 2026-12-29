#pragma once

#include <cstdint>
#include <string>

#include "primec/ast/Ast.h"

namespace primec {

enum class ShaderStageKind : uint8_t {
  None = 0,
  Vertex = 1,
  Fragment = 2,
};

inline const Transform *shaderTransform(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "shader") {
      return &transform;
    }
  }
  return nullptr;
}

inline bool hasShaderTransform(const Definition &def) {
  return shaderTransform(def) != nullptr;
}

// Returns Vertex or Fragment for well-formed `[shader(vertex)]` / `[shader(fragment)]`.
// Returns None if absent or malformed.
inline ShaderStageKind shaderStageKind(const Definition &def) {
  const Transform *transform = shaderTransform(def);
  if (transform == nullptr || transform->arguments.size() != 1) {
    return ShaderStageKind::None;
  }
  const std::string &arg = transform->arguments.front();
  if (arg == "vertex") {
    return ShaderStageKind::Vertex;
  }
  if (arg == "fragment") {
    return ShaderStageKind::Fragment;
  }
  return ShaderStageKind::None;
}

} // namespace primec
