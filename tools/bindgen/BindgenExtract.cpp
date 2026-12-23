#include "BindgenModel.h"

#include "ClangCApi.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace primec_bindgen {

namespace {

std::string takeString(CXString text) {
  const char *chars = clang_getCString(text);
  std::string result = chars == nullptr ? "" : chars;
  clang_disposeString(text);
  return result;
}

std::string withoutConst(std::string text) {
  for (const char *word : {"const ", "volatile ", "struct ", "enum ", "union "}) {
    for (size_t at = text.find(word); at != std::string::npos; at = text.find(word)) {
      text.erase(at, std::string(word).size());
    }
  }
  return text;
}

struct MappedType {
  bool ok = false;
  std::string text;
  std::string why;
};

MappedType failure(std::string why) {
  return MappedType{false, "", std::move(why)};
}

struct Extractor {
  const BindgenOptions &options;
  BindgenModule &module;
  CXTranslationUnit unit = nullptr;

  std::string stripName(const std::string &name) const {
    if (!options.prefixStrip.empty() && name.size() > options.prefixStrip.size() &&
        name.compare(0, options.prefixStrip.size(), options.prefixStrip) == 0) {
      return name.substr(options.prefixStrip.size());
    }
    return name;
  }

  // `plain` spells scalars with the fixed-width names a `layout(c)` field uses instead of the /std/ffi aliases.
  MappedType scalar(CXType canonical, const std::string &spelling, bool plain) const {
    const std::string bare = withoutConst(spelling);
    if (bare == "size_t") {
      return {true, plain ? "u64" : "c_size", ""};
    }
    if (bare == "ssize_t") {
      return {true, plain ? "i64" : "c_ssize", ""};
    }
    switch (canonical.kind) {
    case CXType_Bool:
      return {true, "bool", ""};
    case CXType_Char_U:
    case CXType_Char_S:
    case CXType_SChar:
      return {true, plain ? "i8" : "c_char", ""};
    case CXType_UChar:
      return {true, "u8", ""};
    case CXType_Short:
      return {true, plain ? "i16" : "c_short", ""};
    case CXType_UShort:
      return {true, "u16", ""};
    case CXType_Int:
    case CXType_Enum:
      return {true, plain ? "i32" : "c_int", ""};
    case CXType_UInt:
      return {true, plain ? "u32" : "c_uint", ""};
    case CXType_Long:
      return {true, plain ? "i64" : "c_long", ""};
    case CXType_ULong:
      return {true, plain ? "u64" : "c_ulong", ""};
    case CXType_LongLong:
      return {true, "i64", ""};
    case CXType_ULongLong:
      return {true, "u64", ""};
    case CXType_Float:
      return {true, "f32", ""};
    case CXType_Double:
      return {true, "f64", ""};
    default:
      return failure("type " + spelling + " has no C-ABI mapping");
    }
  }

  std::string recordName(CXType canonical, CXType written) const {
    std::string name = takeString(clang_getCursorSpelling(clang_getTypeDeclaration(canonical)));
    if (name.empty()) {
      name = withoutConst(takeString(clang_getTypeSpelling(written)));
    }
    return name;
  }

  // A complete struct is emitted as a `layout(c)` struct; an incomplete one is an opaque handle type.
  MappedType record(CXType canonical, CXType written, bool byValue) {
    const std::string name = recordName(canonical, written);
    if (name.empty()) {
      return failure("anonymous struct type");
    }
    if (clang_Type_getSizeOf(canonical) < 0) {
      if (byValue) {
        return failure("incomplete type " + name + " passed by value");
      }
      // Only a type with a destroy function (--handle) becomes a handle; any other opaque type is an untyped address.
      const bool handle = std::any_of(options.handles.begin(),
                                      options.handles.end(),
                                      [&](const auto &entry) { return entry.first == name; });
      if (!handle) {
        return {true, "c_void", ""};
      }
      module.opaqueTypes.insert(name);
      return {true, name, ""};
    }
    if (module.structs.count(name) == 0) {
      BindgenStruct entry;
      entry.name = name;
      module.structs[name] =
          entry; // registered first so a self-referencing struct does not recurse
      std::string failedBecause;
      struct FieldVisit {
        Extractor *self;
        BindgenStruct *entry;
        std::string *failed;
      } visit{this, &module.structs[name], &failedBecause};
      clang_visitChildren(
          clang_getTypeDeclaration(canonical),
          [](CXCursor field, CXCursor, void *data) {
            auto *state = static_cast<FieldVisit *>(data);
            if (clang_getCursorKind(field) != CXCursor_FieldDecl) {
              return CXChildVisit_Continue;
            }
            const CXType type = clang_getCursorType(field);
            const MappedType mapped = state->self->mapType(type, true, false);
            if (!mapped.ok) {
              *state->failed =
                  "field " + takeString(clang_getCursorSpelling(field)) + ": " + mapped.why;
              return CXChildVisit_Break;
            }
            std::string init = "0";
            if (mapped.text == "bool") {
              init = "false";
            } else if (mapped.text == "f32" || mapped.text == "f64") {
              init = "0.0";
            } else if (state->self->module.structs.count(mapped.text) != 0) {
              init = mapped.text + "{}";
            }
            state->entry->fields.push_back(
                {takeString(clang_getCursorSpelling(field)), mapped.text, init});
            return CXChildVisit_Continue;
          },
          &visit);
      if (!failedBecause.empty()) {
        module.structs.erase(name);
        return failure("struct " + name + " has " + failedBecause);
      }
    }
    return {true, name, ""};
  }

  MappedType mapType(CXType written, bool plain, bool isResult) {
    const CXType canonical = clang_getCanonicalType(written);
    const std::string spelling = takeString(clang_getTypeSpelling(written));
    if (canonical.kind == CXType_Void) {
      return isResult ? MappedType{true, "void", ""} : failure("void parameter");
    }
    if (canonical.kind == CXType_Pointer) {
      const CXType pointee = clang_getPointeeType(canonical);
      const CXType pointeeCanonical = clang_getCanonicalType(pointee);
      if (pointeeCanonical.kind == CXType_Void) {
        return {true, "RawPointer<c_void>", ""};
      }
      if (pointeeCanonical.kind == CXType_FunctionProto ||
          pointeeCanonical.kind == CXType_FunctionNoProto) {
        return failure("function pointer " + spelling);
      }
      // A pointer result is an untyped address (`takeCStr` and `readC` of /std/ffi read what it points to), or the
      // handle that adopts it.
      if (isResult) {
        if (pointeeCanonical.kind == CXType_Record) {
          const MappedType owned = record(pointeeCanonical, pointee, false);
          if (owned.ok && module.opaqueTypes.count(owned.text) != 0) {
            return owned; // a result that is a handle adopts the address (Destroy() calls the destroy function)
          }
        }
        return {true, "RawPointer<c_void>", ""};
      }
      MappedType inner;
      if (pointeeCanonical.kind == CXType_Record) {
        inner = record(pointeeCanonical, pointee, false);
      } else {
        inner = mapType(pointee, plain, false);
      }
      if (!inner.ok) {
        return inner;
      }
      // A pointer to a handle type is passed as the untyped address, as `Destroy()` of the handle does.
      if (module.opaqueTypes.count(inner.text) != 0) {
        return {true, "RawPointer<c_void>", ""};
      }
      return {true, "RawPointer<" + inner.text + ">", ""};
    }
    if (canonical.kind == CXType_Record) {
      return record(canonical, written, true);
    }
    return scalar(canonical, spelling, plain);
  }

  static bool lengthName(std::string name) {
    std::transform(
        name.begin(), name.end(), name.begin(), [](unsigned char c) { return std::tolower(c); });
    return name.find("len") != std::string::npos || name.find("size") != std::string::npos ||
           name == "n" || name == "count" || name == "nbytes";
  }

  // A byte pointer followed by its length is one slice parameter (`c_ptr_len` or `c_ptr_len_int`).
  std::string sliceAlias(CXCursor pointer, CXCursor length) const {
    const CXType pointerType = clang_getCanonicalType(clang_getCursorType(pointer));
    if (pointerType.kind != CXType_Pointer) {
      return "";
    }
    const CXType pointee = clang_getCanonicalType(clang_getPointeeType(pointerType));
    if (pointee.kind != CXType_UChar && pointee.kind != CXType_Void) {
      return "";
    }
    if (!lengthName(takeString(clang_getCursorSpelling(length)))) {
      return "";
    }
    const CXType lengthType = clang_getCursorType(length);
    if (withoutConst(takeString(clang_getTypeSpelling(lengthType))) == "size_t") {
      return "c_ptr_len";
    }
    const CXType lengthCanonical = clang_getCanonicalType(lengthType);
    if (lengthCanonical.kind == CXType_Int || lengthCanonical.kind == CXType_UInt) {
      return "c_ptr_len_int";
    }
    return "";
  }

  void addFunction(CXCursor cursor, const std::string &qualifier = "") {
    const std::string spelled = takeString(clang_getCursorSpelling(cursor));
    const std::string cName = qualifier + spelled;
    const std::string name = stripName(spelled);
    if (!options.onlyNames.empty() && options.onlyNames.count(cName) == 0 &&
        options.onlyNames.count(name) == 0) {
      return;
    }
    BindgenItem item;
    auto skip = [&](const std::string &why) {
      item.kind = BindgenItem::Kind::Skipped;
      item.skipped = {cName, why};
      module.items.push_back(item);
    };
    if (clang_Cursor_isVariadic(cursor) != 0) {
      skip("variadic function");
      return;
    }
    BindgenFunction fn;
    fn.cName = cName;
    fn.name = name;
    const MappedType result = options.cpp ? cppResult(clang_getCursorResultType(cursor))
                                          : mapType(clang_getCursorResultType(cursor), false, true);
    if (!result.ok) {
      skip("result: " + result.why);
      return;
    }
    fn.returnType = result.text;
    const int count = clang_Cursor_getNumArguments(cursor);
    for (int i = 0; i < count; ++i) {
      const CXCursor arg = clang_Cursor_getArgument(cursor, static_cast<unsigned>(i));
      std::string argName = takeString(clang_getCursorSpelling(arg));
      if (argName.empty()) {
        argName = "arg" + std::to_string(i);
      }
      if (!options.cpp && i + 1 < count) {
        const std::string alias =
            sliceAlias(arg, clang_Cursor_getArgument(cursor, static_cast<unsigned>(i + 1)));
        if (!alias.empty()) {
          fn.params.push_back({argName, alias});
          ++i;
          continue;
        }
      }
      const CXType type = clang_getCursorType(arg);
      const CXType canonical = clang_getCanonicalType(type);
      // `const char *` is a borrowed C text.
      if (!options.cpp && canonical.kind == CXType_Pointer) {
        const CXType pointee = clang_getCanonicalType(clang_getPointeeType(canonical));
        if ((pointee.kind == CXType_Char_S || pointee.kind == CXType_Char_U) &&
            clang_isConstQualifiedType(clang_getPointeeType(canonical)) != 0) {
          fn.params.push_back({argName, "c_str"});
          continue;
        }
      }
      const MappedType mapped = options.cpp ? cppParameter(type) : mapType(type, false, false);
      if (!mapped.ok) {
        skip("parameter " + argName + ": " + mapped.why);
        return;
      }
      if (options.cpp &&
          (mapped.text == "StringView" || mapped.text.find("Slice<") != std::string::npos)) {
        skip("parameter " + argName + ": a view parameter needs a class member");
        return;
      }
      fn.params.push_back({argName, mapped.text});
    }
    item.kind = BindgenItem::Kind::Function;
    item.function = fn;
    module.items.push_back(item);
  }

  // ---- C++ ----

  // The Prime type of a C++ type spelled with a plain name (`int`, `unsigned long`, `std::size_t`, ...), or "".
  static std::string cppScalarName(std::string text) {
    for (const char *word : {"const ", "volatile "}) {
      for (size_t at = text.find(word); at != std::string::npos; at = text.find(word)) {
        text.erase(at, std::string(word).size());
      }
    }
    while (!text.empty() && text.back() == ' ') {
      text.pop_back();
    }
    static const std::pair<const char *, const char *> names[] = {{"bool", "bool"},
                                                                  {"char", "i8"},
                                                                  {"signed char", "i8"},
                                                                  {"unsigned char", "u8"},
                                                                  {"short", "i16"},
                                                                  {"unsigned short", "u16"},
                                                                  {"int", "i32"},
                                                                  {"unsigned", "u32"},
                                                                  {"unsigned int", "u32"},
                                                                  {"long", "i64"},
                                                                  {"unsigned long", "u64"},
                                                                  {"long long", "i64"},
                                                                  {"unsigned long long", "u64"},
                                                                  {"float", "f32"},
                                                                  {"double", "f64"},
                                                                  {"size_t", "u64"},
                                                                  {"std::size_t", "u64"},
                                                                  {"int8_t", "i8"},
                                                                  {"int16_t", "i16"},
                                                                  {"int32_t", "i32"},
                                                                  {"int64_t", "i64"},
                                                                  {"uint8_t", "u8"},
                                                                  {"uint16_t", "u16"},
                                                                  {"uint32_t", "u32"},
                                                                  {"uint64_t", "u64"},
                                                                  {"std::int32_t", "i32"},
                                                                  {"std::uint8_t", "u8"}};
    for (const auto &entry : names) {
      if (text == entry.first) {
        return entry.second;
      }
    }
    return "";
  }

  // A parameter of a C++ member: a scalar, `std::string_view` (StringView) or a byte `std::span`.
  MappedType cppParameter(CXType written) {
    const std::string spelling = takeString(clang_getTypeSpelling(written));
    std::string bare = spelling;
    if (bare.rfind("const ", 0) == 0) {
      bare.erase(0, 6);
    }
    if (bare == "std::string_view" || bare == "string_view" || bare == "std::string_view &") {
      return {true, "StringView", ""};
    }
    if (bare.rfind("std::span<", 0) == 0) {
      const bool readOnly = bare.rfind("std::span<const ", 0) == 0;
      const std::string element = bare.substr(readOnly ? 16 : 10);
      if (element.rfind("unsigned char", 0) == 0 || element.rfind("uint8_t", 0) == 0 ||
          element.rfind("std::uint8_t", 0) == 0) {
        return {true, readOnly ? "ReadSlice<u8>" : "WriteSlice<u8>", ""};
      }
      return failure("span of " + element + " (only byte spans cross yet)");
    }
    const CXType canonical = clang_getCanonicalType(written);
    if (canonical.kind == CXType_Pointer || canonical.kind == CXType_Record) {
      return failure("type " + spelling + " has no C++ member mapping");
    }
    const std::string named = cppScalarName(spelling);
    if (!named.empty()) {
      return {true, named, ""};
    }
    return scalar(canonical, spelling, true);
  }

  MappedType cppResult(CXType written) {
    const CXType canonical = clang_getCanonicalType(written);
    if (canonical.kind == CXType_Void) {
      return {true, "void", ""};
    }
    return cppParameter(written);
  }

  static bool cannotThrow(CXCursor cursor) {
    const int spec = clang_getCursorExceptionSpecificationType(cursor);
    return spec == 1 || spec == 4 || spec == 9;
  }

  // Prime names of overloads: the first keeps the name, the next ones are `name_<parameter count>`, then `name_<n>`.
  static std::string
  uniqueName(const std::string &base, size_t parameters, std::set<std::string> &taken) {
    std::string name = base;
    if (taken.count(name) != 0) {
      name = base + "_" + std::to_string(parameters);
    }
    for (size_t n = 2; taken.count(name) != 0; ++n) {
      name = base + "_" + std::to_string(n);
    }
    taken.insert(name);
    return name;
  }

  void addClass(CXCursor cursor, const std::string &qualifier) {
    if (clang_isCursorDefinition(cursor) == 0) {
      return;
    }
    BindgenClass entry;
    entry.name = takeString(clang_getCursorSpelling(cursor));
    entry.cppType = qualifier + entry.name;
    const CXType recordType = clang_getCursorType(cursor);
    const long long sizeBytes = clang_Type_getSizeOf(recordType);
    const long long alignBytes = clang_Type_getAlignOf(recordType);
    if (sizeBytes > 0 && alignBytes > 0 && (alignBytes & (alignBytes - 1)) == 0 &&
        clang_isPODType(recordType) != 0) {
      entry.sizeBytes = sizeBytes;
      entry.alignBytes = alignBytes;
      entry.inlineLayout = true;
    }
    struct Visit {
      Extractor *self;
      BindgenClass *entry;
      std::set<std::string> taken;
      bool hasMembers = false;
    } visit{this, &entry, {}, false};
    clang_visitChildren(
        cursor,
        [](CXCursor member, CXCursor, void *data) {
          auto *state = static_cast<Visit *>(data);
          const CXCursorKind kind = clang_getCursorKind(member);
          if (kind != CXCursor_Constructor && kind != CXCursor_CXXMethod &&
              kind != CXCursor_Destructor) {
            return CXChildVisit_Continue;
          }
          state->hasMembers = true;
          if (clang_getCXXAccessSpecifier(member) != 1 || kind == CXCursor_Destructor ||
              clang_CXXMethod_isDeleted(member) != 0) {
            return CXChildVisit_Continue;
          }
          const std::string spelled = takeString(clang_getCursorSpelling(member));
          BindgenMember out;
          if (kind == CXCursor_Constructor) {
            if (clang_CXXConstructor_isCopyConstructor(member) != 0 ||
                clang_CXXConstructor_isMoveConstructor(member) != 0) {
              return CXChildVisit_Continue;
            }
            out.role = "ctor";
            out.cppName = state->entry->cppType;
            out.returnType = state->entry->name;
          } else {
            if (spelled.rfind("operator", 0) == 0) {
              return CXChildVisit_Continue;
            }
            out.role = clang_CXXMethod_isStatic(member) != 0 ? "static" : "method";
            out.mutating = out.role == "method" && clang_CXXMethod_isConst(member) == 0;
            out.cppName = out.role == "static" ? state->entry->cppType + "::" + spelled : spelled;
            const MappedType result = state->self->cppResult(clang_getCursorResultType(member));
            if (!result.ok) {
              BindgenItem skipped;
              skipped.kind = BindgenItem::Kind::Skipped;
              skipped.skipped = {state->entry->cppType + "::" + spelled, "result: " + result.why};
              state->self->module.items.push_back(skipped);
              return CXChildVisit_Continue;
            }
            out.returnType = result.text;
          }
          out.canThrow = !cannotThrow(member);
          bool ok = true;
          const int count = clang_Cursor_getNumArguments(member);
          for (int i = 0; i < count && ok; ++i) {
            const CXCursor arg = clang_Cursor_getArgument(member, static_cast<unsigned>(i));
            std::string argName = takeString(clang_getCursorSpelling(arg));
            if (argName.empty()) {
              argName = "arg" + std::to_string(i);
            }
            const MappedType mapped = state->self->cppParameter(clang_getCursorType(arg));
            if (!mapped.ok) {
              BindgenItem skipped;
              skipped.kind = BindgenItem::Kind::Skipped;
              skipped.skipped = {state->entry->cppType + "::" + spelled,
                                 "parameter " + argName + ": " + mapped.why};
              state->self->module.items.push_back(skipped);
              ok = false;
              break;
            }
            out.params.push_back({argName, mapped.text});
          }
          if (!ok) {
            return CXChildVisit_Continue;
          }
          const std::string base = out.role == "ctor" ? "create" : state->self->stripName(spelled);
          out.name = uniqueName(base, out.params.size(), state->taken);
          state->entry->members.push_back(std::move(out));
          return CXChildVisit_Continue;
        },
        &visit);
    if (visit.hasMembers) {
      module.classes.push_back(std::move(entry));
    }
  }

  // `ns::f<int>`: the explicit instantiation of a function template the caller asked for.
  void addInstantiation(CXCursor cursor, const std::string &qualifier) {
    const std::string qualified = qualifier + takeString(clang_getCursorSpelling(cursor));
    for (const std::string &request : options.instantiations) {
      const size_t open = request.find('<');
      if (open == std::string::npos || request.back() != '>' ||
          request.substr(0, open) != qualified) {
        continue;
      }
      std::vector<std::string> arguments;
      std::string current;
      int depth = 0;
      for (const char c : request.substr(open + 1, request.size() - open - 2)) {
        if (c == '<') {
          ++depth;
        } else if (c == '>') {
          --depth;
        }
        if (c == ',' && depth == 0) {
          arguments.push_back(current);
          current.clear();
        } else if (c != ' ' || !current.empty()) {
          current.push_back(c);
        }
      }
      arguments.push_back(current);
      std::vector<std::string> parameters;
      clang_visitChildren(
          cursor,
          [](CXCursor child, CXCursor, void *data) {
            if (clang_getCursorKind(child) == CXCursor_TemplateTypeParameter) {
              static_cast<std::vector<std::string> *>(data)->push_back(
                  takeString(clang_getCursorSpelling(child)));
            }
            return CXChildVisit_Continue;
          },
          &parameters);
      auto substitute = [&](std::string text) {
        for (size_t i = 0; i < parameters.size() && i < arguments.size(); ++i) {
          size_t at = 0;
          while ((at = text.find(parameters[i], at)) != std::string::npos) {
            const bool startOk =
                at == 0 ||
                (!std::isalnum(static_cast<unsigned char>(text[at - 1])) && text[at - 1] != '_');
            const size_t end = at + parameters[i].size();
            const bool endOk =
                end >= text.size() ||
                (!std::isalnum(static_cast<unsigned char>(text[end])) && text[end] != '_');
            if (startOk && endOk) {
              text.replace(at, parameters[i].size(), arguments[i]);
              at += arguments[i].size();
            } else {
              at = end;
            }
          }
        }
        return text;
      };
      BindgenFunction fn;
      fn.cName = request;
      std::string base = takeString(clang_getCursorSpelling(cursor));
      for (const std::string &argument : arguments) {
        base += "_";
        for (const char c : argument) {
          base += std::isalnum(static_cast<unsigned char>(c)) != 0 ? c : '_';
        }
      }
      fn.name = base;
      BindgenItem item;
      auto skip = [&](const std::string &why) {
        item.kind = BindgenItem::Kind::Skipped;
        item.skipped = {request, why};
        module.items.push_back(item);
      };
      const CXType resultType = clang_getCursorResultType(cursor);
      const std::string resultText = substitute(takeString(clang_getTypeSpelling(resultType)));
      fn.returnType = resultText == "void" ? "void" : cppScalarName(resultText);
      if (fn.returnType.empty()) {
        skip("result " + resultText + " has no scalar mapping");
        continue;
      }
      bool ok = true;
      std::vector<CXCursor> functionParameters;
      clang_visitChildren(
          cursor,
          [](CXCursor child, CXCursor, void *data) {
            if (clang_getCursorKind(child) == CXCursor_ParmDecl) {
              static_cast<std::vector<CXCursor> *>(data)->push_back(child);
            }
            return CXChildVisit_Continue;
          },
          &functionParameters);
      for (size_t i = 0; i < functionParameters.size(); ++i) {
        const CXCursor arg = functionParameters[i];
        std::string argName = takeString(clang_getCursorSpelling(arg));
        if (argName.empty()) {
          argName = "arg" + std::to_string(i);
        }
        const std::string typeText =
            substitute(takeString(clang_getTypeSpelling(clang_getCursorType(arg))));
        const std::string mapped = cppScalarName(typeText);
        if (mapped.empty()) {
          skip("parameter " + argName + ": " + typeText + " has no scalar mapping");
          ok = false;
          break;
        }
        fn.params.push_back({argName, mapped});
      }
      if (ok) {
        item.kind = BindgenItem::Kind::Function;
        item.function = fn;
        module.items.push_back(item);
      }
    }
  }

  // Walks a C++ scope: namespaces recurse, free functions, classes and requested template instances are collected.
  void walkCpp(CXCursor scope, const std::string &qualifier) {
    struct Visit {
      Extractor *self;
      const std::string *qualifier;
    } visit{this, &qualifier};
    clang_visitChildren(
        scope,
        [](CXCursor cursor, CXCursor, void *data) {
          auto *state = static_cast<Visit *>(data);
          Extractor *self = state->self;
          if (clang_Location_isFromMainFile(clang_getCursorLocation(cursor)) == 0) {
            return CXChildVisit_Continue;
          }
          switch (clang_getCursorKind(cursor)) {
          case CXCursor_Namespace:
            self->walkCpp(cursor,
                          *state->qualifier + takeString(clang_getCursorSpelling(cursor)) + "::");
            break;
          case CXCursor_FunctionDecl:
            self->addFunction(cursor, *state->qualifier);
            break;
          case CXCursor_FunctionTemplate:
            self->addInstantiation(cursor, *state->qualifier);
            break;
          case CXCursor_ClassDecl:
          case CXCursor_StructDecl:
            self->addClass(cursor, *state->qualifier);
            break;
          case CXCursor_MacroDefinition:
            self->addMacro(cursor);
            break;
          case CXCursor_EnumDecl:
            clang_visitChildren(
                cursor,
                [](CXCursor constant, CXCursor, void *inner) {
                  if (clang_getCursorKind(constant) == CXCursor_EnumConstantDecl) {
                    static_cast<Extractor *>(inner)->addConstant(
                        takeString(clang_getCursorSpelling(constant)),
                        clang_getEnumConstantDeclValue(constant));
                  }
                  return CXChildVisit_Continue;
                },
                self);
            break;
          default:
            break;
          }
          return CXChildVisit_Continue;
        },
        &visit);
  }

  void addConstant(const std::string &cName, long long value) {
    if (!options.onlyNames.empty() && options.onlyNames.count(cName) == 0 &&
        options.onlyNames.count(stripName(cName)) == 0) {
      return;
    }
    BindgenItem item;
    item.kind = BindgenItem::Kind::Constant;
    item.constant = {stripName(cName), value};
    module.items.push_back(item);
  }

  // An object-like macro whose body is one integer literal, optionally negated and parenthesized.
  void addMacro(CXCursor cursor) {
    if (clang_Cursor_isMacroFunctionLike(cursor) != 0) {
      return;
    }
    CXToken *tokens = nullptr;
    unsigned count = 0;
    clang_tokenize(unit, clang_getCursorExtent(cursor), &tokens, &count);
    std::vector<std::string> words;
    std::vector<CXTokenKind> kinds;
    for (unsigned i = 1; i < count; ++i) {
      words.push_back(takeString(clang_getTokenSpelling(unit, tokens[i])));
      kinds.push_back(clang_getTokenKind(tokens[i]));
    }
    const std::string name = takeString(clang_getCursorSpelling(cursor));
    if (count > 0) {
      clang_disposeTokens(unit, tokens, count);
    }
    size_t begin = 0;
    size_t end = words.size();
    if (end >= 2 && words[begin] == "(" && words[end - 1] == ")") {
      ++begin;
      --end;
    }
    bool negative = false;
    if (end - begin == 2 && words[begin] == "-") {
      negative = true;
      ++begin;
    }
    if (end - begin != 1 || kinds[begin] != CXToken_Literal ||
        !std::isdigit(static_cast<unsigned char>(words[begin][0]))) {
      return;
    }
    std::string digits = words[begin];
    while (!digits.empty() && std::string("uUlL").find(digits.back()) != std::string::npos) {
      digits.pop_back();
    }
    char *last = nullptr;
    const long long value = std::strtoll(digits.c_str(), &last, 0);
    if (last == nullptr || *last != '\0') {
      return;
    }
    addConstant(name, negative ? -value : value);
  }
};

} // namespace

namespace {

// The system include directories of the host C++ compiler (the part of `clang++ -v` between "#include <...> search
// starts here:" and "End of search list."), which libclang does not know when the tool is not part of a toolchain.
std::vector<std::string> hostCppIncludeArgs() {
  std::vector<std::string> args;
  FILE *pipe = popen("clang++ -x c++ -E -v - < /dev/null 2>&1", "r");
  if (pipe == nullptr) {
    return args;
  }
  std::string output;
  char buffer[512];
  while (fgets(buffer, sizeof buffer, pipe) != nullptr) {
    output += buffer;
  }
  pclose(pipe);
  bool inList = false;
  size_t at = 0;
  while (at < output.size()) {
    size_t end = output.find('\n', at);
    if (end == std::string::npos) {
      end = output.size();
    }
    std::string line = output.substr(at, end - at);
    at = end + 1;
    if (line.find("#include <...> search starts here:") != std::string::npos) {
      inList = true;
    } else if (line.find("End of search list.") != std::string::npos) {
      break;
    } else if (inList && line.size() > 1 && line[0] == ' ') {
      line.erase(0, 1);
      const size_t framework = line.find(" (framework directory)");
      if (framework == std::string::npos) {
        args.push_back("-isystem");
        args.push_back(line);
      }
    }
  }
  return args;
}

} // namespace

bool extractModule(const BindgenOptions &options, BindgenModule &module, std::string &error) {
  CXIndex index = clang_createIndex(0, 0);
  std::vector<std::string> args = options.clangArgs;
  args.insert(args.begin(), options.cpp ? "c++" : "c");
  args.insert(args.begin(), "-x");
  if (options.cpp) {
    for (const std::string &arg : hostCppIncludeArgs()) {
      args.push_back(arg);
    }
  }
  if (!options.stdName.empty()) {
    args.push_back("-std=" + options.stdName);
  }
  std::vector<const char *> raw;
  for (const std::string &arg : args) {
    raw.push_back(arg.c_str());
  }
  CXTranslationUnit unit = clang_parseTranslationUnit(
      index,
      options.header.c_str(),
      raw.data(),
      static_cast<int>(raw.size()),
      nullptr,
      0,
      CXTranslationUnit_DetailedPreprocessingRecord | CXTranslationUnit_SkipFunctionBodies);
  if (unit == nullptr) {
    error = "libclang could not parse " + options.header;
    clang_disposeIndex(index);
    return false;
  }
  bool failed = false;
  for (unsigned i = 0; i < clang_getNumDiagnostics(unit); ++i) {
    void *diagnostic = clang_getDiagnostic(unit, i);
    if (clang_getDiagnosticSeverity(diagnostic) >= 3) {
      error +=
          takeString(clang_formatDiagnostic(diagnostic, clang_defaultDiagnosticDisplayOptions())) +
          "\n";
      failed = true;
    }
    clang_disposeDiagnostic(diagnostic);
  }
  if (!failed && options.cpp) {
    Extractor extractor{options, module, unit};
    extractor.walkCpp(clang_getTranslationUnitCursor(unit), "");
  } else if (!failed) {
    Extractor extractor{options, module, unit};
    clang_visitChildren(
        clang_getTranslationUnitCursor(unit),
        [](CXCursor cursor, CXCursor, void *data) {
          auto *self = static_cast<Extractor *>(data);
          if (clang_Location_isFromMainFile(clang_getCursorLocation(cursor)) == 0) {
            return CXChildVisit_Continue;
          }
          switch (clang_getCursorKind(cursor)) {
          case CXCursor_FunctionDecl:
            self->addFunction(cursor);
            break;
          case CXCursor_MacroDefinition:
            self->addMacro(cursor);
            break;
          case CXCursor_EnumDecl:
            clang_visitChildren(
                cursor,
                [](CXCursor constant, CXCursor, void *inner) {
                  if (clang_getCursorKind(constant) == CXCursor_EnumConstantDecl) {
                    static_cast<Extractor *>(inner)->addConstant(
                        takeString(clang_getCursorSpelling(constant)),
                        clang_getEnumConstantDeclValue(constant));
                  }
                  return CXChildVisit_Continue;
                },
                self);
            break;
          default:
            break;
          }
          return CXChildVisit_Continue;
        },
        &extractor);
  }
  clang_disposeTranslationUnit(unit);
  clang_disposeIndex(index);
  return !failed;
}

} // namespace primec_bindgen
