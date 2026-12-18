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
  std::string stdName;
  std::vector<std::string> clangArgs;
  // "<type>:<destroy function>": the opaque type becomes a handle whose Destroy() calls the C function.
  std::vector<std::pair<std::string, std::string>> handles;
  std::set<std::string> pureNames;
  std::set<std::string> onlyNames;
  // function name -> effect list text
  std::map<std::string, std::string> effects;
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
  std::vector<BindgenItem> items;
};

// Parses `options.header` with libclang. Returns false and fills `error` when the header does not parse.
bool extractModule(const BindgenOptions &options, BindgenModule &module, std::string &error);

// The PrimeStruct interface text of `module`; the same input gives the same bytes.
std::string renderModule(const BindgenOptions &options, const BindgenModule &module);

} // namespace primec_bindgen
