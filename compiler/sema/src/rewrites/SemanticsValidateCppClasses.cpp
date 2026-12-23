#include "rewrites/SemanticsValidateCppClasses.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/support/TextFilterPipeline.h"
#include "primec/semantics/ExternDefinitions.h"

#include <algorithm>
#include <map>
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

bool isCppValue(const Definition &def) {
  const Transform *layout = findTransformNamed(def, "layout");
  const Transform *external = findTransformNamed(def, "extern");
  return layout != nullptr && external != nullptr && layout->arguments.size() == 1 &&
         layout->arguments.front() == "cpp";
}

bool isCppClass(const Definition &def) {
  return isCppOpaque(def) || isCppValue(def);
}

bool isPowerOfTwo(uint32_t value) {
  return value > 0 && (value & (value - 1)) == 0;
}

bool parsePositiveUint(const std::string &text, uint32_t &out) {
  if (text.empty()) {
    return false;
  }
  uint64_t value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    value = value * 10u + static_cast<uint64_t>(c - '0');
    if (value > 65536u) {
      return false;
    }
  }
  if (value == 0) {
    return false;
  }
  out = static_cast<uint32_t>(value);
  return true;
}

struct CppValueLayout {
  bool inlineStorage = false;
  uint32_t sizeBytes = 0;
  uint32_t alignBytes = 0;
};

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

// Parses `key="16"` or `key=16` (including integer suffix like `16i32`) as a positive integer.
bool externUintValue(const Transform &external, const std::string &key, uint32_t &out) {
  const std::string quoted = externValue(external, key);
  if (!quoted.empty()) {
    return parsePositiveUint(quoted, out);
  }
  const std::string prefix = "assign(" + key + ", ";
  for (const std::string &argument : external.arguments) {
    if (argument.size() <= prefix.size() + 1 || argument.compare(0, prefix.size(), prefix) != 0 ||
        argument.back() != ')') {
      continue;
    }
    std::string rest = argument.substr(prefix.size(), argument.size() - prefix.size() - 1);
    for (const char *suffix : {"i32", "u32", "i64", "u64"}) {
      const size_t n = std::char_traits<char>::length(suffix);
      if (rest.size() > n && rest.compare(rest.size() - n, n, suffix) == 0) {
        rest.erase(rest.size() - n);
        break;
      }
    }
    return parsePositiveUint(rest, out);
  }
  return false;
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
  // "scalar", "text" (StringView), "bytes" (ReadSlice<u8>), "writable" (WriteSlice<u8>), "slice" (a ReadSlice or
  // WriteSlice of another scalar), "maybe" (Maybe<scalar>) or "vector" (the handle of the std::vector a slice was
  // copied into, which only the generated inner wrapper sees).
  std::string kind;
  // The scalar of a "slice" or "maybe" parameter.
  std::string element;
  bool readOnly = true;
};

struct Member {
  std::string name;
  // "ctor", "method", "static", "copy", "move" (the last two make a new handle from this one) or "function" (a free
  // function with no class).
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

// The C++ spelling of a scalar.
std::string cppScalar(const std::string &type) {
  static const std::map<std::string, std::string> names = {{"i8", "int8_t"},
                                                           {"i16", "int16_t"},
                                                           {"i32", "int32_t"},
                                                           {"int", "int32_t"},
                                                           {"i64", "int64_t"},
                                                           {"u8", "uint8_t"},
                                                           {"u16", "uint16_t"},
                                                           {"u32", "uint32_t"},
                                                           {"u64", "uint64_t"},
                                                           {"f32", "float"},
                                                           {"f64", "double"},
                                                           {"bool", "bool"}};
  const auto found = names.find(type);
  return found == names.end() ? type : found->second;
}

// The `T` of `Name<T>`, or "" when `type` is not that template.
std::string templateArgument(const std::string &type, const std::string &name) {
  if (type.size() <= name.size() + 2 || type.compare(0, name.size() + 1, name + "<") != 0 ||
      type.back() != '>') {
    return "";
  }
  return type.substr(name.size() + 1, type.size() - name.size() - 2);
}

// Whether the role passes `this` as the first C++ argument.
bool usesThis(const std::string &role) {
  return role == "method" || role == "copy" || role == "move";
}

// Whether the role makes a new handle.
bool producesHandle(const std::string &role) {
  return role == "ctor" || role == "copy" || role == "move";
}

bool describeMember(const Definition &def, Member &member, std::string &error) {
  const Transform *external = findTransformNamed(def, "extern");
  member.name = def.name;
  if (hasBareArgument(*external, "cpp_ctor")) {
    member.role = "ctor";
  } else if (hasBareArgument(*external, "cpp_dtor")) {
    member.role = "dtor";
    return true;
  } else if (hasBareArgument(*external, "cpp_copy")) {
    member.role = "copy";
  } else if (hasBareArgument(*external, "cpp_move")) {
    member.role = "move";
  } else if (!externValue(*external, "cpp_function").empty()) {
    member.role = "function";
    member.cppName = externValue(*external, "cpp_function");
  } else if (!externValue(*external, "cpp_method").empty()) {
    member.role = "method";
    member.cppName = externValue(*external, "cpp_method");
  } else if (!externValue(*external, "cpp_static").empty()) {
    member.role = "static";
    member.cppName = externValue(*external, "cpp_static");
  } else {
    error = "a member of a layout(cpp_opaque) class needs extern(cpp_ctor), cpp_dtor, cpp_copy, "
            "cpp_move, "
            "cpp_method=\"name\" or cpp_static=\"expression\": " +
            def.fullPath;
    return false;
  }
  member.mutating = findTransformNamed(def, "mut") != nullptr || member.role == "move";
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
    } else if (const std::string element = templateArgument(out.type, "ReadSlice");
               isScalarType(element) && element != "bool") {
      out.kind = "slice";
      out.element = element;
    } else if (const std::string writable = templateArgument(out.type, "WriteSlice");
               isScalarType(writable) && writable != "bool") {
      out.kind = "slice";
      out.element = writable;
      out.readOnly = false;
    } else if (const std::string maybe = templateArgument(out.type, "Maybe"); isScalarType(maybe)) {
      out.kind = "maybe";
      out.element = maybe;
    } else {
      error = "a C++ member parameter is a scalar, StringView, Maybe<scalar>, or a ReadSlice or "
              "WriteSlice of a "
              "scalar: " +
              out.type + " in " + def.fullPath;
      return false;
    }
    member.parameters.push_back(std::move(out));
  }
  return true;
}

std::string cppLayoutStaticAssert(const std::string & /*cppType*/, const CppValueLayout &layout) {
  return "static_assert(sizeof(PsCppT) == " + std::to_string(layout.sizeBytes) +
         " && alignof(PsCppT) == " + std::to_string(layout.alignBytes) + "); ";
}

// The C++ call expression of `member` on the class `cppType`: parameter slots are numbered the way the extern
// declaration lists its parameters (a view takes a pointer and a length).
std::string
callExpression(const Member &member, const std::string &cppType, const CppValueLayout &layout) {
  const bool inlineCtor = layout.inlineStorage && producesHandle(member.role);
  size_t slot = (inlineCtor ? 1 : 0) + (usesThis(member.role) ? 1 : 0);
  std::string arguments;
  for (size_t i = 0; i < member.parameters.size(); ++i) {
    const Parameter &parameter = member.parameters[i];
    std::string argument;
    if (parameter.kind == "scalar") {
      argument = "$" + std::to_string(slot);
      slot += 1;
    } else if (parameter.kind == "vector") {
      const std::string element = cppScalar(parameter.element);
      const std::string constant = parameter.readOnly ? "const " : "";
      argument = "std::span<" + constant + element + ">(*static_cast<std::vector<" + element +
                 "> *>($" + std::to_string(slot) + "))";
      slot += 1;
    } else if (parameter.kind == "maybe") {
      const std::string type = "std::optional<" + cppScalar(parameter.element) + ">";
      argument = "($" + std::to_string(slot) + " ? " + type + "($" + std::to_string(slot + 1) +
                 ") : " + type + "())";
      slot += 2;
    } else {
      const std::string pointer = "$" + std::to_string(slot);
      const std::string length = "$" + std::to_string(slot + 1);
      slot += 2;
      if (parameter.kind == "text") {
        argument = "std::string_view(static_cast<const char *>(" + pointer + "), " + length + ")";
      } else if (parameter.kind == "bytes") {
        argument = "std::span<const unsigned char>(static_cast<const unsigned char *>(" + pointer + "), " + length + ")";
      } else if (parameter.kind == "writable") {
        argument = "std::span<unsigned char>(static_cast<unsigned char *>(" + pointer + "), " + length + ")";
      } else {
        const std::string element = cppScalar(parameter.element);
        const std::string constant = parameter.readOnly ? "const " : "";
        argument = "std::span<" + constant + element + ">(static_cast<" + constant + element +
                   " *>(" + pointer + "), " + length + ")";
      }
    }
    arguments += (i == 0 ? "" : ", ") + argument;
  }
  if (inlineCtor) {
    const std::string assertText = cppLayoutStaticAssert(cppType, layout);
    const std::string header = "[&](void *ps_p) -> void * { using PsCppT = " + cppType + "; " +
                               assertText + "return ::new (ps_p) PsCppT(";
    if (member.role == "ctor") {
      return header + arguments + "); }($0)";
    }
    if (member.role == "copy") {
      return header + "*static_cast<const PsCppT *>($1)); }($0)";
    }
    return header + "std::move(*static_cast<PsCppT *>($1))); }($0)";
  }
  if (member.role == "ctor") {
    return "new " + cppType + "(" + arguments + ")";
  }
  if (member.role == "copy") {
    return "new " + cppType + "(*static_cast<const " + cppType + " *>($0))";
  }
  if (member.role == "move") {
    return "new " + cppType + "(std::move(*static_cast<" + cppType + " *>($0)))";
  }
  if (member.role == "static" || member.role == "function") {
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

std::string effectList(const Member &member, bool heap, bool inlineStorage = false) {
  std::vector<std::string> effects = member.effects;
  const auto add = [&](const char *effect) {
    if (std::find(effects.begin(), effects.end(), effect) == effects.end()) {
      effects.push_back(effect);
    }
  };
  add("ffi");
  if (heap || (!inlineStorage && member.role == "ctor")) {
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
  // The element types of the std::vector helpers the slice wrappers call (see appendSliceMember).
  std::set<std::string> vectorElements;
  // A member returns a view of the object's memory: the handle's destroy releases the regions those views name.
  bool hasView = false;
};

std::string vectorHelperName(const std::string &ownerNamespace,
                             const std::string &element,
                             const char *action) {
  return ownerNamespace + "/__cpp_vec_" + element + "_" + action;
}

// The extern declarations that make, fill, read and free the `std::vector<element>` a slice is copied into.
std::string vectorHelpers(const std::string &element, const std::string &externArguments) {
  const std::string vector = "std::vector<" + cppScalar(element) + ">";
  const auto declaration = [&](const std::string &symbol,
                               const std::string &returnType,
                               const std::string &name,
                               const std::string &parameters) {
    return "[extern(symbol=\"" + symbol + "\", " + externArguments + ") return<" + returnType +
           ">]\n__cpp_vec_" + element + "_" + name + "(" + parameters + ") {}\n";
  };
  const std::string item = "(*static_cast<" + vector + " *>($0))[static_cast<std::size_t>($1)]";
  return declaration("new " + vector + "(static_cast<std::size_t>($0))",
                     "RawPointer<c_void>",
                     "new",
                     "[u64] count") +
         declaration(item + " = $2",
                     "void",
                     "set",
                     "[RawPointer<c_void>] self, [u64] index, [" + element + "] value") +
         declaration(item, element, "get", "[RawPointer<c_void>] self, [u64] index") +
         declaration("delete static_cast<" + vector + " *>($0)",
                     "void",
                     "delete",
                     "[RawPointer<c_void>] self");
}

bool appendMember(const Member &member,
                  const std::string &classPath,
                  const std::string &classLeaf,
                  const std::string &cppType,
                  const std::string &externArguments,
                  const CppValueLayout &layout,
                  ClassText &out,
                  std::string &error);

// A member with a ReadSlice or WriteSlice of a scalar other than u8: the elements of a VM slice are not packed the way
// C++ lays out a span, so the wrapper copies them into a std::vector, calls an inner wrapper (an ordinary member that
// takes the vector's handle) and copies a WriteSlice back. The inner wrapper is `__<name>_raw`.
bool appendSliceMember(const Member &member,
                       const std::string &classPath,
                       const std::string &classLeaf,
                       const std::string &cppType,
                       const std::string &externArguments,
                       const CppValueLayout &layout,
                       ClassText &out,
                       std::string &error) {
  const bool freeFunction = member.role == "function";
  const std::string owner =
      freeFunction ? classPath : classPath.substr(0, classPath.size() - classLeaf.size() - 1);
  Member inner = member;
  inner.name = "__" + member.name + "_raw";
  std::string prelude;
  std::string postlude;
  std::string passed;
  std::string parameters;
  for (size_t i = 0; i < member.parameters.size(); ++i) {
    const Parameter &parameter = member.parameters[i];
    // A WriteSlice is written back, so the wrapper takes it as mutable.
    parameters += (i == 0 ? "" : ", ") + std::string("[") + parameter.type +
                  (parameter.kind == "slice" && !parameter.readOnly ? " mut" : "") + "] " +
                  parameter.name;
    std::string argument = parameter.name;
    if (parameter.kind == "slice") {
      const std::string buffer = parameter.name + "_buffer";
      const std::string index = parameter.name + "_at";
      out.vectorElements.insert(parameter.element);
      prelude += "  [RawPointer<c_void>] " + buffer + "{" +
                 vectorHelperName(owner, parameter.element, "new") + "(convert<u64>(" +
                 parameter.name + ".count()))}\n  [i32 mut] " + index + "{0i32}\n  while(" + index +
                 " < " + parameter.name + ".count()) {\n    " +
                 vectorHelperName(owner, parameter.element, "set") + "(" + buffer +
                 ", convert<u64>(" + index + "), " + parameter.name + ".at(" + index +
                 "))\n    assign(" + index + ", " + index + " + 1i32)\n  }\n";
      if (!parameter.readOnly) {
        postlude += "  assign(" + index + ", 0i32)\n  while(" + index + " < " + parameter.name +
                    ".count()) {\n    " + parameter.name + ".set(" + index + ", " +
                    vectorHelperName(owner, parameter.element, "get") + "(" + buffer +
                    ", convert<u64>(" + index + ")))\n    assign(" + index + ", " + index +
                    " + 1i32)\n  }\n";
      }
      postlude +=
          "  " + vectorHelperName(owner, parameter.element, "delete") + "(" + buffer + ")\n";
      argument = buffer;
      inner.parameters[i].type = "RawPointer<c_void>";
      inner.parameters[i].kind = "vector";
    }
    passed += (i == 0 ? "" : ", ") + argument;
  }
  if (!appendMember(inner, classPath, classLeaf, cppType, externArguments, layout, out, error)) {
    return false;
  }
  const bool isResult = member.returnType.rfind("Result<", 0) == 0;
  const std::string returnType =
      producesHandle(member.role) ? (isResult ? "Result<" + classPath + ", CppError>" : classPath)
                                  : member.returnType;
  std::string payload;
  const bool textResult =
      member.returnType == "String" ||
      (isResult && resultPayload(member.returnType, payload) && payload == "String");
  std::string callee;
  if (usesThis(member.role)) {
    callee = "this." + inner.name;
  } else {
    callee = (freeFunction ? owner : classPath) + "/" + inner.name;
  }
  const std::string head =
      std::string("[") + (member.mutating && usesThis(member.role) ? "mut " : "") +
      (member.role == "ctor" || member.role == "static" ? "static " : "") + "unsafe effects(" +
      effectList(member, textResult, layout.inlineStorage) + ") return<" + returnType + ">]\n";
  std::string body = prelude;
  const std::string call = callee + "(" + passed + ")";
  if (returnType == "void") {
    body += "  " + call + "\n" + postlude;
  } else {
    body += "  [" + returnType + "] result{" + call + "}\n" + postlude + "  return(result)\n";
  }
  out.methods += head + member.name + "(" + parameters + ") {\n" + body + "}\n";
  return true;
}

bool appendMember(const Member &member,
                  const std::string &classPath,
                  const std::string &classLeaf,
                  const std::string &cppType,
                  const std::string &externArguments,
                  const CppValueLayout &layout,
                  ClassText &out,
                  std::string &error) {
  if (std::any_of(member.parameters.begin(),
                  member.parameters.end(),
                  [](const Parameter &parameter) { return parameter.kind == "slice"; })) {
    return appendSliceMember(
        member, classPath, classLeaf, cppType, externArguments, layout, out, error);
  }
  // A free function has no class: `classPath` is then the namespace it sits in.
  const bool freeFunction = member.role == "function";
  const std::string externName =
      freeFunction ? "__cpp_fn_" + member.name : "__cpp_" + classLeaf + "_" + member.name;
  const std::string externPath =
      freeFunction ? classPath + "/" + externName
                   : classPath.substr(0, classPath.size() - classLeaf.size()) + externName;
  std::string payload;
  const bool isResult = resultPayload(member.returnType, payload);
  if (member.returnType.rfind("Result<", 0) == 0 && !isResult) {
    error = "a C++ member returns Result<T, CppError>: " + classPath + "/" + member.name;
    return false;
  }
  const bool handleResult = isResult && producesHandle(member.role);
  const std::string maybeElement = templateArgument(member.returnType, "Maybe");
  const bool textResult = member.returnType == "String";
  // A StringView or ReadSlice<u8> result is a view of the object's own memory (a read-only foreign byte region held for
  // the handle), so only a method, which has a handle to borrow from, may return one.
  const bool stringViewResult = member.returnType == "StringView";
  const bool viewResult = stringViewResult || member.returnType == "ReadSlice<u8>";
  if (viewResult && member.role != "method") {
    error = "a C++ member that returns a view of C++ memory is a method of the class that owns it: " +
            member.returnType + " in " + classPath + "/" + member.name;
    return false;
  }
  const std::string expression = callExpression(member, cppType, layout);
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
    if (producesHandle(member.role)) {
      valueType = "RawPointer<c_void>";
      symbol = "try> " + expression;
    } else if (payload.empty() || payload == "void") {
      symbol = "try " + expression;
    } else if (isScalarType(payload)) {
      valueType = payload;
      symbol = "try> " + expression;
    } else if (payload == "String") {
      // The text is copied into a buffer of the thread; takeCStr makes the String of it.
      valueType = "RawPointer<c_void>";
      symbol = "try text> " + expression;
    } else {
      error = "a C++ member returns Result<scalar, CppError>, Result<String, CppError> or "
              "Result<CppError>: " +
              classPath + "/" + member.name;
      return false;
    }
  } else if (producesHandle(member.role)) {
    externReturn = classPath;
  } else if (member.returnType == "void" || isScalarType(member.returnType)) {
    externReturn = member.returnType;
  } else if (textResult) {
    externReturn = "RawPointer<c_void>";
    symbol = "text> " + expression;
  } else if (viewResult) {
    // The call returns the address of the first element and stores the count through the last parameter.
    externReturn = "RawPointer<c_void>";
    valueType = "u64";
    symbol = "view> " + expression;
    out.hasView = true;
  } else if (isScalarType(maybeElement)) {
    externReturn = "i32";
    valueType = maybeElement;
    symbol = "opt> " + expression;
  } else {
    error = "a C++ member returns a scalar, void, String (a copy of the text), StringView or ReadSlice<u8> "
            "(a view of the object's memory), Maybe<scalar> or Result<T, CppError>: " +
            member.returnType + " in " + classPath + "/" + member.name;
    return false;
  }
  std::string externParameters;
  std::string callArguments;
  const auto addParameter = [&](const std::string &type, const std::string &name, const std::string &argument) {
    externParameters += (externParameters.empty() ? "" : ", ") + std::string("[") + type + "] " + name;
    callArguments += (callArguments.empty() ? "" : ", ") + argument;
  };
  if (usesThis(member.role)) {
    addParameter("RawPointer<c_void>", "self", "this.raw()");
  }
  for (const Parameter &parameter : member.parameters) {
    if (parameter.kind == "scalar" || parameter.kind == "vector") {
      addParameter(parameter.type, parameter.name, parameter.name);
    } else if (parameter.kind == "maybe") {
      addParameter("bool", parameter.name + "_has", parameter.name + ".isSome()");
      addParameter(parameter.element,
                   parameter.name + "_value",
                   parameter.name + ".unwrapOr(" + defaultValue(parameter.element) + ")");
    } else {
      addParameter("c_ptr_len", parameter.name, parameter.kind == "text" ? parameter.name + ".bytes()" : parameter.name);
    }
  }
  if (!valueType.empty()) {
    externParameters += (externParameters.empty() ? "" : ", ") + std::string("[RawPointer<") + valueType + ">] out";
    callArguments += (callArguments.empty() ? "" : ", ") + std::string("rawFrom<") + valueType + ">(location(value))";
  }
  std::string extraExternArgs;
  if (layout.inlineStorage && producesHandle(member.role)) {
    extraExternArgs = ", cpp_inline_size=\"" + std::to_string(layout.sizeBytes) +
                      "\", cpp_inline_align=\"" + std::to_string(layout.alignBytes) + "\"";
  }
  out.externs += "[extern(symbol=\"" + symbol + "\", " + externArguments + extraExternArgs +
                 ") return<" + externReturn + ">]\n" + externName + "(" + externParameters +
                 ") {}\n";
  // The wrapper: a member of the class for a method, a function `/Class/name` otherwise.
  std::string wrapperParameters;
  for (const Parameter &parameter : member.parameters) {
    wrapperParameters += (wrapperParameters.empty() ? "" : ", ") + std::string("[") + parameter.type + "] " + parameter.name;
  }
  std::string callPassed = callArguments;
  std::string head =
      std::string("[") + (member.mutating && usesThis(member.role) ? "mut " : "") +
      (member.role == "ctor" || member.role == "static" ? "static " : "") +
      (viewResult ? "returns_borrow<this> " : "") + "unsafe effects(" +
      effectList(member, textResult || payload == "String", layout.inlineStorage) + ") return<" +
      (producesHandle(member.role) ? (isResult ? "Result<" + classPath + ", CppError>" : classPath)
                                   : member.returnType) +
      ">]\n";
  // A method calls through `this`; a constructor and a static function have none.
  std::string body;
  const std::string callText = externPath + "(" + callPassed + ")";
  if (textResult) {
    body = "  return(takeCStr(" + callText + "))\n";
  } else if (viewResult) {
    body = "  [u64 mut] value{0u64}\n  [RawPointer<c_void>] base{" + callText + "}\n  return(/std/ffi/" +
           (stringViewResult ? "foreignStringView" : "foreignByteSlice") + "(this.raw(), base, value))\n";
  } else if (isScalarType(maybeElement) && !isResult) {
    body = "  [" + maybeElement + " mut] value{" + defaultValue(maybeElement) +
           "}\n  [i32] found{" + callText +
           "}\n  if(found != 0i32) {\n    return(/std/maybe/some<" + maybeElement +
           ">(value))\n  }\n  return(/std/maybe/none<" + maybeElement + ">())\n";
  } else if (!isResult) {
    body = member.returnType == "void" && !producesHandle(member.role)
               ? "  " + callText + "\n"
               : "  return(" + callText + ")\n";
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
    } else if (payload == "String") {
      body += "  return(/std/result/ok<" + resultType + "CppError>(takeCStr(value)))\n";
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

// The `abi="cpp", header=..., lib=...` arguments of a generated extern: the declaration's own header and lib, else
// those of the enclosing `[namespace extern(...)]`. `std` (the language standard the header is written for) is checked.
bool foreignArguments(const Program &program,
                      const Definition &def,
                      const std::string &what,
                      std::string &arguments,
                      std::string &error) {
  const Transform &external = *findTransformNamed(def, "extern");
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
    error = what +
            " needs a header (on its own extern or its [namespace extern(...)]): " + def.fullPath;
    return false;
  }
  arguments = "abi=\"cpp\", header=\"" + header + "\"";
  if (!lib.empty()) {
    arguments += ", lib=\"" + lib + "\"";
  }
  return true;
}

// The namespaces of `path` (`/a/b` is a, b).
std::vector<std::string> pathSegments(const std::string &path) {
  std::vector<std::string> segments;
  std::string current;
  for (const char c : path) {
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
  return segments;
}

// Parses generated text the way a source file is read and adds its definitions to `generated`, except the ancestors of
// `def` and, when `skipSelf`, the definition at its own path (the class stays where it is).
bool parseGenerated(const std::string &body,
                    const Definition &def,
                    bool skipSelf,
                    std::vector<Definition> &generated,
                    std::string &error) {
  const std::string parent = def.fullPath.substr(0, def.fullPath.rfind('/'));
  std::string source;
  const std::vector<std::string> segments = pathSegments(parent);
  for (const std::string &segment : segments) {
    source += "namespace " + segment + " {\n";
  }
  source += body;
  for (size_t i = 0; i < segments.size(); ++i) {
    source += "}\n";
  }
  // The text goes through the same filters as a source file (string literals get their implicit suffix).
  std::string filtered;
  std::string parseError;
  if (!TextFilterPipeline().apply(source, filtered, parseError)) {
    error = "internal error: generated C++ declaration does not filter: " + parseError;
    return false;
  }
  Lexer lexer(filtered);
  Parser parser(lexer.tokenize(), true);
  Program parsed;
  if (!parser.parse(parsed, parseError)) {
    error =
        "internal error: generated C++ declaration does not parse: " + parseError + "\n" + source;
    return false;
  }
  const bool isPublic = findTransformNamed(def, "public") != nullptr;
  for (Definition &part : parsed.definitions) {
    const bool ancestor = def.fullPath.size() > part.fullPath.size() &&
                          def.fullPath.compare(0, part.fullPath.size() + 1, part.fullPath + "/") == 0;
    if ((skipSelf && part.fullPath == def.fullPath) || ancestor) {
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
  return true;
}

// The vector helpers `text` needs that no earlier declaration of the namespace `owner` already made.
std::string vectorHelperText(const ClassText &text,
                             const std::string &owner,
                             const std::string &externArguments,
                             std::set<std::string> &emitted) {
  std::string helpers;
  for (const std::string &element : text.vectorElements) {
    if (emitted.insert(owner + "|" + element).second) {
      helpers += vectorHelpers(element, externArguments);
    }
  }
  return helpers;
}

bool rewriteClass(Program &program,
                  size_t index,
                  std::set<std::string> &emittedHelpers,
                  std::vector<Definition> &generated,
                  std::string &error) {
  Definition &def = program.definitions[index];
  const Transform &external = *findTransformNamed(def, "extern");
  const bool inlineLayout = isCppValue(def);
  const std::string label = inlineLayout ? "a layout(cpp) class" : "a layout(cpp_opaque) class";
  const std::string cppType = externValue(external, "cpp_type");
  if (cppType.empty()) {
    error = label + " needs extern(cpp_type=\"ns::Type\"): " + def.fullPath;
    return false;
  }
  CppValueLayout layout;
  if (inlineLayout) {
    layout.inlineStorage = true;
    if (!externUintValue(external, "cpp_size", layout.sizeBytes)) {
      error =
          "a layout(cpp) class needs a positive integer extern(cpp_size=\"...\"): " + def.fullPath;
      return false;
    }
    if (!externUintValue(external, "cpp_align", layout.alignBytes) ||
        !isPowerOfTwo(layout.alignBytes)) {
      error = "a layout(cpp) class needs a positive power-of-two extern(cpp_align=\"...\"): " +
              def.fullPath;
      return false;
    }
  }
  std::string externArguments;
  if (!foreignArguments(program, def, label, externArguments, error)) {
    return false;
  }
  const size_t slash = def.fullPath.rfind('/');
  const std::string leaf = def.fullPath.substr(slash + 1);
  const std::string parent = def.fullPath.substr(0, slash);
  // The members, which the parser kept as definitions nested under the class path.
  ClassText text;
  const std::string prefix = def.fullPath + "/";
  std::vector<Member> members;
  for (const Definition &candidate : program.definitions) {
    if (candidate.fullPath.compare(0, prefix.size(), prefix) != 0 ||
        candidate.fullPath.find('/', prefix.size()) != std::string::npos) {
      continue;
    }
    if (findTransformNamed(candidate, "extern") == nullptr) {
      error = label + " holds extern members only: " + candidate.fullPath;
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
  if (inlineLayout) {
    const std::string assertText = cppLayoutStaticAssert(cppType, layout);
    text.externs += "[extern(symbol=\"[&](void *ps_p) { using PsCppT = " + cppType + "; " +
                    assertText + "static_cast<PsCppT *>(ps_p)->~PsCppT(); }($0)\", " +
                    externArguments + ") return<void>]\n" + deleteName +
                    "([RawPointer<c_void>] self) {}\n";
  } else {
    text.externs += "[extern(symbol=\"delete static_cast<" + cppType + " *>($0)\", " +
                    externArguments + ") return<void>]\n" + deleteName +
                    "([RawPointer<c_void>] self) {}\n";
  }
  for (const Member &member : members) {
    if (!appendMember(member, def.fullPath, leaf, cppType, externArguments, layout, text, error)) {
      return false;
    }
  }
  // A class with a member that returns a view destroys through a function that first releases the regions of its views,
  // so a view that escaped the borrow rules faults by name instead of reading freed memory.
  std::string destroyName = deleteName;
  if (text.hasView) {
    destroyName = "__cpp_" + leaf + "_destroy";
    text.externs += "[unsafe return<void> effects(ffi)]\n" + destroyName +
                    "([RawPointer<c_void>] self) {\n  /std/ffi/releaseForeignViews(self)\n  " + deleteName +
                    "(self)\n}\n";
  }
  const std::string helpers = vectorHelperText(text, parent, externArguments, emittedHelpers);
  if (!parseGenerated(helpers + text.externs + "[struct]\n" + leaf + "() {\n" + text.methods +
                          "}\n",
                      def,
                      true,
                      generated,
                      error)) {
    return false;
  }
  const bool isPublic = findTransformNamed(def, "public") != nullptr;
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
  destroy.arguments.push_back(parent + "/" + destroyName);
  kept.push_back(std::move(destroy));
  def.transforms = std::move(kept);
  return true;
}

bool isCppFunction(const Definition &def) {
  const Transform *external = findTransformNamed(def, "extern");
  return external != nullptr && findTransformNamed(def, "namespace") == nullptr &&
         !externValue(*external, "cpp_function").empty();
}

// `[extern(cpp_function="ns::f")] name(...) {}` outside a class: the same extern and wrapper pair as a static member.
bool rewriteFunction(const Program &program,
                     const Definition &def,
                     std::set<std::string> &emittedHelpers,
                     std::vector<Definition> &generated,
                     std::string &error) {
  std::string externArguments;
  if (!foreignArguments(program, def, "a C++ function declaration", externArguments, error)) {
    return false;
  }
  Member member;
  if (!describeMember(def, member, error)) {
    return false;
  }
  const std::string parent = def.fullPath.substr(0, def.fullPath.rfind('/'));
  ClassText text;
  CppValueLayout layout;
  if (!appendMember(member, parent, "", "", externArguments, layout, text, error)) {
    return false;
  }
  const std::string helpers = vectorHelperText(text, parent, externArguments, emittedHelpers);
  return parseGenerated(helpers + text.externs + text.methods, def, false, generated, error);
}

} // namespace

bool rewriteCppClasses(Program &program, std::string &error) {
  bool any = false;
  for (const Definition &def : program.definitions) {
    any = any || isCppClass(def) || isCppFunction(def);
  }
  if (!any) {
    return true;
  }
  std::vector<Definition> rewritten;
  std::set<std::string> emittedHelpers;
  std::vector<std::string> classPrefixes;
  for (size_t i = 0; i < program.definitions.size(); ++i) {
    if (isCppClass(program.definitions[i])) {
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
    if (isCppFunction(def)) {
      std::vector<Definition> generated;
      if (!rewriteFunction(program, def, emittedHelpers, generated, error)) {
        return false;
      }
      for (Definition &part : generated) {
        rewritten.push_back(std::move(part));
      }
      continue;
    }
    if (!isCppClass(def)) {
      rewritten.push_back(std::move(def));
      continue;
    }
    std::vector<Definition> generated;
    if (!rewriteClass(program, i, emittedHelpers, generated, error)) {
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
