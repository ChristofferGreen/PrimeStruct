#include "rewrites/SemanticsValidateCppClasses.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/support/TextFilterPipeline.h"
#include "primec/semantics/ExternDefinitions.h"

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

namespace primec::semantics {
namespace {

const Transform *findTransformNamed(const Definition &def, const std::string &name) {
  for (const Transform &transform : def.transforms) {
    if (transform.name == name) {
      return &transform;
    }
  }
  return nullptr;
}

bool isCppOpaque(const Definition &def) {
  const Transform *layout = findTransformNamed(def, "layout");
  const Transform *external = findTransformNamed(def, "extern");
  return layout != nullptr && external != nullptr && layout->arguments.size() == 1 &&
         layout->arguments.front() == "cpp_opaque";
}

// The value of `key="value"` in the arguments of `extern(...)`, or the empty string.
std::string externValue(const Transform &external, const std::string &key) {
  for (const std::string &argument : external.arguments) {
    std::string name;
    std::string value;
    if (splitExternKeyValue(argument, name, value) && name == key) {
      return value;
    }
  }
  return "";
}

bool hasBareArgument(const Transform &external, const std::string &word) {
  return std::find(external.arguments.begin(), external.arguments.end(), word) != external.arguments.end();
}

std::string typeText(const Transform &transform) {
  std::string text = transform.name;
  if (!transform.templateArgs.empty()) {
    text += "<";
    for (size_t i = 0; i < transform.templateArgs.size(); ++i) {
      text += (i == 0 ? "" : ", ") + transform.templateArgs[i];
    }
    text += ">";
  }
  return text;
}

// The text of the transforms that are not a type: a member's return type is the first transform that is none of them.
bool isMarkerTransform(const std::string &name) {
  static const std::set<std::string> markers = {"extern", "public", "private", "mut", "unsafe", "unsafe_api",
                                                 "effects", "pure", "trusted", "return", "noexcept"};
  return markers.count(name) != 0;
}

struct Parameter {
  std::string name;
  std::string type;
  // "scalar", "text" (StringView), "bytes" (ReadSlice<u8>) or "writable" (WriteSlice<u8>).
  std::string kind;
};

struct Member {
  std::string name;
  // "ctor", "method" or "static"
  std::string role;
  std::string cppName;
  bool mutating = false;
  std::string returnType;
  std::vector<std::string> effects;
  std::vector<Parameter> parameters;
};

std::string defaultValue(const std::string &type) {
  if (type == "bool") {
    return "false";
  }
  if (type == "f32") {
    return "0.0f32";
  }
  if (type == "f64") {
    return "0.0f64";
  }
  if (type == "i32" || type == "int") {
    return "0i32";
  }
  return "0" + type;
}

bool isScalarType(const std::string &type) {
  static const std::set<std::string> scalars = {"i8", "i16", "i32", "i64", "u8",  "u16", "u32",
                                                 "u64", "f32", "f64", "bool", "int"};
  return scalars.count(type) != 0;
}

bool describeMember(const Definition &def, Member &member, std::string &error) {
  const Transform *external = findTransformNamed(def, "extern");
  member.name = def.name;
  if (hasBareArgument(*external, "cpp_ctor")) {
    member.role = "ctor";
  } else if (hasBareArgument(*external, "cpp_dtor")) {
    member.role = "dtor";
    return true;
  } else if (hasBareArgument(*external, "cpp_move") || hasBareArgument(*external, "cpp_copy")) {
    error = "a layout(cpp_opaque) class is non-copyable and moves as a handle: cpp_move and cpp_copy are not "
            "supported: " + def.fullPath;
    return false;
  } else if (!externValue(*external, "cpp_method").empty()) {
    member.role = "method";
    member.cppName = externValue(*external, "cpp_method");
  } else if (!externValue(*external, "cpp_static").empty()) {
    member.role = "static";
    member.cppName = externValue(*external, "cpp_static");
  } else {
    error = "a member of a layout(cpp_opaque) class needs extern(cpp_ctor), cpp_dtor, cpp_method=\"name\" or "
            "cpp_static=\"expression\": " + def.fullPath;
    return false;
  }
  member.mutating = findTransformNamed(def, "mut") != nullptr;
  if (const Transform *effects = findTransformNamed(def, "effects")) {
    member.effects = effects->arguments;
  }
  if (const Transform *returned = findTransformNamed(def, "return")) {
    if (returned->templateArgs.size() == 1) {
      member.returnType = returned->templateArgs.front();
    }
  } else {
    for (const Transform &transform : def.transforms) {
      if (!isMarkerTransform(transform.name)) {
        member.returnType = typeText(transform);
        break;
      }
    }
  }
  if (member.returnType.empty()) {
    member.returnType = "void";
  }
  for (const Expr &parameter : def.parameters) {
    Parameter out;
    out.name = parameter.name();
    if (parameter.transforms().empty()) {
      error = "a member parameter needs a type: " + def.fullPath;
      return false;
    }
    out.type = typeText(parameter.transforms().front());
    if (out.type == "StringView") {
      out.kind = "text";
    } else if (out.type == "ReadSlice<u8>") {
      out.kind = "bytes";
    } else if (out.type == "WriteSlice<u8>") {
      out.kind = "writable";
    } else if (isScalarType(out.type)) {
      out.kind = "scalar";
    } else {
      error = "a member parameter of a layout(cpp_opaque) class is a scalar, StringView, ReadSlice<u8> or "
              "WriteSlice<u8>: " + out.type + " in " + def.fullPath;
      return false;
    }
    member.parameters.push_back(std::move(out));
  }
  return true;
}

// The C++ call expression of `member` on the class `cppType`: parameter slots are numbered the way the extern
// declaration lists its parameters (a view takes a pointer and a length).
std::string callExpression(const Member &member, const std::string &cppType) {
  size_t slot = member.role == "method" ? 1 : 0;
  std::string arguments;
  for (size_t i = 0; i < member.parameters.size(); ++i) {
    const Parameter &parameter = member.parameters[i];
    std::string argument;
    if (parameter.kind == "scalar") {
      argument = "$" + std::to_string(slot);
      slot += 1;
    } else {
      const std::string pointer = "$" + std::to_string(slot);
      const std::string length = "$" + std::to_string(slot + 1);
      slot += 2;
      if (parameter.kind == "text") {
        argument = "std::string_view(static_cast<const char *>(" + pointer + "), " + length + ")";
      } else if (parameter.kind == "bytes") {
        argument = "std::span<const unsigned char>(static_cast<const unsigned char *>(" + pointer + "), " + length + ")";
      } else {
        argument = "std::span<unsigned char>(static_cast<unsigned char *>(" + pointer + "), " + length + ")";
      }
    }
    arguments += (i == 0 ? "" : ", ") + argument;
  }
  if (member.role == "ctor") {
    return "new " + cppType + "(" + arguments + ")";
  }
  if (member.role == "static") {
    return member.cppName + "(" + arguments + ")";
  }
  return std::string("static_cast<") + (member.mutating ? "" : "const ") + cppType + " *>($0)->" + member.cppName +
         "(" + arguments + ")";
}

// The Result payload of `Result<R, CppError>` (or "" for `Result<CppError>`), and whether the type is such a Result.
bool resultPayload(const std::string &type, std::string &payload) {
  if (type.rfind("Result<", 0) != 0 || type.back() != '>') {
    return false;
  }
  const std::string inner = type.substr(7, type.size() - 8);
  const size_t comma = inner.rfind(',');
  if (comma == std::string::npos) {
    payload = "";
    return inner == "CppError";
  }
  std::string error = inner.substr(comma + 1);
  error.erase(0, error.find_first_not_of(' '));
  payload = inner.substr(0, comma);
  return error == "CppError";
}

std::string effectList(const Member &member, bool heap) {
  std::vector<std::string> effects = member.effects;
  const auto add = [&](const char *effect) {
    if (std::find(effects.begin(), effects.end(), effect) == effects.end()) {
      effects.push_back(effect);
    }
  };
  add("ffi");
  if (heap || member.role == "ctor") {
    add("heap_alloc");
  }
  std::string text;
  for (size_t i = 0; i < effects.size(); ++i) {
    text += (i == 0 ? "" : ", ") + effects[i];
  }
  return text;
}

struct ClassText {
  std::string externs;
  std::string methods;
};

bool appendMember(const Member &member,
                  const std::string &classPath,
                  const std::string &classLeaf,
                  const std::string &cppType,
                  const std::string &externArguments,
                  ClassText &out,
                  std::string &error) {
  const std::string externName = "__cpp_" + classLeaf + "_" + member.name;
  const std::string externPath = classPath.substr(0, classPath.size() - classLeaf.size()) + externName;
  std::string payload;
  const bool isResult = resultPayload(member.returnType, payload);
  if (member.returnType.rfind("Result<", 0) == 0 && !isResult) {
    error = "a C++ member returns Result<T, CppError>: " + classPath + "/" + member.name;
    return false;
  }
  const bool handleResult = isResult && member.role == "ctor";
  const std::string expression = callExpression(member, cppType);
  // The extern declaration: the C++ call expression as its symbol.
  // A symbol without a `$N` is called with the arguments, so a call without parameters drops its `()`.
  std::string symbol = expression;
  if (symbol.find('$') == std::string::npos && symbol.size() > 2 && symbol.compare(symbol.size() - 2, 2, "()") == 0) {
    symbol.erase(symbol.size() - 2);
  }
  std::string externReturn;
  std::string valueType;
  if (isResult) {
    externReturn = "i32";
    if (member.role == "ctor") {
      valueType = "RawPointer<c_void>";
      symbol = "try> " + expression;
    } else if (payload.empty() || payload == "void") {
      symbol = "try " + expression;
    } else if (isScalarType(payload)) {
      valueType = payload;
      symbol = "try> " + expression;
    } else {
      error = "a C++ member returns Result<scalar, CppError> or Result<CppError>: " + classPath + "/" + member.name;
      return false;
    }
  } else if (member.role == "ctor") {
    externReturn = classPath;
  } else if (member.returnType == "void" || isScalarType(member.returnType)) {
    externReturn = member.returnType;
  } else {
    error = "a C++ member returns a scalar, void or Result<T, CppError>: " + member.returnType + " in " + classPath +
            "/" + member.name;
    return false;
  }
  std::string externParameters;
  std::string callArguments;
  const auto addParameter = [&](const std::string &type, const std::string &name, const std::string &argument) {
    externParameters += (externParameters.empty() ? "" : ", ") + std::string("[") + type + "] " + name;
    callArguments += (callArguments.empty() ? "" : ", ") + argument;
  };
  if (member.role == "method") {
    addParameter("RawPointer<c_void>", "self", "this.raw()");
  }
  for (const Parameter &parameter : member.parameters) {
    if (parameter.kind == "scalar") {
      addParameter(parameter.type, parameter.name, parameter.name);
    } else {
      addParameter("c_ptr_len", parameter.name, parameter.kind == "text" ? parameter.name + ".bytes()" : parameter.name);
    }
  }
  if (!valueType.empty()) {
    externParameters += (externParameters.empty() ? "" : ", ") + std::string("[RawPointer<") + valueType + ">] out";
    callArguments += (callArguments.empty() ? "" : ", ") + std::string("rawFrom<") + valueType + ">(location(value))";
  }
  out.externs += "[extern(symbol=\"" + symbol + "\", " + externArguments + ") return<" + externReturn + ">]\n" +
                 externName + "(" + externParameters + ") {}\n";
  // The wrapper: a member of the class for a method, a function `/Class/name` otherwise.
  std::string wrapperParameters;
  for (const Parameter &parameter : member.parameters) {
    wrapperParameters += (wrapperParameters.empty() ? "" : ", ") + std::string("[") + parameter.type + "] " + parameter.name;
  }
  std::string callPassed = callArguments;
  std::string head =
      std::string("[") + (member.mutating && member.role == "method" ? "mut " : "") +
      (member.role == "method" ? "" : "static ") + "unsafe effects(" + effectList(member, false) +
      ") return<" +
      (member.role == "ctor" ? (isResult ? "Result<" + classPath + ", CppError>" : classPath)
                             : member.returnType) +
      ">]\n";
  // A method calls through `this`; a constructor and a static function have none.
  std::string body;
  const std::string callText = externPath + "(" + callPassed + ")";
  if (!isResult) {
    body = member.returnType == "void" && member.role != "ctor" ? "  " + callText + "\n" : "  return(" + callText + ")\n";
  } else {
    const std::string okType = handleResult ? classPath : payload;
    const std::string resultType = payload.empty() || payload == "void" ? "" : okType + ", ";
    if (!valueType.empty()) {
      body += "  [" + valueType + " mut] value{" +
              (valueType == "RawPointer<c_void>" ? std::string("RawPointer<c_void>{}") : defaultValue(valueType)) + "}\n";
    }
    body += "  [i32] status{" + callText + "}\n";
    if (resultType.empty()) {
      // `Result<CppError>` has no `error<E>` helper: the sum is built from its variant.
      body += "  if(status != 0i32) {\n    [Result<CppError>] failed{[error] CppError{[code] "
              "status}}\n    return(failed)\n  }\n";
    } else {
      body += "  if(status != 0i32) {\n    return(/std/result/error<" + resultType +
              "CppError>(CppError{[code] status}))\n  }\n";
    }
    if (handleResult) {
      body += "  return(/std/result/ok<" + resultType + "CppError>(" + classPath + "{[address] value.address}))\n";
    } else if (!valueType.empty()) {
      body += "  return(/std/result/ok<" + resultType + "CppError>(value))\n";
    } else {
      body += "  return(/std/result/ok<CppError>())\n";
    }
  }
  // A constructor and a static function are `static` helpers of the class: no `this`, called as `/ns/T/name(...)`.
  out.methods += head + member.name + "(" + wrapperParameters + ") {\n" + body + "}\n";
  return true;
}

bool rewriteClass(Program &program, size_t index, std::vector<Definition> &generated, std::string &error) {
  Definition &def = program.definitions[index];
  const Transform &external = *findTransformNamed(def, "extern");
  const std::string cppType = externValue(external, "cpp_type");
  if (cppType.empty()) {
    error = "a layout(cpp_opaque) class needs extern(cpp_type=\"ns::Type\"): " + def.fullPath;
    return false;
  }
  // abi, lib and header: the class's own, else the enclosing `[namespace extern(...)]`'s.
  std::string header = externValue(external, "header");
  std::string lib = externValue(external, "lib");
  for (const Definition &candidate : program.definitions) {
    const Transform *namespaceExtern = findTransformNamed(candidate, "extern");
    if (namespaceExtern == nullptr || findTransformNamed(candidate, "namespace") == nullptr ||
        def.fullPath.compare(0, candidate.fullPath.size() + 1, candidate.fullPath + "/") != 0) {
      continue;
    }
    if (header.empty()) {
      header = externValue(*namespaceExtern, "header");
    }
    if (lib.empty()) {
      lib = externValue(*namespaceExtern, "lib");
    }
  }
  if (header.empty()) {
    error = "a layout(cpp_opaque) class needs a header (on the class or its [namespace extern(...)]): " + def.fullPath;
    return false;
  }
  std::string externArguments = "abi=\"cpp\", header=\"" + header + "\"";
  if (!lib.empty()) {
    externArguments += ", lib=\"" + lib + "\"";
  }
  const size_t slash = def.fullPath.rfind('/');
  const std::string leaf = def.fullPath.substr(slash + 1);
  const std::string parent = def.fullPath.substr(0, slash);
  // The members, which the parser kept as definitions nested under the class path.
  ClassText text;
  const std::string prefix = def.fullPath + "/";
  std::vector<Member> members;
  for (const Definition &candidate : program.definitions) {
    if (candidate.fullPath.compare(0, prefix.size(), prefix) != 0 || candidate.fullPath.find('/', prefix.size()) != std::string::npos) {
      continue;
    }
    if (findTransformNamed(candidate, "extern") == nullptr) {
      error = "a layout(cpp_opaque) class holds extern members only: " + candidate.fullPath;
      return false;
    }
    Member member;
    if (!describeMember(candidate, member, error)) {
      return false;
    }
    if (member.role != "dtor") {
      members.push_back(std::move(member));
    }
  }
  const std::string deleteName = "__cpp_" + leaf + "_delete";
  text.externs += "[extern(symbol=\"delete static_cast<" + cppType + " *>($0)\", " + externArguments +
                  ") return<void>]\n" + deleteName + "([RawPointer<c_void>] self) {}\n";
  for (const Member &member : members) {
    if (!appendMember(member, def.fullPath, leaf, cppType, externArguments, text, error)) {
      return false;
    }
  }
  // Wrap in the namespaces of the class path.
  std::vector<std::string> segments;
  std::string current;
  for (const char c : parent) {
    if (c == '/') {
      if (!current.empty()) {
        segments.push_back(current);
      }
      current.clear();
    } else {
      current.push_back(c);
    }
  }
  if (!current.empty()) {
    segments.push_back(current);
  }
  std::string source;
  for (const std::string &segment : segments) {
    source += "namespace " + segment + " {\n";
  }
  source += text.externs + "[struct]\n" + leaf + "() {\n" + text.methods + "}\n";
  for (size_t i = 0; i < segments.size(); ++i) {
    source += "}\n";
  }
  // The text goes through the same filters as a source file (string literals get their implicit suffix).
  std::string filtered;
  std::string parseError;
  if (!TextFilterPipeline().apply(source, filtered, parseError)) {
    error = "internal error: generated C++ class does not filter: " + parseError;
    return false;
  }
  Lexer lexer(filtered);
  Parser parser(lexer.tokenize(), true);
  Program parsed;
  if (!parser.parse(parsed, parseError)) {
    error = "internal error: generated C++ class does not parse: " + parseError + "\n" + source;
    return false;
  }
  const bool isPublic = findTransformNamed(def, "public") != nullptr;
  for (Definition &part : parsed.definitions) {
    const bool ancestor = def.fullPath.size() > part.fullPath.size() &&
                          def.fullPath.compare(0, part.fullPath.size() + 1, part.fullPath + "/") == 0;
    if (part.fullPath == def.fullPath || ancestor) {
      continue;
    }
    part.sourceLine = def.sourceLine;
    part.sourceColumn = def.sourceColumn;
    if (isPublic && findTransformNamed(part, "public") == nullptr) {
      Transform visibility;
      visibility.name = "public";
      part.transforms.push_back(std::move(visibility));
    }
    generated.push_back(std::move(part));
  }
  // The class is the opaque handle that calls the delete expression.
  std::vector<Transform> kept;
  if (isPublic) {
    Transform visibility;
    visibility.name = "public";
    kept.push_back(std::move(visibility));
  }
  Transform opaque;
  opaque.name = "opaque";
  kept.push_back(std::move(opaque));
  Transform destroy;
  destroy.name = "destroy";
  destroy.arguments.push_back(parent + "/" + deleteName);
  kept.push_back(std::move(destroy));
  def.transforms = std::move(kept);
  return true;
}

} // namespace

bool rewriteCppClasses(Program &program, std::string &error) {
  bool any = false;
  for (const Definition &def : program.definitions) {
    any = any || isCppOpaque(def);
  }
  if (!any) {
    return true;
  }
  std::vector<Definition> rewritten;
  std::vector<std::string> classPrefixes;
  for (size_t i = 0; i < program.definitions.size(); ++i) {
    if (isCppOpaque(program.definitions[i])) {
      classPrefixes.push_back(program.definitions[i].fullPath + "/");
    }
  }
  for (size_t i = 0; i < program.definitions.size(); ++i) {
    Definition &def = program.definitions[i];
    const bool member = std::any_of(classPrefixes.begin(), classPrefixes.end(), [&](const std::string &prefix) {
      return def.fullPath.compare(0, prefix.size(), prefix) == 0;
    });
    if (member) {
      continue;
    }
    if (!isCppOpaque(def)) {
      rewritten.push_back(std::move(def));
      continue;
    }
    std::vector<Definition> generated;
    if (!rewriteClass(program, i, generated, error)) {
      return false;
    }
    for (Definition &part : generated) {
      rewritten.push_back(std::move(part));
    }
    rewritten.push_back(std::move(def));
  }
  program.definitions = std::move(rewritten);
  return true;
}

} // namespace primec::semantics
