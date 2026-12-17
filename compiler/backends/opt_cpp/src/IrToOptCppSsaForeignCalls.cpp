#include "IrToCppForeignImports.h"
#include "IrToOptCppSsaFunction.h"

namespace primec::optcpp {

namespace {

// The C++ argument for the slot expression `slot`: a slot holds the value widened to 64 bits.
std::string foreignArgument(IrForeignValueKind kind, const std::string &slot) {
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
std::string foreignResult(IrForeignValueKind kind, const std::string &call) {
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

bool isCopyPrimitive(const std::string &symbol) {
  return symbol == "__ps_copy_from_c" || symbol == "__ps_copy_to_c";
}

const IrStructLayout *findLayout(const SsaModule &module, const std::string &name) {
  for (const IrStructLayout &candidate : module.structLayouts) {
    if (candidate.name == name) {
      return &candidate;
    }
  }
  return nullptr;
}

// Copies the fields of `layout` between the C lvalue `member` and the slots from `slot` on; a nested `layout(c)` struct
// is stored inline, its own marker slot first.
bool marshalFields(const SsaModule &module,
                   const IrForeignImport &import,
                   const IrStructLayout &layout,
                   const std::string &member,
                   const std::string &address,
                   size_t &slot,
                   MarshalledPointer &out,
                   std::string &error) {
  for (const IrStructField &field : layout.fields) {
    if (field.isStatic) {
      continue;
    }
    const std::string path = member + "." + field.name;
    if (const auto kind = foreignScalarKindOfName(field.envelope)) {
      out.copyIn += path + " = static_cast<decltype(" + path + ")>(" +
                    foreignArgument(*kind, "(" + slotOf(address, slot) + ")") + ");";
      out.copyOut += slotOf(address, slot) + " = " + foreignResult(*kind, path) + ";";
      ++slot;
      continue;
    }
    const IrStructLayout *nested = findLayout(module, field.envelope);
    if (nested == nullptr) {
      error = "optexe cannot pass " + layout.name + " to foreign function " + import.symbol +
              ": field " + field.name + " is not a scalar or a layout(c) struct";
      return false;
    }
    ++slot;
    if (!marshalFields(module, import, *nested, path, address, slot, out, error)) {
      return false;
    }
  }
  return true;
}

bool marshalPointer(const SsaModule &module,
                    const IrForeignImport &import,
                    const std::string &pointee,
                    const std::string &address,
                    const std::string &storage,
                    MarshalledPointer &out,
                    std::string &error) {
  if (const auto scalar = foreignScalarKindOfName(pointee)) {
    out.declaration = std::string(foreignCType(*scalar)) + " " + storage + "{};";
    out.copyIn = storage + " = " + foreignArgument(*scalar, "(" + slotOf(address, 0) + ")") + ";";
    out.copyOut = slotOf(address, 0) + " = " + foreignResult(*scalar, storage) + ";";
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
  const IrStructLayout *layout = findLayout(module, pointee);
  if (layout == nullptr || (import.header.empty() && !isCopyPrimitive(import.symbol))) {
    error = "optexe needs the header of foreign function " + import.symbol +
            " to pass a pointer to " + pointee;
    return false;
  }
  const size_t slash = pointee.rfind('/');
  out.declaration = pointee.substr(slash + 1) + " " + storage + "{};";
  size_t slot = 1;
  return marshalFields(module, import, *layout, storage, address, slot, out, error);
}

} // namespace

// `copyFromC` and `copyToC` of /std/ffi: the first argument is a C address, the second the address of the VM value. The
// pointee is copied field by field between the two layouts, with the same code a pointer argument of a foreign call uses.
bool SsaFunctionEmitter::emitCopyThroughC(const IrForeignImport &import,
                                          const std::vector<std::string> &a,
                                          std::string &error) {
  const bool fromC = import.symbol == "__ps_copy_from_c";
  const std::string pointee =
      import.parameterPointees.size() < 2 ? std::string() : import.parameterPointees[1];
  if (!pointee.empty() && pointee.front() == '@' && a.size() == 2) {
    // A struct in C layout is the bytes C holds: copy them.
    const std::string type = pointee.substr(pointee.rfind('/') + 1);
    line("{");
    line("const uint64_t psa = " + a[0] + ";");
    line("const uint64_t psb = " + a[1] + ";");
    line("if (psa != 0 && psb != 0) {");
    line(std::string("std::memcpy(reinterpret_cast<void *>(static_cast<uintptr_t>(") +
         (fromC ? "psb" : "psa") + ")), reinterpret_cast<const void *>(static_cast<uintptr_t>(" +
         (fromC ? "psa" : "psb") + ")), sizeof(" + type + "));");
    line("}");
    line("}");
    return true;
  }
  MarshalledPointer marshalled;
  if (a.size() != 2 || pointee.empty() ||
      !marshalPointer(module_, import, pointee, "psb", "(*psc)", marshalled, error)) {
    if (error.empty()) {
      error = "optexe cannot copy a value of this type through the C layout in " + function_.name;
    }
    return false;
  }
  std::string type;
  if (const auto scalar = foreignScalarKindOfName(pointee)) {
    type = foreignCType(*scalar);
  } else if (pointee == "RawPointer") {
    type = "void *";
  } else {
    type = pointee.substr(pointee.rfind('/') + 1);
  }
  line("{");
  line("const uint64_t psa = " + a[0] + ";");
  line("const uint64_t psb = " + a[1] + ";");
  line("if (psa != 0 && psb != 0) {");
  line(type + " *psc = reinterpret_cast<" + type + " *>(static_cast<uintptr_t>(psa));");
  line(fromC ? marshalled.copyOut : marshalled.copyIn);
  line("}");
  line("}");
  return true;
}

// The slot value of the `kind` value stored at the machine address expression `address`, read at its real width.
std::string widthLoadExpression(IrForeignValueKind kind, const std::string &address) {
  const IrForeignValueKind memory =
      kind == IrForeignValueKind::Pointer ? IrForeignValueKind::U64 : kind;
  const std::string type = foreignCType(memory);
  return "[&]() { " + type +
         " psv; std::memcpy(&psv, reinterpret_cast<const void *>(static_cast<uintptr_t>(" +
         address + ")), sizeof psv); return " + foreignResult(memory, "psv") + "; }()";
}

// The statement that writes the slot `value` cut to the width of `kind` at the machine address expression `address`.
std::string
widthStoreStatement(IrForeignValueKind kind, const std::string &address, const std::string &value) {
  const IrForeignValueKind memory =
      kind == IrForeignValueKind::Pointer ? IrForeignValueKind::U64 : kind;
  const std::string type = foreignCType(memory);
  return "{ " + type + " psv = " + foreignArgument(memory, "(" + value + ")") +
         "; std::memcpy(reinterpret_cast<void *>(static_cast<uintptr_t>(" + address +
         ")), &psv, sizeof psv); }";
}

bool SsaFunctionEmitter::emitForeignCall(const SsaInstruction &instruction,
                                         const std::vector<std::string> &a,
                                         std::string &error) {
  if (instruction.imm >= module_.foreignImports.size()) {
    error = "optexe found an invalid foreign import in " + function_.name;
    return false;
  }
  const IrForeignImport &import = module_.foreignImports[static_cast<size_t>(instruction.imm)];
  if (a.size() != import.parameters.size()) {
    error = "optexe found a foreign call with the wrong argument count in " + function_.name;
    return false;
  }
  if (isCopyPrimitive(import.symbol)) {
    return emitCopyThroughC(import, a, error);
  }
  std::string call = "::" + import.symbol + "(";
  std::string copyIn;
  std::string copyOut;
  std::string declarations;
  std::string resultStorage;
  for (size_t i = 0; i < a.size(); ++i) {
    std::string argument;
    const std::string pointee =
        i < import.parameterPointees.size() ? import.parameterPointees[i] : std::string();
    if (pointee.rfind("@>", 0) == 0) {
      // C returns the struct by value into the C-layout block this address names.
      resultStorage = "(*reinterpret_cast<" + pointee.substr(pointee.rfind('/') + 1) +
                      " *>(static_cast<uintptr_t>(" + a[i] + ")))";
      continue;
    }
    if (pointee.rfind("@=", 0) == 0) {
      argument = "(*reinterpret_cast<" + pointee.substr(pointee.rfind('/') + 1) +
                 " *>(static_cast<uintptr_t>(" + a[i] + ")))";
      call += (i == 0 ? "" : ", ") + argument;
      continue;
    }
    if (!pointee.empty() && pointee.front() == '>') {
      // The slots that receive a struct result: the C function returns it by value instead of taking an argument.
      MarshalledPointer marshalled;
      const std::string storage = "pst" + std::to_string(i);
      if (i + 1 != a.size() ||
          !marshalPointer(module_, import, pointee.substr(1), a[i], storage, marshalled, error)) {
        if (error.empty()) {
          error = "optexe found a misplaced struct result in foreign function " + import.symbol;
        }
        return false;
      }
      declarations += marshalled.declaration;
      copyOut += marshalled.copyOut;
      resultStorage = storage;
      continue;
    }
    if (!pointee.empty() && pointee.front() == '=') {
      // A struct passed by value: C storage filled from the slots, passed as itself.
      MarshalledPointer marshalled;
      const std::string storage = "pst" + std::to_string(i);
      if (!marshalPointer(module_, import, pointee.substr(1), a[i], storage, marshalled, error)) {
        return false;
      }
      declarations += marshalled.declaration;
      copyIn += marshalled.copyIn;
      argument = storage;
    } else if (import.parameters[i] == IrForeignValueKind::Pointer && !pointee.empty() &&
               pointee.front() != '@') {
      // The pointee lives in VM slots, which are not the C layout: copy it to C storage for the call and back.
      const std::string address = "psa" + std::to_string(i);
      const std::string storage = "pst" + std::to_string(i);
      MarshalledPointer marshalled;
      if (!marshalPointer(module_, import, pointee, address, storage, marshalled, error)) {
        return false;
      }
      declarations += "const uint64_t " + address + " = " + a[i] + ";" + marshalled.declaration;
      copyIn += "if (" + address + " != 0) { " + marshalled.copyIn + " }";
      copyOut += "if (" + address + " != 0) { " + marshalled.copyOut + " }";
      argument = "PsForeignPointer{" + address + " != 0 ? static_cast<void *>(&" + storage +
                 ") : nullptr}";
    } else {
      argument = foreignArgument(import.parameters[i], a[i]);
    }
    if (argument.empty()) {
      error = "optexe cannot pass a parameter of foreign function " + import.symbol + " yet";
      return false;
    }
    call += (i == 0 ? "" : ", ") + argument;
  }
  call += ")";
  const bool resultRead = instruction.result != SsaNoValue && useCount_[instruction.result] != 0;
  const bool returns = import.returnKind != IrForeignValueKind::Void && resultRead;
  std::string value;
  if (returns) {
    value = foreignResult(import.returnKind, call);
    if (value.empty()) {
      error = "optexe cannot return a value of foreign function " + import.symbol + " yet";
      return false;
    }
  }
  if (declarations.empty() && resultStorage.empty()) {
    if (!returns) {
      line(call + ";");
      return true;
    }
    defineStatement(instruction, value);
    return true;
  }
  const std::string resultName = "psr" + std::to_string(instruction.result);
  if (returns) {
    line("uint64_t " + resultName + " = 0;");
  }
  line("{");
  line(declarations);
  line(copyIn);
  if (!resultStorage.empty()) {
    line(resultStorage + " = " + call + ";");
  } else {
    line(returns ? resultName + " = " + value + ";" : call + ";");
  }
  line(copyOut);
  line("}");
  if (returns) {
    defineStatement(instruction, resultName);
  }
  return true;
}

} // namespace primec::optcpp
