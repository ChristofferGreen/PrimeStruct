#include "BindgenModel.h"

#include "ClangCApi.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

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
      // A pointer result is its address as a `u64`: a library interface cannot spell the type of a `RawPointer<T>`
      // result, so the caller builds one with `RawPointer<c_void>{[address] value}`.
      if (isResult) {
        if (pointeeCanonical.kind == CXType_Record) {
          const MappedType owned = record(pointeeCanonical, pointee, false);
          if (owned.ok && module.opaqueTypes.count(owned.text) != 0) {
            return owned; // a result that is a handle adopts the address (Destroy() calls the destroy function)
          }
        }
        return {true, "u64", ""};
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

  void addFunction(CXCursor cursor) {
    const std::string cName = takeString(clang_getCursorSpelling(cursor));
    const std::string name = stripName(cName);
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
    const MappedType result = mapType(clang_getCursorResultType(cursor), false, true);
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
      if (i + 1 < count) {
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
      if (canonical.kind == CXType_Pointer) {
        const CXType pointee = clang_getCanonicalType(clang_getPointeeType(canonical));
        if ((pointee.kind == CXType_Char_S || pointee.kind == CXType_Char_U) &&
            clang_isConstQualifiedType(clang_getPointeeType(canonical)) != 0) {
          fn.params.push_back({argName, "c_str"});
          continue;
        }
      }
      const MappedType mapped = mapType(type, false, false);
      if (!mapped.ok) {
        skip("parameter " + argName + ": " + mapped.why);
        return;
      }
      fn.params.push_back({argName, mapped.text});
    }
    item.kind = BindgenItem::Kind::Function;
    item.function = fn;
    module.items.push_back(item);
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

bool extractModule(const BindgenOptions &options, BindgenModule &module, std::string &error) {
  CXIndex index = clang_createIndex(0, 0);
  std::vector<std::string> args = options.clangArgs;
  args.insert(args.begin(), options.cpp ? "c++" : "c");
  args.insert(args.begin(), "-x");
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
  if (!failed) {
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
