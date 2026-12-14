#include "IrPrinterInternal.h"
#include "primec/support/CallNames.h"
#include "primec/support/MathNames.h"

#include <cctype>
#include <sstream>
#include <string_view>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/BitwiseOperatorNames.h"

namespace primec::ir_printer {

std::string joinTemplateArgs(const std::vector<std::string> &args) {
  std::ostringstream out;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << args[i];
  }
  return out.str();
}

std::string bindingTypeName(const Expr &expr) {
  std::string typeName;
  for (const auto &transform : expr.transforms()) {
    if (transform.name == "mut" || transform.name == "copy" || transform.name == "move" ||
        transform.name == "restrict" || transform.name == "public" || transform.name == "private" ||
        transform.name == "static" || transform.name == "ctor_only" ||
        transform.name == "align_bytes" || transform.name == "align_kbytes") {
      continue;
    }
    if (!transform.arguments.empty()) {
      continue;
    }
    if (!transform.templateArgs.empty()) {
      typeName = transform.name + "<" + joinTemplateArgs(transform.templateArgs) + ">";
    } else {
      typeName = transform.name;
    }
  }
  if (typeName == "int" || typeName == "i32") {
    return "i32";
  }
  if (typeName == "i64") {
    return "i64";
  }
  if (typeName == "u64") {
    return "u64";
  }
  if (typeName == "u8") {
    return "u8";
  }
  if (typeName == "bool") {
    return "bool";
  }
  if (typeName == "float" || typeName == "f32") {
    return "f32";
  }
  if (typeName == "f64") {
    return "f64";
  }
  if (typeName == "string") {
    return "string";
  }
  return "";
}

bool isAssignCall(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty()) {
    return false;
  }
  std::string name = expr.name();
  if (!name.empty() && name[0] == '/') {
    name.erase(0, 1);
  }
  if (name.rfind("std/gpu/", 0) == 0) {
    name.erase(0, 8);
  }
  if (name.find('/') != std::string::npos) {
    return false;
  }
  return name == "assign";
}

bool isReturnCall(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty()) {
    return false;
  }
  return isSingleSegmentName(expr.name(), call_names::Return);
}

bool isSimpleCallName(const Expr &expr, const char *nameToMatch) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty()) {
    return false;
  }
  return matchSimpleCallName(expr.name(),
                             {},
                             nameToMatch == nullptr ? std::string_view()
                                                    : std::string_view(nameToMatch),
                             SimpleCallPolicy{});
}

bool isIfCall(const Expr &expr) {
  return isSimpleCallName(expr, call_names::If.data());
}

bool getBuiltinComparisonName(const Expr &expr, std::string &out) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty()) {
    return false;
  }
  std::string name;
  if (!readSingleSegmentName(expr.name(), name)) {
    return false;
  }
  if (name == "greater_than" || name == "less_than" || name == "equal" || name == "not_equal" ||
      name == "greater_equal" || name == "less_equal" || name == "and" || name == "or" || name == "not") {
    out = name;
    return true;
  }
  return false;
}

bool getBuiltinOperatorName(const Expr &expr, std::string &out) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty()) {
    return false;
  }
  std::string name;
  if (!readSingleSegmentName(expr.name(), name)) {
    return false;
  }
  if (name == "plus" || name == "minus" || name == "multiply" || name == "divide" ||
      name == "negate" || isBitwiseOperatorName(name)) {
    out = name;
    return true;
  }
  return false;
}

bool getBuiltinClampName(const Expr &expr, std::string &out) {
  return expr.kind() == Expr::Kind::Call && !expr.name().empty() &&
         classifyMathName(expr.name(), out, {true}, MathFamily::Clamp);
}

bool getBuiltinMinMaxName(const Expr &expr, std::string &out) {
  return expr.kind() == Expr::Kind::Call && !expr.name().empty() &&
         classifyMathName(expr.name(), out, {true}, MathFamily::MinMax);
}

bool getBuiltinAbsSignName(const Expr &expr, std::string &out) {
  return expr.kind() == Expr::Kind::Call && !expr.name().empty() &&
         classifyMathName(expr.name(), out, {true}, MathFamily::AbsSign);
}

bool getBuiltinSaturateName(const Expr &expr, std::string &out) {
  return expr.kind() == Expr::Kind::Call && !expr.name().empty() &&
         classifyMathName(expr.name(), out, {true}, MathFamily::Saturate);
}

bool getBuiltinConvertName(const Expr &expr, std::string &out) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty()) {
    return false;
  }
  std::string name;
  if (!readSingleSegmentName(expr.name(), name)) {
    return false;
  }
  if (name == "convert") {
    out = name;
    return true;
  }
  return false;
}

ReturnKind getReturnKind(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "struct" || transform.name == "pod" || transform.name == "handle" ||
        transform.name == "gpu_lane" || transform.name == "no_padding" ||
        transform.name == "platform_independent_padding") {
      return ReturnKind::Void;
    }
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string &typeName = transform.templateArgs.front();
    if (typeName == "void" || typeName == "never") {
      return ReturnKind::Void;
    }
    if (typeName == "int") {
      return ReturnKind::Int;
    }
    if (typeName == "i64") {
      return ReturnKind::Int64;
    }
    if (typeName == "u64") {
      return ReturnKind::UInt64;
    }
    if (typeName == "u8") {
      return ReturnKind::UInt8;
    }
    if (typeName == "bool") {
      return ReturnKind::Bool;
    }
    if (typeName == "i32") {
      return ReturnKind::Int;
    }
    if (typeName == "float" || typeName == "f32") {
      return ReturnKind::Float32;
    }
    if (typeName == "f64") {
      return ReturnKind::Float64;
    }
    std::string base;
    std::string arg;
    if (splitTemplateTypeName(typeName, base, arg) && base == "array") {
      std::vector<std::string> args;
      if (splitTopLevelTemplateArgs(arg, args) && args.size() == 1) {
        return ReturnKind::Array;
      }
    }
  }
  return ReturnKind::Unknown;
}

const char *returnTypeName(ReturnKind kind) {
  if (kind == ReturnKind::Void) {
    return "void";
  }
  if (kind == ReturnKind::Int64) {
    return "i64";
  }
  if (kind == ReturnKind::UInt64) {
    return "u64";
  }
  if (kind == ReturnKind::UInt8) {
    return "u8";
  }
  if (kind == ReturnKind::Float32) {
    return "f32";
  }
  if (kind == ReturnKind::Float64) {
    return "f64";
  }
  if (kind == ReturnKind::Bool) {
    return "bool";
  }
  if (kind == ReturnKind::String) {
    return "string";
  }
  if (kind == ReturnKind::Array) {
    return "array";
  }
  return "i32";
}

std::string experimentalCollectionTypePath(std::string_view collectionName,
                                           std::string_view typeName,
                                           bool leadingSlash = false) {
  const std::string folder = collection_paths::typeIdentityFolder(collectionName);
  return leadingSlash ? collection_paths::memberPath(folder, typeName)
                      : collection_paths::memberPathBare(folder, typeName);
}

bool isExperimentalCollectionTypeBase(const std::string &base,
                                      std::string_view collectionName,
                                      std::string_view typeName) {
  const std::string bare = experimentalCollectionTypePath(collectionName, typeName);
  const std::string rooted = experimentalCollectionTypePath(collectionName, typeName, true);
  return base == typeName || base == bare || base == rooted ||
         base.rfind(bare + "__", 0) == 0 ||
         base.rfind(rooted + "__", 0) == 0;
}

std::string legacySoaCollectionNameForIrText() {
  return std::string("soa") + "_" + "vector";
}

ReturnKind returnKindForTypeName(const std::string &name) {
  switch (scalarTypeKindForName(name)) {
  case ScalarTypeKind::Int32:
    return ReturnKind::Int;
  case ScalarTypeKind::Int64:
    return ReturnKind::Int64;
  case ScalarTypeKind::UInt64:
    return ReturnKind::UInt64;
  case ScalarTypeKind::UInt8:
    return ReturnKind::UInt8;
  case ScalarTypeKind::Bool:
    return ReturnKind::Bool;
  case ScalarTypeKind::String:
    return ReturnKind::String;
  case ScalarTypeKind::Float32:
    return ReturnKind::Float32;
  case ScalarTypeKind::Float64:
    return ReturnKind::Float64;
  case ScalarTypeKind::Int8:
  case ScalarTypeKind::Int16:
  case ScalarTypeKind::UInt16:
  case ScalarTypeKind::UInt32: // the printer has no kind for them yet
  case ScalarTypeKind::None:
    break;
  case ScalarTypeKind::Void:
    return ReturnKind::Void;
  }
  if (name == "never") {
    return ReturnKind::Void;
  }
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(name, base, arg)) {
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(arg, args)) {
      return ReturnKind::Unknown;
    }
    const bool isCollectionLike =
        ((base == "array" || base == "vector" ||
          base == legacySoaCollectionNameForIrText() || base == "Buffer" ||
          isExperimentalCollectionTypeBase(base, "vector", "Vector")) &&
         args.size() == 1) ||
        ((base == "map" ||
          (base != "Map" &&
           isExperimentalCollectionTypeBase(base, "map", "Map"))) &&
         args.size() == 2);
    if (isCollectionLike) {
      return ReturnKind::Array;
    }
  }
  return ReturnKind::Unknown;
}

} // namespace primec::ir_printer
