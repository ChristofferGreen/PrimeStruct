#include "primec/ir/ForeignCppThunks.h"

#include "primec/ir/ForeignCallCode.h"
#include "primec/ir/ForeignCppImports.h"

#include "primec/support/ProcessRunner.h"

#include <filesystem>
#include <fstream>
#include <set>

namespace primec {

bool moduleHasCppForeignImports(const IrModule &module) {
  for (const IrForeignImport &import : module.foreignImports) {
    if (import.abi == "cpp") {
      return true;
    }
  }
  return false;
}

namespace {

// The C type of a thunk parameter or result: every pointer is `void *`, so the declaration a C caller makes from the
// import's kinds is the definition.
std::string thunkType(IrForeignValueKind kind) {
  return foreignCType(kind);
}

// The C++ type a pointee names, for the store of a `try>` result through the last (pointer) parameter.
std::string pointeeType(const std::string &pointee) {
  if (pointee == "RawPointer") {
    return "void *";
  }
  if (const auto kind = foreignScalarKindOfName(pointee); kind.has_value()) {
    return foreignCType(*kind);
  }
  return "";
}

} // namespace

bool lowerCppImportsToThunks(IrModule &module,
                             const std::set<size_t> *only,
                             std::string &source,
                             std::string &error) {
  std::string headers;
  std::set<std::string> seenHeaders;
  std::string thunks;
  bool usesTry = false;
  bool usesText = false;
  bool usesView = false;
  for (size_t index = 0; index < module.foreignImports.size(); ++index) {
    IrForeignImport &import = module.foreignImports[index];
    if (import.abi != "cpp" || (only != nullptr && only->count(index) == 0)) {
      continue;
    }
    if (import.header.empty() || import.header.find_first_of("\"\n\r") != std::string::npos) {
      error = "a foreign C++ function needs a plain header name: " + import.symbol;
      return false;
    }
    if (seenHeaders.insert(import.header).second) {
      headers += "#include \"" + import.header + "\"\n";
    }
    const CppCallSymbol symbol = parseCppCallSymbol(import.symbol);
    usesTry = usesTry || symbol.form == CppCallForm::Try || symbol.form == CppCallForm::TryValue ||
              symbol.form == CppCallForm::TryText;
    usesText = usesText || symbol.form == CppCallForm::Text || symbol.form == CppCallForm::TryText;
    usesView = usesView || symbol.form == CppCallForm::View;
    const std::string name = "psx_cpp_" + std::to_string(index);
    std::string parameters;
    std::vector<std::string> arguments;
    const bool storesValue = cppCallStoresValue(symbol.form);
    const size_t outIndex = storesValue && !import.parameters.empty() ? import.parameters.size() - 1
                                                                      : std::string::npos;
    for (size_t i = 0; i < import.parameters.size(); ++i) {
      const std::string argument = "a" + std::to_string(i);
      parameters += (i == 0 ? "" : ", ") + thunkType(import.parameters[i]) + " " + argument;
      if (i != outIndex) {
        arguments.push_back(argument);
      }
    }
    if (parameters.empty()) {
      parameters = "void";
    }
    const std::string expression = foreignCppExpression(symbol.expression, arguments);
    const bool returns = import.returnKind != IrForeignValueKind::Void;
    std::string statement;
    std::string store;
    if (storesValue) {
      const std::string pointee = outIndex < import.parameterPointees.size()
                                      ? import.parameterPointees[outIndex]
                                      : std::string();
      const std::string type = pointeeType(pointee);
      if (outIndex == std::string::npos || type.empty()) {
        error =
            "a C++ call that stores its result needs a last parameter that points to a scalar or a "
            "RawPointer: " +
            import.symbol;
        return false;
      }
      store = "*static_cast<" + type + " *>(a" + std::to_string(outIndex) + ")";
    }
    switch (symbol.form) {
    case CppCallForm::Plain:
      statement = returns ? "return (" + thunkType(import.returnKind) + ")(" + expression + ");"
                          : expression + ";";
      break;
    case CppCallForm::Try:
      statement = "return ps_cpp_try([&] { " + expression + "; });";
      break;
    case CppCallForm::TryValue:
      statement = "return ps_cpp_try([&] { " + store + " = " + expression + "; });";
      break;
    case CppCallForm::OptionalValue:
      statement = "auto psopt = " + expression + ";\n  if (!psopt) {\n    return 0;\n  }\n  " +
                  store + " = *psopt;\n  return 1;";
      break;
    case CppCallForm::TryText:
      statement = "return ps_cpp_try([&] { " + store + " = ps_cpp_text(" + expression + "); });";
      break;
    case CppCallForm::View:
      statement = "return (" + thunkType(import.returnKind) + ")ps_cpp_view(" + expression + ", &(" + store + "));";
      break;
    case CppCallForm::Text:
      statement = "return (" + thunkType(import.returnKind) + ")ps_cpp_text(" + expression + ");";
      break;
    }
    thunks += "extern \"C\" " + (returns ? thunkType(import.returnKind) : std::string("void")) +
              " " + name + "(" + parameters + ") {\n  " + statement + "\n}\n";
    import.abi = "c";
    import.symbol = name;
    import.header.clear();
  }
  if (thunks.empty()) {
    return true;
  }
  source =
      "#include <cstdint>\n#include <exception>\n#include <new>\n#include <vector>\n" + headers;
  source += "namespace {\n" + cppHelperSource(usesTry, usesText, usesView) + "}\n";
  source += thunks;
  return true;
}

bool compileCppThunkLibrary(const std::string &source,
                            const std::vector<std::string> &linkArgs,
                            const std::string &libraryPath,
                            std::string &error) {
  const std::string sourcePath = libraryPath + ".cpp";
  {
    std::ofstream out(sourcePath);
    out << source;
    if (!out) {
      error = "cannot write the C++ bridge source " + sourcePath;
      return false;
    }
  }
  std::vector<std::string> command = {"clang++",
                                      "-std=c++23",
                                      "-O1",
                                      "-shared",
                                      "-fPIC",
                                      "-ffp-contract=off",
                                      sourcePath,
                                      "-o",
                                      libraryPath};
  command.insert(command.end(), linkArgs.begin(), linkArgs.end());
  const bool compiled = systemProcessRunner().run(command) == 0;
  std::error_code ec;
  std::filesystem::remove(sourcePath, ec);
  if (!compiled) {
    error = "the C++ bridge library did not compile (does a header or library named by the program "
            "exist, and is a "
            "C++ compiler on the path?)";
    return false;
  }
  return true;
}

} // namespace primec
