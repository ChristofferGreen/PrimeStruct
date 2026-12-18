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
    std::string body = import.symbol;
    char tryKind = 0;
    if (body.rfind("try> ", 0) == 0) {
      tryKind = '>';
      body.erase(0, 5);
    } else if (body.rfind("try ", 0) == 0) {
      tryKind = ' ';
      body.erase(0, 4);
    }
    usesTry = usesTry || tryKind != 0;
    const std::string name = "psx_cpp_" + std::to_string(index);
    std::string parameters;
    std::vector<std::string> arguments;
    const size_t outIndex = tryKind == '>' && !import.parameters.empty()
                                ? import.parameters.size() - 1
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
    const std::string expression = foreignCppExpression(body, arguments);
    const bool returns = import.returnKind != IrForeignValueKind::Void;
    std::string statement;
    if (tryKind == 0) {
      statement = returns ? "return (" + thunkType(import.returnKind) + ")(" + expression + ");"
                          : expression + ";";
    } else if (tryKind == '>') {
      const std::string pointee = outIndex < import.parameterPointees.size()
                                      ? import.parameterPointees[outIndex]
                                      : std::string();
      const std::string type = pointeeType(pointee);
      if (outIndex == std::string::npos || type.empty()) {
        error = "a C++ call that stores its result (try>) needs a last parameter that points to a "
                "scalar or a "
                "RawPointer: " +
                import.symbol;
        return false;
      }
      statement = "return ps_cpp_try([&] { *static_cast<" + type + " *>(a" +
                  std::to_string(outIndex) + ") = " + expression + "; });";
    } else {
      statement = "return ps_cpp_try([&] { " + expression + "; });";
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
  source = "#include <cstdint>\n#include <exception>\n" + headers;
  if (usesTry) {
    source += "namespace {\n"
              "template <typename F> int32_t ps_cpp_try(F &&body) {\n"
              "  try {\n    body();\n    return 0;\n  } catch (const std::exception &) {\n    "
              "return 1;\n  } catch (...) {\n"
              "    return -1;\n  }\n}\n}\n";
  }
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
