#include "IrToCppForeignImports.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace primec {
namespace {

bool isCIdentifier(const std::string &text) {
  if (text.empty() || std::isdigit(static_cast<unsigned char>(text.front())) != 0) {
    return false;
  }
  return std::all_of(text.begin(), text.end(), [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
  });
}

} // namespace

const char *foreignCType(IrForeignValueKind kind) {
  switch (kind) {
  case IrForeignValueKind::Void:
    return "void";
  case IrForeignValueKind::I8:
    return "int8_t";
  case IrForeignValueKind::I16:
    return "int16_t";
  case IrForeignValueKind::I32:
    return "int32_t";
  case IrForeignValueKind::I64:
    return "int64_t";
  case IrForeignValueKind::U8:
    return "uint8_t";
  case IrForeignValueKind::U16:
    return "uint16_t";
  case IrForeignValueKind::U32:
    return "uint32_t";
  case IrForeignValueKind::U64:
    return "uint64_t";
  case IrForeignValueKind::F32:
    return "float";
  case IrForeignValueKind::F64:
    return "double";
  case IrForeignValueKind::Bool:
    return "bool";
  case IrForeignValueKind::Pointer:
    break;
  }
  return nullptr;
}

bool validateForeignImportsForCpp(const std::vector<IrForeignImport> &imports, std::string &error) {
  for (const IrForeignImport &import : imports) {
    if (import.abi != "c") {
      error = "optexe cannot call foreign function " + import.symbol + " of abi " + import.abi;
      return false;
    }
    if (!isCIdentifier(import.symbol)) {
      error = "optexe found a foreign symbol that is not a C identifier: " + import.symbol;
      return false;
    }
    if (import.header.find_first_of("\"\n\r") != std::string::npos) {
      error = "optexe found an invalid header name for foreign function " + import.symbol;
      return false;
    }
    bool known = foreignCType(import.returnKind) != nullptr;
    for (const IrForeignValueKind kind : import.parameters) {
      known = known && kind != IrForeignValueKind::Void && foreignCType(kind) != nullptr;
    }
    if (!known) {
      error = "optexe cannot pass the parameters or result of foreign function " + import.symbol + " yet";
      return false;
    }
  }
  return true;
}

std::string foreignImportDeclarations(const std::vector<IrForeignImport> &imports) {
  if (imports.empty()) {
    return "";
  }
  std::string includes;
  std::set<std::string> headers;
  for (const IrForeignImport &import : imports) {
    if (!import.header.empty() && headers.insert(import.header).second) {
      includes += "#include \"" + import.header + "\"\n";
    }
  }
  std::string prototypes;
  std::set<std::string> symbols;
  for (const IrForeignImport &import : imports) {
    if (!symbols.insert(import.symbol).second) {
      continue;
    }
    prototypes += std::string(foreignCType(import.returnKind)) + " " + import.symbol + "(";
    for (size_t i = 0; i < import.parameters.size(); ++i) {
      prototypes += (i == 0 ? "" : ", ") + std::string(foreignCType(import.parameters[i]));
    }
    prototypes += import.parameters.empty() ? "void" : "";
    prototypes += ");\n";
  }
  return includes + "extern \"C\" {\n" + prototypes + "}\n\n";
}

} // namespace primec
