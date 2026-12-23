#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace primec_bindgen {

// What the user asked for: the policies of a `Foreign` build setting plus the clang command line.
struct BindgenOptions {
  std::string header;
  std::string includeName;
  std::string namespaceName;
  std::string libName;
  std::string prefixStrip;
  bool cpp = false;
  // `ns::f<int>`: the function template instantiations a C++ header's output declares.
  std::vector<std::string> instantiations;
  std::string stdName;
  std::vector<std::string> clangArgs;
  // "<type>:<destroy function>": the opaque type becomes a handle whose Destroy() calls the C function.
  std::vector<std::pair<std::string, std::string>> handles;
  std::set<std::string> pureNames;
  std::set<std::string> onlyNames;
  // function name -> effect list text
  std::map<std::string, std::string> effects;
  // C/C++ source files analyzed via Clang-emitted LLVM IR when inferEffects or verifyEffects is on.
  std::vector<std::string> sources;
  bool inferEffects = false;
  bool verifyEffects = false;
};

struct BindgenField {
  std::string name;
  std::string type;
  std::string initializer;
};

struct BindgenStruct {
  std::string name;
  std::vector<BindgenField> fields;
};

struct BindgenParam {
  std::string name;
  std::string type;
};

struct BindgenFunction {
  std::string cName;
  std::string name;
  std::string returnType;
  std::vector<BindgenParam> params;
};

// One member of a C++ class: `role` is "ctor", "method" or "static"; `canThrow` is false for a `noexcept` one.
struct BindgenMember {
  std::string role;
  std::string cppName;
  std::string name;
  bool mutating = false;
  bool canThrow = true;
  std::string returnType;
  std::vector<BindgenParam> params;
};

// A C++ class: `inlineLayout` uses inline aligned stack storage (`layout(cpp)`); otherwise an RAII handle
// (`layout(cpp_opaque)`).
struct BindgenClass {
  std::string name;
  std::string cppType;
  long long sizeBytes = 0;
  long long alignBytes = 0;
  bool inlineLayout = false;
  std::vector<BindgenMember> members;
};

struct BindgenConstant {
  std::string name;
  long long value = 0;
};

struct BindgenSkipped {
  std::string name;
  std::string reason;
};

// One item of the output in source order: a function, a constant or a skipped declaration.
struct BindgenItem {
  enum class Kind { Function, Constant, Skipped } kind = Kind::Function;
  BindgenFunction function;
  BindgenConstant constant;
  BindgenSkipped skipped;
};

struct BindgenModule {
  std::set<std::string> opaqueTypes;
  std::map<std::string, BindgenStruct> structs;
  std::vector<BindgenClass> classes;
  std::vector<BindgenItem> items;
};

// Parses `options.header` with libclang. Returns false and fills `error` when the header does not parse.
bool extractModule(const BindgenOptions &options, BindgenModule &module, std::string &error);

// The PrimeStruct interface text of `module`; the same input gives the same bytes.
std::string renderModule(const BindgenOptions &options, const BindgenModule &module);

} // namespace primec_bindgen
