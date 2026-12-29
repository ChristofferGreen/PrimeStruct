#include "definitions/SemanticsShaderDefinitions.h"

#include "primec/semantics/ShaderDefinitions.h"

#include <algorithm>
#include <cstdint>

namespace primec::semantics {
namespace {

bool isStructLikeDef(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "struct" || transform.name == "enum" || transform.name == "sum") {
      return true;
    }
  }
  return false;
}

bool isFieldBindingDef(const Expr &stmt) {
  if (!stmt.isBinding) {
    return false;
  }
  for (const auto &transform : stmt.transforms()) {
    if (transform.name == "static" || transform.name == "ctor_only") {
      return false;
    }
  }
  return true;
}

std::string bindingFieldTypeName(const Expr &stmt) {
  for (const auto &transform : stmt.transforms()) {
    if (!transform.name.empty() && transform.name != "public" && transform.name != "private" &&
        transform.name != "mut" && transform.name != "copy" && transform.name != "align" &&
        transform.name != "packed") {
      if (!transform.templateArgs.empty()) {
        return {};
      }
      return transform.name;
    }
  }
  return {};
}

bool isScalar32Type(const std::string &typeName) {
  return typeName == "f32" || typeName == "i32" || typeName == "u32";
}

bool validateFlatCLayoutStruct(const Definition *def,
                               bool requireAllF32,
                               std::size_t minFields,
                               std::size_t maxFields,
                               const std::string &role,
                               std::size_t &outFieldCount,
                               std::string &error) {
  outFieldCount = 0;
  if (def == nullptr) {
    error = "shader " + role + " type must be a [struct layout(c)]";
    return false;
  }
  if (!isCLayoutStruct(*def)) {
    error = "shader " + role + " struct must be marked layout(c): " + def->fullPath;
    return false;
  }
  std::size_t fields = 0;
  for (const Expr &stmt : def->statements) {
    if (!isFieldBindingDef(stmt)) {
      continue;
    }
    const std::string fieldType = bindingFieldTypeName(stmt);
    if (requireAllF32) {
      if (fieldType != "f32") {
        error = "shader " + role + " struct field '" + stmt.name() + "' must have type f32 in " +
                def->fullPath;
        return false;
      }
    } else if (!isScalar32Type(fieldType)) {
      error = "shader " + role + " struct field '" + stmt.name() +
              "' must be a 32-bit scalar (f32, i32, or u32) in " + def->fullPath;
      return false;
    }
    ++fields;
  }
  if (fields < minFields) {
    error = "shader " + role + " struct must have at least " + std::to_string(minFields) +
            " field(s): " + def->fullPath;
    return false;
  }
  if (maxFields > 0 && fields > maxFields) {
    error = "shader " + role + " struct must have exactly " + std::to_string(maxFields) +
            " f32 field(s): " + def->fullPath;
    return false;
  }
  outFieldCount = fields;
  return true;
}

bool isTextureTypeName(const std::string &typeName) {
  return typeName == "Texture" || typeName == "/std/gfx/Texture" || typeName == "std/gfx/Texture";
}

bool hasExplicitPureEffects(const Definition &def, std::string &error) {
  bool sawPure = false;
  const Transform *effects = nullptr;
  for (const auto &transform : def.transforms) {
    if (transform.name == "pure") {
      sawPure = true;
    } else if (transform.name == "effects") {
      effects = &transform;
    }
  }
  if (effects == nullptr) {
    if (sawPure) {
      return true;
    }
    error = "shader function must explicitly declare effects(none)";
    return false;
  }
  if (!effects->arguments.empty() &&
      !(effects->arguments.size() == 1 && effects->arguments.front() == "none")) {
    error = "shader function must be pure with effects(none)";
    return false;
  }
  return true;
}

} // namespace

std::string shaderDeclarationProblem(const Definition &def,
                                     const std::vector<ParameterInfo> &params,
                                     const CStructLookup &structLookup,
                                     const std::string &entryPath) {
  const Transform *transform = shaderTransform(def);
  if (transform == nullptr) {
    return {};
  }
  std::size_t shaderCount = 0;
  for (const auto &t : def.transforms) {
    if (t.name == "shader") {
      ++shaderCount;
    }
  }
  if (shaderCount > 1) {
    return "shader transform can appear at most once on a definition";
  }
  if (isStructLikeDef(def)) {
    return "shader transform can only mark a function definition";
  }
  const ShaderStageKind stage = shaderStageKind(def);
  if (stage == ShaderStageKind::None) {
    return "shader transform requires exactly one stage argument: vertex or fragment";
  }
  if (!def.templateArgs.empty()) {
    return "shader function cannot be generic";
  }
  if (!entryPath.empty() && def.fullPath == entryPath) {
    return "entry function cannot be marked as a shader";
  }
  std::string error;
  if (!hasExplicitPureEffects(def, error)) {
    return error;
  }
  const Transform *retTransform = nullptr;
  for (const auto &t : def.transforms) {
    if (t.name == "return") {
      retTransform = &t;
    }
  }
  if (retTransform == nullptr || retTransform->templateArgs.size() != 1) {
    return "shader function requires an explicit single return<T> struct type";
  }
  const std::string &retTypeName = retTransform->templateArgs.front();
  const Definition *retDef = structLookup(retTypeName, def.namespacePrefix);

  if (stage == ShaderStageKind::Vertex) {
    if (params.size() != 2) {
      return "vertex shader must take 2 parameters: (VertexStruct, UniformStruct)";
    }
    std::size_t count = 0;
    const Definition *vertDef = structLookup(params[0].binding.typeName, def.namespacePrefix);
    if (!params[0].binding.typeTemplateArg.empty() ||
        !validateFlatCLayoutStruct(vertDef, false, 1, 0, "vertex input", count, error)) {
      return error.empty() ? "vertex shader input must be a flat [struct layout(c)]" : error;
    }
    const Definition *uniDef = structLookup(params[1].binding.typeName, def.namespacePrefix);
    if (!params[1].binding.typeTemplateArg.empty() ||
        !validateFlatCLayoutStruct(uniDef, false, 0, 0, "uniform", count, error)) {
      return error.empty() ? "vertex shader uniform must be a flat [struct layout(c)]" : error;
    }
    if (!validateFlatCLayoutStruct(retDef, true, 4, 0, "varying output", count, error)) {
      return error;
    }
    return {};
  }

  // Fragment shader
  if (params.size() != 2 && params.size() != 3) {
    return "fragment shader must take 2 or 3 parameters: (VaryingStruct, UniformStruct[, Texture])";
  }
  std::size_t count = 0;
  const Definition *varyDef = structLookup(params[0].binding.typeName, def.namespacePrefix);
  if (!params[0].binding.typeTemplateArg.empty() ||
      !validateFlatCLayoutStruct(varyDef, true, 4, 0, "varying input", count, error)) {
    return error.empty()
               ? "fragment shader varying input must be a flat [struct layout(c)] of f32 fields"
               : error;
  }
  const Definition *uniDef = structLookup(params[1].binding.typeName, def.namespacePrefix);
  if (!params[1].binding.typeTemplateArg.empty() ||
      !validateFlatCLayoutStruct(uniDef, false, 0, 0, "uniform", count, error)) {
    return error.empty() ? "fragment shader uniform must be a flat [struct layout(c)]" : error;
  }
  if (params.size() == 3) {
    if (!params[2].binding.typeTemplateArg.empty() ||
        !isTextureTypeName(params[2].binding.typeName)) {
      return "fragment shader optional 3rd parameter must be /std/gfx/Texture";
    }
  }
  if (!validateFlatCLayoutStruct(retDef, true, 4, 4, "fragment color output", count, error)) {
    return error;
  }
  return {};
}

} // namespace primec::semantics
