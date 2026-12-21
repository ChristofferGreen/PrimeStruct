#include <cctype>
#include "primec/ir/ForeignCallCode.h"

#include "primec/ir/ForeignCppImports.h"

#include <set>

namespace primec {

// The C++ argument for the slot expression `slot`: a slot holds the value widened to 64 bits.
std::string foreignArgumentExpression(IrForeignValueKind kind, const std::string &slot) {
  switch (kind) {
  case IrForeignValueKind::I8:
    return "static_cast<int8_t>(" + slot + ")";
  case IrForeignValueKind::I16:
    return "static_cast<int16_t>(" + slot + ")";
  case IrForeignValueKind::I32:
    return "static_cast<int32_t>(" + slot + ")";
  case IrForeignValueKind::I64:
    return "ps_s64(" + slot + ")";
  case IrForeignValueKind::U8:
    return "static_cast<uint8_t>(" + slot + ")";
  case IrForeignValueKind::U16:
    return "static_cast<uint16_t>(" + slot + ")";
  case IrForeignValueKind::U32:
    return "static_cast<uint32_t>(" + slot + ")";
  case IrForeignValueKind::U64:
    return slot;
  case IrForeignValueKind::F32:
    return "ps_f32(" + slot + ")";
  case IrForeignValueKind::F64:
    return "ps_f64(" + slot + ")";
  case IrForeignValueKind::Bool:
    return "(" + slot + " != 0)";
  case IrForeignValueKind::Pointer:
    return "PsForeignPointer{reinterpret_cast<void *>(static_cast<uintptr_t>(" + slot + "))}";
  case IrForeignValueKind::Void:
    break;
  }
  return "";
}

// The slot value of the result `call`: a signed integer widens by its sign, an unsigned one by zeros.
std::string foreignResultExpression(IrForeignValueKind kind, const std::string &call) {
  switch (kind) {
  case IrForeignValueKind::I8:
  case IrForeignValueKind::I16:
  case IrForeignValueKind::I32:
  case IrForeignValueKind::I64:
    return "static_cast<uint64_t>(static_cast<int64_t>(" + call + "))";
  case IrForeignValueKind::U8:
  case IrForeignValueKind::U16:
  case IrForeignValueKind::U32:
    return "static_cast<uint64_t>(" + call + ")";
  case IrForeignValueKind::U64:
    return call;
  case IrForeignValueKind::F32:
    return "ps_slot_f32(" + call + ")";
  case IrForeignValueKind::F64:
    return "ps_slot_f64(" + call + ")";
  case IrForeignValueKind::Bool:
    return "(" + call + ") ? 1u : 0u";
  case IrForeignValueKind::Pointer:
    return "static_cast<uint64_t>(reinterpret_cast<uintptr_t>(" + call + "))";
  case IrForeignValueKind::Void:
    break;
  }
  return "";
}

namespace {

// A pointer parameter whose pointee lives in VM slots: its C storage for the call, the code that fills it from the
// slots and the code that writes it back.
struct MarshalledPointer {
  std::string declaration;
  std::string copyIn;
  std::string copyOut;
};

// A flat struct stores its marker in slot 0 and field `i` in slot `i + 1`; a slot is `IrSlotBytes` apart.
std::string slotOf(const std::string &address, size_t slot) {
  return "*PS_R(" + address + " + " + std::to_string(slot * IrSlotBytes) + "u)";
}

bool marshalPointer(const IrForeignImport &import,
                    const std::string &pointee,
                    const std::string &address,
                    const std::string &storage,
                    MarshalledPointer &out,
                    std::string &error) {
  if (const auto scalar = foreignScalarKindOfName(pointee)) {
    out.declaration = std::string(foreignCType(*scalar)) + " " + storage + "{};";
    out.copyIn =
        storage + " = " + foreignArgumentExpression(*scalar, "(" + slotOf(address, 0) + ")") + ";";
    out.copyOut = slotOf(address, 0) + " = " + foreignResultExpression(*scalar, storage) + ";";
    return true;
  }
  if (pointee == "RawPointer") {
    out.declaration = "void *" + storage + " = nullptr;";
    out.copyIn = storage + " = reinterpret_cast<void *>(static_cast<uintptr_t>(" +
                 slotOf(address, 1) + "));";
    out.copyOut = slotOf(address, 1) + " = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(" +
                  storage + "));";
    return true;
  }
  error = "optexe passes a struct to foreign function " + import.symbol +
          " only in C layout: " + pointee + " is not a flat layout(c) struct";
  return false;
}

} // namespace

CppCallSymbol parseCppCallSymbol(const std::string &symbol) {
  static const std::pair<const char *, CppCallForm> forms[] = {
      {"try text> ", CppCallForm::TryText},
      {"try> ", CppCallForm::TryValue},
      {"try ", CppCallForm::Try},
      {"opt> ", CppCallForm::OptionalValue},
      {"text> ", CppCallForm::Text},
      {"view> ", CppCallForm::View}};
  for (const auto &entry : forms) {
    const std::string marker = entry.first;
    if (symbol.compare(0, marker.size(), marker) == 0) {
      return {entry.second, symbol.substr(marker.size())};
    }
  }
  return {CppCallForm::Plain, symbol};
}

bool cppCallStoresValue(CppCallForm form) {
  return form == CppCallForm::TryValue || form == CppCallForm::OptionalValue ||
         form == CppCallForm::TryText || form == CppCallForm::View;
}

std::string cppHelperSource(bool usesTry, bool usesText, bool usesView) {
  std::string source;
  if (usesTry) {
    // The one place a C++ exception becomes a status: 0, 1 for a std::exception, -1 for anything else thrown.
    source += "#include <exception>\n"
              "template <typename F> int32_t ps_cpp_try(F &&body) {\n"
              "  try {\n    body();\n    return 0;\n  } catch (const std::exception &) {\n    "
              "return 1;\n  } "
              "catch (...) {\n    return -1;\n  }\n}\n\n";
  }
  if (usesText) {
    // The text of a call, NUL-terminated, in a buffer the next call of the thread reuses.
    source += "#include <string>\n#include <string_view>\n"
              "inline void *ps_cpp_text(std::string_view text) {\n"
              "  static thread_local std::string buffer;\n  buffer.assign(text);\n  return "
              "buffer.data();\n}\n\n";
  }
  if (usesView) {
    // The address of the first element of a view the C++ object owns, and its element count through `size`.
    source += "#include <cstdint>\n"
              "template <typename V> void *ps_cpp_view(const V &view, uint64_t *size) {\n"
              "  *size = static_cast<uint64_t>(view.size());\n"
              "  return const_cast<void *>(static_cast<const void *>(view.data()));\n}\n\n";
  }
  return source;
}

std::string foreignCppExpression(const std::string &symbol, const std::vector<std::string> &args) {
  if (symbol.find('$') == std::string::npos) {
    std::string call = symbol + "(";
    for (size_t i = 0; i < args.size(); ++i) {
      call += (i == 0 ? "" : ", ") + args[i];
    }
    return call + ")";
  }
  std::string expression;
  for (size_t i = 0; i < symbol.size(); ++i) {
    if (symbol[i] != '$' || i + 1 >= symbol.size() ||
        std::isdigit(static_cast<unsigned char>(symbol[i + 1])) == 0) {
      expression.push_back(symbol[i]);
      continue;
    }
    size_t end = i + 1;
    size_t index = 0;
    while (end < symbol.size() && std::isdigit(static_cast<unsigned char>(symbol[end])) != 0) {
      index = index * 10 + static_cast<size_t>(symbol[end] - '0');
      ++end;
    }
    expression += index < args.size() ? args[index] : "nullptr";
    i = end - 1;
  }
  return expression;
}

bool buildForeignCall(const IrForeignImport &import,
                      const std::vector<std::string> &a,
                      bool resultRead,
                      const ForeignCallbackPointer &callbackPointer,
                      ForeignCallCode &out,
                      std::string &error) {
  if (a.size() != import.parameters.size()) {
    error = "a foreign call has the wrong argument count: " + import.symbol;
    return false;
  }
  // The symbol of a C++ declaration is the call expression itself (see foreignCppExpression).
  const bool cpp = import.abi == "cpp";
  CppCallSymbol symbol;
  if (cpp) {
    symbol = parseCppCallSymbol(import.symbol);
  }
  const std::string &body = symbol.expression;
  const bool storesValue = cppCallStoresValue(symbol.form);
  const size_t outIndex = storesValue && !a.empty() ? a.size() - 1 : std::string::npos;
  if (storesValue && a.empty()) {
    error = "a C++ call that stores its result needs a last parameter to hold it: " + import.symbol;
    return false;
  }
  std::string outStorage;
  std::vector<std::string> args;
  for (size_t i = 0; i < a.size(); ++i) {
    std::string argument;
    const std::string pointee =
        i < import.parameterPointees.size() ? import.parameterPointees[i] : std::string();
    if (pointee.rfind("@>", 0) == 0) {
      // C returns the struct by value into the C-layout block this address names.
      out.resultStorage = "(*reinterpret_cast<" + pointee.substr(pointee.rfind('/') + 1) +
                          " *>(static_cast<uintptr_t>(" + a[i] + ")))";
      continue;
    }
    if (pointee.rfind("@=", 0) == 0) {
      argument = "(*reinterpret_cast<" + pointee.substr(pointee.rfind('/') + 1) +
                 " *>(static_cast<uintptr_t>(" + a[i] + ")))";
      args.push_back(argument);
      continue;
    }
    if (pointee == "$") {
      // NUL-terminated text in the byte heap: its machine address, or null for the address 0.
      const std::string address = "psb" + std::to_string(i);
      out.declarations += "const uint64_t " + address + " = " + a[i] + ";";
      args.push_back(std::string("PsForeignPointer{") + address +
                     " != 0 ? const_cast<void *>(static_cast<const void *>(ps_host_read_bytes(rt, " + address +
                     ", 1))) : nullptr}");
      continue;
    }
    if (!pointee.empty() && pointee.front() == '^') {
      // A callback: the C function pointer that calls the PrimeStruct function this address names.
      std::string expression;
      if (!callbackPointer || !callbackPointer(pointee.substr(1), a[i], expression, error)) {
        if (error.empty()) {
          error = "foreign function " + import.symbol +
                  " takes a callback, which this backend cannot pass";
        }
        return false;
      }
      args.push_back(std::string("PsForeignPointer{") + expression + "}");
      continue;
    }
    if (!pointee.empty() && (pointee.front() == '>' || pointee.front() == '=')) {
      error = "optexe passes a struct to foreign function " + import.symbol + " only in C layout";
      return false;
    }
    if (import.parameters[i] == IrForeignValueKind::Pointer && !pointee.empty() &&
        pointee.front() != '@') {
      // A scalar or pointer pointee lives in a VM slot: copy it to C storage for the call and back.
      const std::string address = "psa" + std::to_string(i);
      const std::string storage = "pst" + std::to_string(i);
      MarshalledPointer marshalled;
      if (!marshalPointer(import, pointee, address, storage, marshalled, error)) {
        return false;
      }
      out.declarations += "const uint64_t " + address + " = " + a[i] + ";" + marshalled.declaration;
      out.copyIn += "if (" + address + " != 0) { " + marshalled.copyIn + " }";
      out.copyOut += "if (" + address + " != 0) { " + marshalled.copyOut + " }";
      argument = "PsForeignPointer{" + address + " != 0 ? static_cast<void *>(&" + storage +
                 ") : nullptr}";
      if (i == outIndex) {
        outStorage = storage;
        continue;
      }
    } else {
      argument = foreignArgumentExpression(import.parameters[i], a[i]);
    }
    if (argument.empty()) {
      error = "optexe cannot pass a parameter of foreign function " + import.symbol + " yet";
      return false;
    }
    if (i == outIndex) {
      error = "the last parameter of C++ call " + import.symbol +
              " (try>) must be a pointer to a scalar or a RawPointer, which receives the result";
      return false;
    }
    args.push_back(argument);
  }
  std::string call;
  if (cpp) {
    // Every argument is evaluated before the call: a fault while converting one (a bad address) must not be taken for
    // an exception of the C++ code that `ps_cpp_try` reports as a status.
    for (size_t i = 0; i < args.size(); ++i) {
      const std::string bound = "psv" + std::to_string(i);
      out.declarations += "auto " + bound + " = " + args[i] + ";";
      args[i] = bound;
    }
    call = foreignCppExpression(body, args);
    switch (symbol.form) {
    case CppCallForm::Plain:
      break;
    case CppCallForm::Try:
      call = "ps_cpp_try([&] { " + call + "; })";
      break;
    case CppCallForm::TryValue:
      call = "ps_cpp_try([&] { " + outStorage + " = " + call + "; })";
      break;
    case CppCallForm::OptionalValue:
      call = "[&]() -> int32_t { auto psopt = " + call + "; if (!psopt) { return 0; } " +
             outStorage + " = *psopt; return 1; }()";
      break;
    case CppCallForm::Text:
      call = "ps_cpp_text(" + call + ")";
      break;
    case CppCallForm::TryText:
      call = "ps_cpp_try([&] { " + outStorage + " = ps_cpp_text(" + call + "); })";
      break;
    case CppCallForm::View:
      call = "ps_cpp_view(" + call + ", &" + outStorage + ")";
      break;
    }
  } else {
    call = "::" + import.symbol + "(";
    for (size_t i = 0; i < args.size(); ++i) {
      call += (i == 0 ? "" : ", ") + args[i];
    }
    call += ")";
  }
  out.call = call;
  const bool returns = import.returnKind != IrForeignValueKind::Void && resultRead;
  if (returns) {
    out.value = foreignResultExpression(import.returnKind, call);
    if (out.value.empty()) {
      error = "optexe cannot return a value of foreign function " + import.symbol + " yet";
      return false;
    }
  }
  return true;
}

std::vector<std::string> callbackSignatures(const std::vector<IrForeignImport> &imports) {
  std::set<std::string> found;
  for (const IrForeignImport &import : imports) {
    for (const std::string &pointee : import.parameterPointees) {
      if (!pointee.empty() && pointee.front() == '^') {
        found.insert(pointee.substr(1));
      }
    }
  }
  return {found.begin(), found.end()};
}

std::vector<IrForeignValueKind> parseCallbackSignature(const std::string &signature) {
  std::vector<IrForeignValueKind> kinds;
  size_t at = 0;
  while (at <= signature.size()) {
    const size_t comma = signature.find(',', at);
    const std::string part =
        signature.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
    kinds.push_back(static_cast<IrForeignValueKind>(std::stoi(part)));
    if (comma == std::string::npos) {
      break;
    }
    at = comma + 1;
  }
  return kinds;
}

std::string widenCallbackValue(IrForeignValueKind kind, const std::string &expression) {
  switch (kind) {
  case IrForeignValueKind::I8:
  case IrForeignValueKind::I16:
  case IrForeignValueKind::I32:
  case IrForeignValueKind::I64:
    return "static_cast<uint64_t>(static_cast<int64_t>(" + expression + "))";
  case IrForeignValueKind::F32:
    return "ps_slot_f32(" + expression + ")";
  case IrForeignValueKind::F64:
    return "ps_slot_f64(" + expression + ")";
  case IrForeignValueKind::Bool:
    return "(" + expression + " ? 1u : 0u)";
  case IrForeignValueKind::Pointer:
    return "static_cast<uint64_t>(reinterpret_cast<uintptr_t>(" + expression + "))";
  default:
    return "static_cast<uint64_t>(" + expression + ")";
  }
}

std::string narrowCallbackValue(IrForeignValueKind kind, const std::string &expression) {
  switch (kind) {
  case IrForeignValueKind::F32:
    return "ps_f32(" + expression + ")";
  case IrForeignValueKind::F64:
    return "ps_f64(" + expression + ")";
  case IrForeignValueKind::Bool:
    return "(" + expression + " != 0)";
  case IrForeignValueKind::Pointer:
    return "reinterpret_cast<void *>(static_cast<uintptr_t>(" + expression + "))";
  default:
    return "static_cast<" + std::string(foreignCType(kind)) + ">(" + expression + ")";
  }
}

} // namespace primec
