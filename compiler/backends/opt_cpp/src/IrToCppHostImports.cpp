#include "IrToCppHostImports.h"

#include "primec/runtime/VmTextHeap.h"
#include "primec/support/Ascii.h"

#include <map>
#include <sstream>
#include <string_view>

namespace primec {
namespace {

bool isCIdentifier(std::string_view name) {
  if (name.empty() || (!isAsciiAlpha(name[0]) && name[0] != '_')) {
    return false;
  }
  for (const char c : name) {
    if (!isAsciiAlpha(c) && !isAsciiDigit(c) && c != '_') {
      return false;
    }
  }
  return true;
}

bool isCppKeywordOrAltToken(std::string_view name) {
  static constexpr std::string_view Keywords[] = {
      "alignas",       "alignof",     "and",
      "and_eq",        "asm",         "auto",
      "bitand",        "bitor",       "bool",
      "break",         "case",        "catch",
      "char",          "char16_t",    "char32_t",
      "char8_t",       "class",       "co_await",
      "co_return",     "co_yield",    "compl",
      "concept",       "const",       "const_cast",
      "consteval",     "constexpr",   "constinit",
      "continue",      "decltype",    "default",
      "delete",        "do",          "double",
      "dynamic_cast",  "else",        "enum",
      "explicit",      "export",      "extern",
      "false",         "float",       "for",
      "friend",        "goto",        "if",
      "inline",        "int",         "long",
      "mutable",       "namespace",   "new",
      "noexcept",      "not",         "not_eq",
      "nullptr",       "operator",    "or",
      "or_eq",         "private",     "protected",
      "public",        "register",    "reinterpret_cast",
      "requires",      "return",      "short",
      "signed",        "sizeof",      "static",
      "static_assert", "static_cast", "struct",
      "switch",        "template",    "this",
      "thread_local",  "throw",       "true",
      "try",           "typedef",     "typeid",
      "typename",      "union",       "unsigned",
      "using",         "virtual",     "void",
      "volatile",      "wchar_t",     "while",
      "xor",           "xor_eq",
  };
  for (const std::string_view keyword : Keywords) {
    if (name == keyword) {
      return true;
    }
  }
  return false;
}

bool isReservedCppRuntimeOrLibcSymbol(std::string_view name) {
  // Entry point plus global C/POSIX symbols and macros exposed by OptCppRuntimeHeaders.
  static constexpr std::string_view Reserved[] = {
      "BUFSIZ",
      "EOF",
      "EXIT_FAILURE",
      "EXIT_SUCCESS",
      "FILENAME_MAX",
      "HUGE_VAL",
      "HUGE_VALF",
      "HUGE_VALL",
      "INFINITY",
      "NAN",
      "NULL",
      "RAND_MAX",
      "SEEK_CUR",
      "SEEK_END",
      "SEEK_SET",
      "_Exit",
      "_exit",
      "abort",
      "abs",
      "access",
      "acos",
      "acosh",
      "alarm",
      "aligned_alloc",
      "asin",
      "asinh",
      "assert",
      "atan",
      "atan2",
      "atanh",
      "atexit",
      "at_quick_exit",
      "atof",
      "atoi",
      "atol",
      "atoll",
      "bsearch",
      "calloc",
      "cbrt",
      "ceil",
      "ceilf",
      "chdir",
      "chmod",
      "chown",
      "clearerr",
      "close",
      "closedir",
      "copysign",
      "cos",
      "cosf",
      "cosh",
      "creat",
      "dirfd",
      "div",
      "dup",
      "dup2",
      "erf",
      "erfc",
      "errno",
      "execl",
      "execle",
      "execlp",
      "execv",
      "execve",
      "execvp",
      "exit",
      "exp",
      "exp2",
      "expf",
      "expm1",
      "fabs",
      "fabsf",
      "fabsl",
      "fchmod",
      "fchown",
      "fclose",
      "fcntl",
      "fdatasync",
      "fdim",
      "fdopendir",
      "feof",
      "ferror",
      "fflush",
      "fgetc",
      "fgetpos",
      "fgets",
      "floor",
      "floorf",
      "fma",
      "fmax",
      "fmin",
      "fmod",
      "fopen",
      "fork",
      "fpclassify",
      "fprintf",
      "fputc",
      "fputs",
      "fread",
      "free",
      "freopen",
      "frexp",
      "fscanf",
      "fseek",
      "fsetpos",
      "fstat",
      "fsync",
      "ftell",
      "ftruncate",
      "fwrite",
      "getc",
      "getchar",
      "getcwd",
      "getegid",
      "getenv",
      "geteuid",
      "getgid",
      "getpid",
      "getppid",
      "getuid",
      "hypot",
      "ilogb",
      "isatty",
      "isfinite",
      "isinf",
      "isnan",
      "isnormal",
      "labs",
      "lchown",
      "ldexp",
      "ldiv",
      "lgamma",
      "link",
      "llabs",
      "lldiv",
      "llround",
      "log",
      "log10",
      "log1p",
      "log2",
      "logb",
      "logf",
      "lround",
      "lseek",
      "lstat",
      "madvise",
      "main",
      "malloc",
      "mblen",
      "mbstowcs",
      "mbtowc",
      "memchr",
      "memcmp",
      "memcpy",
      "memmove",
      "memset",
      "mkdir",
      "mkfifo",
      "mmap",
      "modf",
      "mprotect",
      "msync",
      "munmap",
      "nan",
      "nanf",
      "nanl",
      "nearbyint",
      "offsetof",
      "open",
      "openat",
      "opendir",
      "pause",
      "perror",
      "pipe",
      "pow",
      "powf",
      "pread",
      "printf",
      "pthread_cond_broadcast",
      "pthread_cond_destroy",
      "pthread_cond_init",
      "pthread_cond_signal",
      "pthread_cond_timedwait",
      "pthread_cond_wait",
      "pthread_create",
      "pthread_detach",
      "pthread_equal",
      "pthread_exit",
      "pthread_join",
      "pthread_mutex_destroy",
      "pthread_mutex_init",
      "pthread_mutex_lock",
      "pthread_mutex_trylock",
      "pthread_mutex_unlock",
      "pthread_once",
      "pthread_self",
      "putc",
      "putchar",
      "puts",
      "pwrite",
      "qsort",
      "quick_exit",
      "rand",
      "read",
      "readdir",
      "readlink",
      "realloc",
      "remainder",
      "remove",
      "remquo",
      "rename",
      "rewind",
      "rewinddir",
      "rint",
      "rmdir",
      "round",
      "scalbn",
      "scanf",
      "seekdir",
      "setenv",
      "setbuf",
      "setgid",
      "setuid",
      "setvbuf",
      "shm_open",
      "shm_unlink",
      "signbit",
      "sin",
      "sinf",
      "sinh",
      "sleep",
      "snprintf",
      "sprintf",
      "sqrt",
      "sqrtf",
      "srand",
      "sscanf",
      "stat",
      "stderr",
      "stdin",
      "stdout",
      "strcat",
      "strchr",
      "strcmp",
      "strcoll",
      "strcpy",
      "strcspn",
      "strdup",
      "strerror",
      "strlen",
      "strncat",
      "strncmp",
      "strncpy",
      "strndup",
      "strnlen",
      "strpbrk",
      "strrchr",
      "strspn",
      "strstr",
      "strtod",
      "strtof",
      "strtok",
      "strtol",
      "strtold",
      "strtoll",
      "strtoul",
      "strtoull",
      "strxfrm",
      "symlink",
      "sync",
      "system",
      "tan",
      "tanf",
      "tanh",
      "telldir",
      "tgamma",
      "tmpfile",
      "tmpnam",
      "tolower",
      "toupper",
      "trunc",
      "truncate",
      "umask",
      "ungetc",
      "unlink",
      "unsetenv",
      "usleep",
      "vfprintf",
      "vprintf",
      "vsnprintf",
      "vsprintf",
      "wcstombs",
      "wctomb",
      "write",
  };
  for (const std::string_view symbol : Reserved) {
    if (name == symbol) {
      return true;
    }
  }
  return false;
}

bool isValidCppHostImportName(std::string_view name, std::string &error) {
  if (!isCIdentifier(name)) {
    error = "host function name is not a C identifier, so the C++ backends cannot link it: " +
            std::string(name);
    return false;
  }
  if (isCppKeywordOrAltToken(name)) {
    error =
        "host function name collides with a C++ keyword, so the C++ backends cannot declare it: " +
        std::string(name);
    return false;
  }
  if (isReservedCppRuntimeOrLibcSymbol(name)) {
    error = "host function name collides with a reserved C/POSIX runtime symbol (" +
            std::string(name) + "), so the C++ backends cannot declare it";
    return false;
  }
  return true;
}

std::string signatureOf(const IrHostImport &import) {
  std::string signature = hostCType(import.returnKind, true) != nullptr ? hostCType(import.returnKind, true) : "?";
  signature += "(";
  for (size_t i = 0; i < import.parameters.size(); ++i) {
    const char *type = hostCType(import.parameters[i], false);
    signature += (i == 0 ? "" : ", ");
    signature += type != nullptr ? type : "?";
  }
  signature += ")";
  return signature;
}

} // namespace

const char *hostCType(IrHostValueKind kind, bool isResult) {
  switch (kind) {
  case IrHostValueKind::Void:
    return isResult ? "void" : nullptr;
  case IrHostValueKind::I32:
    return "int32_t";
  case IrHostValueKind::I64:
    return "int64_t";
  case IrHostValueKind::U64:
    return "uint64_t";
  case IrHostValueKind::U8:
    return "uint8_t";
  case IrHostValueKind::Text:
    return "const char *";
  case IrHostValueKind::BytePointer:
    return isResult ? nullptr : "uint8_t *";
  case IrHostValueKind::F32:
    return "float";
  case IrHostValueKind::F64:
    return "double";
  case IrHostValueKind::Bool:
    return "bool";
  case IrHostValueKind::String:
    return isResult ? nullptr : "const char *";
  }
  return nullptr;
}

bool validateHostImportsForCpp(const IrModule &module, std::string &error) {
  return validateHostImportsForCpp(module.hostImports, error);
}

bool validateHostImportsForCpp(const std::vector<IrHostImport> &imports, std::string &error) {
  std::map<std::string, std::string> seen;
  for (const IrHostImport &import : imports) {
    if (!textHostFunctionName(import.name).empty()) {
      continue;  // answered by the generated program's runtime
    }
    if (!isValidCppHostImportName(import.name, error)) {
      return false;
    }
    if (hostCType(import.returnKind, true) == nullptr) {
      error = "host function " + import.name +
              " returns a `string`, which the C++ backends cannot pass; return a `String` instead";
      return false;
    }
    for (const IrHostValueKind parameter : import.parameters) {
      if (hostCType(parameter, false) == nullptr) {
        error = "host function " + import.name + " has a parameter the C++ backends cannot pass";
        return false;
      }
    }
    const std::string signature = signatureOf(import);
    const auto [it, inserted] = seen.emplace(import.name, signature);
    if (!inserted && it->second != signature) {
      error = "host function " + import.name + " is imported with two signatures: " + it->second + " and " + signature;
      return false;
    }
  }
  return true;
}

std::string hostImportDeclarations(const std::vector<IrHostImport> &imports) {
  if (imports.empty()) {
    return "";
  }
  std::ostringstream declarations;
  std::map<std::string, bool> declared;
  std::string ignoredError;
  for (const IrHostImport &import : imports) {
    if (!textHostFunctionName(import.name).empty()) {
      continue;
    }
    if (!isValidCppHostImportName(import.name, ignoredError)) {
      continue;
    }
    const char *returnType = hostCType(import.returnKind, true);
    if (returnType == nullptr) {
      continue;
    }
    bool validParameters = true;
    for (const IrHostValueKind parameter : import.parameters) {
      if (hostCType(parameter, false) == nullptr) {
        validParameters = false;
        break;
      }
    }
    if (!validParameters) {
      continue;
    }
    if (!declared.emplace(import.name, true).second) {
      continue;
    }
    declarations << returnType << " " << import.name << "(";
    for (size_t i = 0; i < import.parameters.size(); ++i) {
      declarations << (i == 0 ? "" : ", ") << hostCType(import.parameters[i], false);
    }
    if (import.parameters.empty()) {
      declarations << "void";
    }
    declarations << ");\n";
  }
  if (declared.empty()) {
    return "";
  }
  return "extern \"C\" {\n" + declarations.str() + "}\n\n";
}

bool hostImportsUseKind(const std::vector<IrHostImport> &imports, IrHostValueKind kind) {
  for (const IrHostImport &import : imports) {
    if (import.returnKind == kind) {
      return true;
    }
    for (const IrHostValueKind parameter : import.parameters) {
      if (parameter == kind) {
        return true;
      }
    }
  }
  return false;
}

} // namespace primec
