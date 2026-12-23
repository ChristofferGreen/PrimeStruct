#include "primec/ir/ForeignCppImports.h"
#include "primec/ir/ForeignCallCode.h"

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

std::optional<IrForeignValueKind> foreignScalarKindOfName(const std::string &name) {
  static const std::pair<const char *, IrForeignValueKind> Table[] = {
      {"i8", IrForeignValueKind::I8},
      {"i16", IrForeignValueKind::I16},
      {"i32", IrForeignValueKind::I32},
      {"i64", IrForeignValueKind::I64},
      {"u8", IrForeignValueKind::U8},
      {"u16", IrForeignValueKind::U16},
      {"u32", IrForeignValueKind::U32},
      {"u64", IrForeignValueKind::U64},
      {"f32", IrForeignValueKind::F32},
      {"f64", IrForeignValueKind::F64},
      {"bool", IrForeignValueKind::Bool}};
  for (const auto &entry : Table) {
    if (name == entry.first) {
      return entry.second;
    }
  }
  return std::nullopt;
}

bool foreignImportHasPointer(const IrForeignImport &import) {
  return import.returnKind == IrForeignValueKind::Pointer ||
         std::find(import.parameters.begin(),
                   import.parameters.end(),
                   IrForeignValueKind::Pointer) != import.parameters.end();
}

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
    return "void *";
  }
  return nullptr;
}

bool validateForeignImportsForCpp(const std::vector<IrForeignImport> &imports, std::string &error) {
  for (const IrForeignImport &import : imports) {
    if (import.abi != "c" && import.abi != "cpp") {
      error = "optexe cannot call foreign function " + import.symbol + " of abi " + import.abi;
      return false;
    }
    if (import.abi == "cpp" && import.header.empty()) {
      error = "optexe needs a header for foreign C++ function " + import.symbol;
      return false;
    }
    if (import.abi == "c" && !isCIdentifier(import.symbol)) {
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
      error = "optexe cannot pass the parameters or result of foreign function " + import.symbol;
      return false;
    }
  }
  return true;
}

namespace {
bool foreignImportHasWideInteger(const IrForeignImport &import) {
  const auto wide = [](IrForeignValueKind kind) {
    return kind == IrForeignValueKind::I64 || kind == IrForeignValueKind::U64;
  };
  if (wide(import.returnKind)) {
    return true;
  }
  for (const IrForeignValueKind kind : import.parameters) {
    if (wide(kind)) {
      return true;
    }
  }
  return false;
}
} // namespace

std::string foreignImportDeclarations(const std::vector<IrForeignImport> &imports) {
  if (imports.empty()) {
    return "";
  }
  std::string includes;
  std::set<std::string> headers;
  for (const IrForeignImport &import : imports) {
    if (import.abi == "cpp" && includes.empty()) {
      // The wrappers of slice arguments hold their elements in a std::vector (see the C++ class rewrite).
      includes += "#include <vector>\n";
    }
    if (!import.header.empty() && headers.insert(import.header).second) {
      includes += "#include \"" + import.header + "\"\n";
    }
  }
  std::string prototypes;
  std::set<std::string> symbols;
  bool usesPointer = false;
  bool usesCppTry = false;
  bool usesCppText = false;
  bool usesCppView = false;
  bool usesPlacementNew = false;
  for (const IrForeignImport &import : imports) {
    const bool pointers = foreignImportHasPointer(import);
    usesPointer = usesPointer || pointers;
    if (!symbols.insert(import.symbol).second) {
      continue;
    }
    if (import.symbol.rfind("__ps_", 0) == 0) {
      continue; // a primitive the emitter expands in place
    }
    if (import.abi == "cpp") {
      // A C++ declaration is called as the expression it names; the header declares what it calls.
      const CppCallForm form = parseCppCallSymbol(import.symbol).form;
      usesCppTry = usesCppTry || form == CppCallForm::Try || form == CppCallForm::TryValue ||
                   form == CppCallForm::TryText;
      usesCppText = usesCppText || form == CppCallForm::Text || form == CppCallForm::TryText;
      usesCppView = usesCppView || form == CppCallForm::View;
      usesPlacementNew = usesPlacementNew || import.symbol.find("::new (") != std::string::npos;
      continue;
    }
    if (pointers && !import.header.empty()) {
      // The header says which type the pointer points to (`sqlite3 *`), which a `void *` prototype would contradict;
      // the call converts to whatever the header declares.
      continue;
    }
    if (!import.header.empty() && foreignImportHasWideInteger(import)) {
      // `long` and `long long` are both 64 bits wide but different C types: a prototype of `uint64_t` contradicts a
      // header that says `unsigned long` where `uint64_t` is `unsigned long long` (macOS). The header's declaration
      // stands, and the call converts to what it declares.
      continue;
    }
    prototypes += std::string(foreignCType(import.returnKind)) + " " + import.symbol + "(";
    for (size_t i = 0; i < import.parameters.size(); ++i) {
      prototypes += (i == 0 ? "" : ", ") + std::string(foreignCType(import.parameters[i]));
    }
    prototypes += import.parameters.empty() ? "void" : "";
    prototypes += ");\n";
  }
  std::string helper;
  if (usesPointer) {
    // A pointer crosses as an address; this converts it to the pointer type of the C declaration.
    helper = "struct PsForeignPointer {\n  void *address;\n  template <typename T> operator T *() "
             "const {\n"
             "    return reinterpret_cast<T *>(address);\n  }\n};\n\n";
  }
  if (usesPlacementNew) {
    includes += "#include <new>\n";
  }
  helper += cppHelperSource(usesCppTry, usesCppText, usesCppView);
  return includes + helper + "extern \"C\" {\n" + prototypes + "}\n\n";
}

} // namespace primec
