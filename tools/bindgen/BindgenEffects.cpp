#include "BindgenEffects.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace primec_bindgen {

namespace {

std::string trim(const std::string &text) {
  size_t begin = 0;
  while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
    ++begin;
  }
  size_t end = text.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
    --end;
  }
  return text.substr(begin, end - begin);
}

std::string stripComment(const std::string &line) {
  bool inQuotes = false;
  for (size_t i = 0; i < line.size(); ++i) {
    if (line[i] == '"' && (i == 0 || line[i - 1] != '\\')) {
      inQuotes = !inQuotes;
    } else if (line[i] == ';' && !inQuotes) {
      return line.substr(0, i);
    }
  }
  return line;
}

// Reads an LLVM symbol name starting right after '@', handling optional quotes and `\01_` prefix.
std::string parseSymbolName(const std::string &text, size_t atPos, size_t &endPos) {
  std::string raw;
  size_t pos = atPos + 1;
  if (pos < text.size() && text[pos] == '"') {
    ++pos;
    while (pos < text.size() && text[pos] != '"') {
      if (text[pos] == '\\' && pos + 2 < text.size() &&
          std::isxdigit(static_cast<unsigned char>(text[pos + 1])) != 0 &&
          std::isxdigit(static_cast<unsigned char>(text[pos + 2])) != 0) {
        const std::string hex = text.substr(pos + 1, 2);
        const int ch = static_cast<int>(std::strtol(hex.c_str(), nullptr, 16));
        if (ch == 1) {
          // Mach-O literal prefix `\01_`; skip `\01` and an immediately following `_`.
          pos += 3;
          if (pos < text.size() && text[pos] == '_') {
            ++pos;
          }
          continue;
        }
        raw.push_back(static_cast<char>(ch));
        pos += 3;
      } else {
        raw.push_back(text[pos++]);
      }
    }
    if (pos < text.size() && text[pos] == '"') {
      ++pos;
    }
  } else {
    while (pos < text.size()) {
      const char c = text[pos];
      if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.' || c == '$' ||
          c == '-') {
        raw.push_back(c);
        ++pos;
      } else {
        break;
      }
    }
  }
  endPos = pos;
  return raw;
}

std::string normalizeSymbol(const std::string &sym) {
  std::string name = sym;
  // Mach-O adds a leading '_' for quoted `\01_` symbols after stripping `\01`.
  // Only strip if it looks like a Darwin libc symbol with a `$UNIX2003` / `$INODE64` suffix.
  const size_t dollar = name.find('$');
  if (dollar != std::string::npos) {
    name = name.substr(0, dollar);
  }
  if (name.size() > 1 && name[0] == '_' && name[1] != '_' && name.rfind("_Z", 0) != 0) {
    // Only strip Darwin literal `_open` -> `open` when it was not originally a user symbol.
    // Standard LLVM IR on macOS uses `@open`, not `@_open`, except for `\01_foo$UNIX2003`.
    if (dollar != std::string::npos) {
      name = name.substr(1);
    }
  }
  return name;
}

// Extracts the qualified name from simple Itanium C++ mangled symbols (`_ZN...E`).
// Examples: `_ZN6cpplib9liveCountEv` -> `cpplib::liveCount`,
//           `_ZN6cpplib7Counter3addEi` -> `cpplib::Counter::add`,
//           `_ZN6cpplib5twiceIiEET_S1_` -> `cpplib::twice`.
std::string demangleItaniumQualified(const std::string &sym) {
  if (sym.rfind("_ZN", 0) != 0) {
    return "";
  }
  size_t pos = 3;
  // Skip optional cv-qualifiers / ref-qualifiers before nested-name.
  while (pos < sym.size() && (sym[pos] == 'K' || sym[pos] == 'V' || sym[pos] == 'r')) {
    ++pos;
  }
  std::vector<std::string> parts;
  while (pos < sym.size() && sym[pos] != 'E') {
    if (sym[pos] == 'I') {
      // Skip template argument list `<...>`.
      int depth = 1;
      ++pos;
      while (pos < sym.size() && depth > 0) {
        if (sym[pos] == 'I') {
          ++depth;
        } else if (sym[pos] == 'E') {
          --depth;
        }
        ++pos;
      }
      continue;
    }
    if (std::isdigit(static_cast<unsigned char>(sym[pos])) == 0) {
      break;
    }
    size_t len = 0;
    while (pos < sym.size() && std::isdigit(static_cast<unsigned char>(sym[pos])) != 0) {
      len = len * 10 + static_cast<size_t>(sym[pos] - '0');
      ++pos;
    }
    if (len == 0 || pos + len > sym.size()) {
      return "";
    }
    parts.push_back(sym.substr(pos, len));
    pos += len;
  }
  if (parts.empty()) {
    return "";
  }
  std::string out;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i > 0) {
      out += "::";
    }
    out += parts[i];
  }
  return out;
}

// Reads an SSA register name starting at '%' (e.g., `%a.addr`, `%12`).
std::string parseRegister(const std::string &text, size_t pctPos, size_t &endPos) {
  size_t pos = pctPos + 1;
  if (pos < text.size() && text[pos] == '"') {
    ++pos;
    while (pos < text.size() && text[pos] != '"') {
      ++pos;
    }
    if (pos < text.size()) {
      ++pos;
    }
  } else {
    while (pos < text.size()) {
      const char c = text[pos];
      if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.' || c == '-') {
        ++pos;
      } else {
        break;
      }
    }
  }
  endPos = pos;
  return text.substr(pctPos, pos - pctPos);
}

// Returns the leaf effect for known C / C++ runtime / POSIX functions, or empty string if unknown.
std::string classifyKnownLeaf(const std::string &rawName) {
  const std::string name = normalizeSymbol(rawName);
  static const std::unordered_set<std::string> HeapAlloc = {
      "malloc",
      "calloc",
      "realloc",
      "reallocf",
      "aligned_alloc",
      "posix_memalign",
      "valloc",
      "free",
      "strdup",
      "strndup",
      "wcsdup",
      "asprintf",
      "vasprintf",
      "_Znwm",
      "_Znam",
      "_ZdlPv",
      "_ZdaPv",
      "_ZdlPvm",
      "_ZdaPvm",
      "_ZnwmSt11align_val_t",
      "_ZnamSt11align_val_t",
      "_ZdlPvSt11align_val_t",
      "_ZdaPvSt11align_val_t",
      "_ZdlPvmSt11align_val_t",
      "_ZdaPvmSt11align_val_t",
      "_ZnwmRKSt9nothrow_t",
      "_ZnamRKSt9nothrow_t",
      "_ZdlPvRKSt9nothrow_t",
      "_ZdaPvRKSt9nothrow_t",
      "__cxa_allocate_exception",
      "__cxa_free_exception",
  };
  if (HeapAlloc.count(name) != 0) {
    return "heap_alloc";
  }

  static const std::unordered_set<std::string> FileRead = {
      "open",   "openat",  "fopen",   "freopen",  "read",    "pread",    "readv", "fread",  "fgets",
      "fgetc",  "getc",    "fseek",   "fseeko",   "ftell",   "ftello",   "stat",  "lstat",  "fstat",
      "access", "opendir", "readdir", "closedir", "getline", "getdelim", "mmap",  "fclose", "close",
  };
  if (FileRead.count(name) != 0) {
    return "file_read";
  }

  static const std::unordered_set<std::string> FileWrite = {
      "write",
      "pwrite",
      "writev",
      "unlink",
      "unlinkat",
      "rename",
      "mkdir",
      "rmdir",
      "chmod",
      "chown",
      "truncate",
      "ftruncate",
      "creat",
      "symlink",
      "link",
      "fflush",
      "fsync",
  };
  if (FileWrite.count(name) != 0) {
    return "file_write";
  }

  static const std::unordered_set<std::string> IoOut = {
      "printf",
      "vprintf",
      "puts",
      "putchar",
  };
  if (IoOut.count(name) != 0) {
    return "io_out";
  }

  static const std::unordered_set<std::string> IoErr = {
      "perror",
  };
  if (IoErr.count(name) != 0) {
    return "io_err";
  }

  static const std::unordered_set<std::string> NetIo = {
      "socket",   "socketpair",  "connect",      "bind",        "listen",     "accept",
      "accept4",  "send",        "sendto",       "sendmsg",     "recv",       "recvfrom",
      "recvmsg",  "getaddrinfo", "freeaddrinfo", "getnameinfo", "getsockopt", "setsockopt",
      "shutdown", "getpeername", "getsockname",
  };
  if (NetIo.count(name) != 0) {
    return "net_io";
  }

  return "";
}

bool isSafeIntrinsicOrPureLibc(const std::string &rawName) {
  const std::string name = normalizeSymbol(rawName);
  if (name.rfind("llvm.", 0) == 0) {
    // Memory transfer intrinsics are handled separately at the call site.
    if (name.rfind("llvm.memcpy.", 0) == 0 || name.rfind("llvm.memmove.", 0) == 0 ||
        name.rfind("llvm.memset.", 0) == 0) {
      return false;
    }
    return true;
  }
  static const std::unordered_set<std::string> PureLibc = {
      "strlen", "strnlen", "memcmp", "strcmp", "strncmp", "memchr", "strchr", "strrchr", "strstr",
      "abs",    "labs",    "llabs",  "fabs",   "fabsf",   "sqrt",   "sqrtf",  "sin",     "sinf",
      "cos",    "cosf",    "tan",    "tanf",   "floor",   "floorf", "ceil",   "ceilf",   "round",
      "roundf", "trunc",   "truncf", "fma",    "fmaf",    "pow",    "powf",   "exp",     "expf",
      "log",    "logf",    "fmin",   "fminf",  "fmax",    "fmaxf",
  };
  return PureLibc.count(name) != 0;
}

bool isMemoryIntrinsic(const std::string &name) {
  return name.rfind("llvm.memcpy.", 0) == 0 || name.rfind("llvm.memmove.", 0) == 0 ||
         name.rfind("llvm.memset.", 0) == 0;
}

bool isStdioStreamCall(const std::string &rawName) {
  const std::string name = normalizeSymbol(rawName);
  return name == "fwrite" || name == "fprintf" || name == "vfprintf" || name == "fputs" ||
         name == "fputc";
}

// Finds the matching ')' for '(' at `openParen`.
size_t findClosingParen(const std::string &text, size_t openParen) {
  int depth = 0;
  bool inQuotes = false;
  for (size_t i = openParen; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '"' && (i == 0 || text[i - 1] != '\\')) {
      inQuotes = !inQuotes;
    } else if (!inQuotes) {
      if (c == '(') {
        ++depth;
      } else if (c == ')') {
        --depth;
        if (depth == 0) {
          return i;
        }
      }
    }
  }
  return std::string::npos;
}

// Splits a top-level comma-separated argument list inside `(...)`.
std::vector<std::string> splitTopLevelArgs(const std::string &argsText) {
  std::vector<std::string> args;
  int parenDepth = 0;
  int bracketDepth = 0;
  int braceDepth = 0;
  bool inQuotes = false;
  size_t start = 0;
  for (size_t i = 0; i < argsText.size(); ++i) {
    const char c = argsText[i];
    if (c == '"' && (i == 0 || argsText[i - 1] != '\\')) {
      inQuotes = !inQuotes;
    } else if (!inQuotes) {
      if (c == '(') {
        ++parenDepth;
      } else if (c == ')') {
        --parenDepth;
      } else if (c == '[') {
        ++bracketDepth;
      } else if (c == ']') {
        --bracketDepth;
      } else if (c == '{') {
        ++braceDepth;
      } else if (c == '}') {
        --braceDepth;
      } else if (c == ',' && parenDepth == 0 && bracketDepth == 0 && braceDepth == 0) {
        args.push_back(trim(argsText.substr(start, i - start)));
        start = i + 1;
      }
    }
  }
  const std::string tail = trim(argsText.substr(start));
  if (!tail.empty()) {
    args.push_back(tail);
  }
  return args;
}

// Extracts the last `%reg` or `@sym` operand from a single LLVM IR argument string.
std::string extractOperand(const std::string &argText) {
  // Scan backwards for the last %reg or @sym outside quotes.
  size_t best = std::string::npos;
  bool inQuotes = false;
  for (size_t i = 0; i < argText.size(); ++i) {
    if (argText[i] == '"' && (i == 0 || argText[i - 1] != '\\')) {
      inQuotes = !inQuotes;
    } else if (!inQuotes && (argText[i] == '%' || argText[i] == '@')) {
      best = i;
    }
  }
  if (best == std::string::npos) {
    return "";
  }
  size_t endPos = 0;
  if (argText[best] == '%') {
    return parseRegister(argText, best, endPos);
  }
  return "@" + parseSymbolName(argText, best, endPos);
}

std::string classifyStreamOperand(const std::string &op,
                                  const std::unordered_set<std::string> &stdoutPtrs,
                                  const std::unordered_set<std::string> &stderrPtrs) {
  if (op.empty()) {
    return "";
  }
  if (stdoutPtrs.count(op) != 0 || op == "@__stdoutp" || op == "@stdout") {
    return "io_out";
  }
  if (stderrPtrs.count(op) != 0 || op == "@__stderrp" || op == "@stderr") {
    return "io_err";
  }
  return "";
}

// Extracts the destination pointer operand from a `store ...` / `atomicrmw ...` / `cmpxchg ...`
// instruction.
std::string extractStoreDest(const std::string &line) {
  // Standard LLVM IR store syntax:
  //   store [volatile] [atomic] <ty> <val>, <ptr_ty> <ptr>[, align N]
  const size_t comma = line.find(',');
  if (comma == std::string::npos) {
    return "";
  }
  const size_t secondComma = line.find(',', comma + 1);
  const std::string destPart = secondComma == std::string::npos
                                   ? line.substr(comma + 1)
                                   : line.substr(comma + 1, secondComma - comma - 1);
  return extractOperand(destPart);
}

bool containsWord(const std::string &text, const std::string &word) {
  size_t pos = 0;
  while ((pos = text.find(word, pos)) != std::string::npos) {
    const bool leftOk =
        pos == 0 || (std::isalnum(static_cast<unsigned char>(text[pos - 1])) == 0 &&
                     text[pos - 1] != '_' && text[pos - 1] != '.' && text[pos - 1] != '-');
    const size_t end = pos + word.size();
    const bool rightOk =
        end >= text.size() || (std::isalnum(static_cast<unsigned char>(text[end])) == 0 &&
                               text[end] != '_' && text[end] != '.' && text[end] != '-');
    if (leftOk && rightOk) {
      return true;
    }
    pos = end;
  }
  return false;
}

std::string parseAttrGroupId(const std::string &line) {
  size_t hash = line.rfind('#');
  if (hash == std::string::npos) {
    return "";
  }
  size_t end = hash + 1;
  while (end < line.size() && std::isdigit(static_cast<unsigned char>(line[end])) != 0) {
    ++end;
  }
  if (end == hash + 1) {
    return "";
  }
  return line.substr(hash, end - hash);
}

struct FunctionInfo {
  std::set<std::string> directEffects;
  std::set<std::string> callees;
};

struct IrGraph {
  std::map<std::string, FunctionInfo> definitions;
  std::unordered_set<std::string> pureDeclarations;
  std::unordered_map<std::string, std::string> declAttrGroups;
  std::unordered_set<std::string> pureAttrGroups;
};

void parseIrIntoGraph(const std::string &irText, IrGraph &graph) {
  std::istringstream stream(irText);
  std::string rawLine;

  bool inFunction = false;
  std::string currentFn;
  std::unordered_set<std::string> localPtrs;
  std::unordered_set<std::string> stdoutPtrs;
  std::unordered_set<std::string> stderrPtrs;
  int braceDepth = 0;

  while (std::getline(stream, rawLine)) {
    const std::string line = trim(stripComment(rawLine));
    if (line.empty()) {
      continue;
    }

    if (!inFunction) {
      if (line.rfind("attributes #", 0) == 0) {
        const size_t eq = line.find('=');
        if (eq != std::string::npos) {
          const std::string group = trim(line.substr(11, eq - 11));
          const std::string body = line.substr(eq + 1);
          if (body.find("memory(none)") != std::string::npos || containsWord(body, "readnone")) {
            graph.pureAttrGroups.insert(group);
          }
        }
        continue;
      }
      if (line.rfind("declare ", 0) == 0) {
        const size_t at = line.find('@');
        if (at != std::string::npos) {
          size_t endPos = 0;
          const std::string name = parseSymbolName(line, at, endPos);
          if (!name.empty()) {
            const std::string group = parseAttrGroupId(line.substr(endPos));
            if (!group.empty()) {
              graph.declAttrGroups[name] = group;
            }
            if (line.find("memory(none)") != std::string::npos || containsWord(line, "readnone")) {
              graph.pureDeclarations.insert(name);
            }
          }
        }
        continue;
      }
      if (line.rfind("define ", 0) == 0) {
        const size_t at = line.find('@');
        if (at != std::string::npos) {
          size_t endPos = 0;
          currentFn = parseSymbolName(line, at, endPos);
          if (!currentFn.empty()) {
            inFunction = true;
            localPtrs.clear();
            stdoutPtrs.clear();
            stderrPtrs.clear();
            braceDepth = 0;
            for (char c : line) {
              if (c == '{') {
                ++braceDepth;
              } else if (c == '}') {
                --braceDepth;
              }
            }
            graph.definitions.try_emplace(currentFn);
            if (braceDepth == 0 && line.find('{') != std::string::npos) {
              inFunction = false;
              currentFn.clear();
            }
          }
        }
      }
      continue;
    }

    // Track braces to know when the function body ends.
    for (char c : line) {
      if (c == '{') {
        ++braceDepth;
      } else if (c == '}') {
        --braceDepth;
      }
    }

    FunctionInfo &info = graph.definitions[currentFn];

    // Assignment: `%lhs = <rhs>`
    std::string lhs;
    std::string rhs = line;
    if (line[0] == '%') {
      const size_t eq = line.find('=');
      if (eq != std::string::npos) {
        lhs = trim(line.substr(0, eq));
        rhs = trim(line.substr(eq + 1));
      }
    }

    // Track local `alloca` slots and pointer derivations from them.
    if (!lhs.empty()) {
      if (rhs.rfind("alloca ", 0) == 0) {
        localPtrs.insert(lhs);
      } else if (rhs.rfind("getelementptr ", 0) == 0) {
        const size_t comma = rhs.find(',');
        if (comma != std::string::npos) {
          const size_t nextComma = rhs.find(',', comma + 1);
          const std::string basePart = nextComma == std::string::npos
                                           ? rhs.substr(comma + 1)
                                           : rhs.substr(comma + 1, nextComma - comma - 1);
          const std::string base = extractOperand(basePart);
          if (localPtrs.count(base) != 0) {
            localPtrs.insert(lhs);
          } else if (stdoutPtrs.count(base) != 0) {
            stdoutPtrs.insert(lhs);
          } else if (stderrPtrs.count(base) != 0) {
            stderrPtrs.insert(lhs);
          }
        }
      } else if (rhs.rfind("bitcast ", 0) == 0 || rhs.rfind("addrspacecast ", 0) == 0) {
        const std::string base = extractOperand(rhs.substr(0, rhs.find(" to ")));
        if (localPtrs.count(base) != 0) {
          localPtrs.insert(lhs);
        } else if (stdoutPtrs.count(base) != 0) {
          stdoutPtrs.insert(lhs);
        } else if (stderrPtrs.count(base) != 0) {
          stderrPtrs.insert(lhs);
        }
      } else if (rhs.rfind("load ", 0) == 0) {
        if (containsWord(rhs, "volatile")) {
          info.directEffects.insert("global_write");
        }
        const std::string src = extractStoreDest(rhs);
        if (src == "@__stdoutp" || src == "@stdout") {
          stdoutPtrs.insert(lhs);
        } else if (src == "@__stderrp" || src == "@stderr") {
          stderrPtrs.insert(lhs);
        }
      }
    }

    // Stores & atomics
    if (rhs.rfind("store ", 0) == 0 || rhs.rfind("atomicrmw ", 0) == 0 ||
        rhs.rfind("cmpxchg ", 0) == 0) {
      if (containsWord(rhs, "volatile")) {
        info.directEffects.insert("global_write");
      } else {
        std::string dest;
        if (rhs.rfind("store ", 0) == 0) {
          dest = extractStoreDest(rhs);
        } else {
          // atomicrmw <op> <ptr_ty> <ptr>, ... / cmpxchg [weak] <ptr_ty> <ptr>, ...
          const size_t comma = rhs.find(',');
          if (comma != std::string::npos) {
            dest = extractOperand(rhs.substr(0, comma));
          }
        }
        if (dest.empty() || dest[0] == '@' || localPtrs.count(dest) == 0) {
          info.directEffects.insert("global_write");
        }
      }
    }

    // Calls / Invokes
    size_t callPos = std::string::npos;
    if (rhs.rfind("call ", 0) == 0) {
      callPos = 0;
    } else if (rhs.rfind("tail call ", 0) == 0) {
      callPos = 5;
    } else if (rhs.rfind("musttail call ", 0) == 0) {
      callPos = 9;
    } else if (rhs.rfind("notail call ", 0) == 0) {
      callPos = 7;
    } else if (rhs.rfind("invoke ", 0) == 0) {
      callPos = 0;
    }

    if (callPos != std::string::npos) {
      const std::string callTail = rhs.substr(callPos);
      // Inline assembly -> sound ffi fallback.
      if (containsWord(callTail, "asm")) {
        info.directEffects.insert("ffi");
      } else {
        const size_t openParen = callTail.find('(');
        if (openParen != std::string::npos) {
          const std::string beforeParen = trim(callTail.substr(0, openParen));
          const size_t at = beforeParen.rfind('@');
          const size_t pct = beforeParen.rfind('%');
          // Determine whether the callee is a direct @symbol or an indirect %reg / expression.
          const bool hasDirectCallee =
              at != std::string::npos && (pct == std::string::npos || at > pct);
          if (!hasDirectCallee) {
            info.directEffects.insert("ffi");
          } else {
            size_t endPos = 0;
            const std::string callee = parseSymbolName(beforeParen, at, endPos);
            // Make sure `@callee` is actually the callee token at the end of `beforeParen`.
            if (trim(beforeParen.substr(endPos)).empty() && !callee.empty()) {
              const size_t closeParen = findClosingParen(callTail, openParen);
              const std::string argsText =
                  closeParen != std::string::npos
                      ? callTail.substr(openParen + 1, closeParen - openParen - 1)
                      : "";
              const std::vector<std::string> args = splitTopLevelArgs(argsText);

              if (isMemoryIntrinsic(callee)) {
                if (args.empty()) {
                  info.directEffects.insert("global_write");
                } else {
                  const std::string dest = extractOperand(args[0]);
                  if (dest.empty() || dest[0] == '@' || localPtrs.count(dest) == 0) {
                    info.directEffects.insert("global_write");
                  }
                }
              } else if (isStdioStreamCall(callee)) {
                const std::string norm = normalizeSymbol(callee);
                // fwrite(ptr, size, nmemb, stream) -> arg 3
                // fputs(s, stream) / fputc(c, stream) -> arg 1
                // fprintf(stream, fmt, ...) / vfprintf(stream, fmt, ap) -> arg 0
                size_t streamIdx = 0;
                if (norm == "fwrite") {
                  streamIdx = 3;
                } else if (norm == "fputs" || norm == "fputc") {
                  streamIdx = 1;
                }
                std::string streamEffect;
                if (streamIdx < args.size()) {
                  streamEffect = classifyStreamOperand(
                      extractOperand(args[streamIdx]), stdoutPtrs, stderrPtrs);
                }
                info.directEffects.insert(streamEffect.empty() ? "file_write" : streamEffect);
              } else {
                info.callees.insert(callee);
              }
            } else {
              info.directEffects.insert("ffi");
            }
          }
        }
      }
    }

    if (braceDepth <= 0) {
      inFunction = false;
      currentFn.clear();
    }
  }
}

void resolveEffectsGraph(const IrGraph &graph, IrEffectReport &report) {
  std::map<std::string, std::set<std::string>> effects;
  std::map<std::string, std::vector<std::string>> callers;

  for (const auto &entry : graph.definitions) {
    const std::string &fn = entry.first;
    std::set<std::string> &fnEffects = effects[fn];
    fnEffects = entry.second.directEffects;

    for (const std::string &callee : entry.second.callees) {
      if (graph.definitions.count(callee) != 0) {
        callers[callee].push_back(fn);
        continue;
      }
      const std::string leaf = classifyKnownLeaf(callee);
      if (!leaf.empty()) {
        fnEffects.insert(leaf);
        continue;
      }
      if (isSafeIntrinsicOrPureLibc(callee) || graph.pureDeclarations.count(callee) != 0) {
        continue;
      }
      if (auto grpIt = graph.declAttrGroups.find(callee);
          grpIt != graph.declAttrGroups.end() && graph.pureAttrGroups.count(grpIt->second) != 0) {
        continue;
      }
      // Unknown external / opaque call: sound fallback.
      fnEffects.insert("ffi");
    }
  }

  // Worklist fixpoint propagation over the call graph.
  std::queue<std::string> worklist;
  std::unordered_set<std::string> queued;
  for (const auto &entry : graph.definitions) {
    if (!effects[entry.first].empty()) {
      worklist.push(entry.first);
      queued.insert(entry.first);
    }
  }

  while (!worklist.empty()) {
    const std::string callee = worklist.front();
    worklist.pop();
    queued.erase(callee);

    const auto &calleeEffects = effects[callee];
    auto callersIt = callers.find(callee);
    if (callersIt == callers.end()) {
      continue;
    }
    for (const std::string &caller : callersIt->second) {
      auto &callerEffects = effects[caller];
      const size_t before = callerEffects.size();
      callerEffects.insert(calleeEffects.begin(), calleeEffects.end());
      if (callerEffects.size() > before && queued.insert(caller).second) {
        worklist.push(caller);
      }
    }
  }

  // Populate lookup map with exact symbol names, normalized names, and demangled C++ names.
  for (const auto &entry : effects) {
    report.effectsByName[entry.first] = entry.second;
    const std::string norm = normalizeSymbol(entry.first);
    if (norm != entry.first) {
      report.effectsByName.try_emplace(norm, entry.second);
    }
    const std::string demangled = demangleItaniumQualified(entry.first);
    if (!demangled.empty()) {
      report.effectsByName.try_emplace(demangled, entry.second);
    }
  }
}

std::string formatEffects(const std::set<std::string> &effects) {
  if (effects.empty()) {
    return "none";
  }
  std::string out;
  for (const std::string &eff : effects) {
    if (!out.empty()) {
      out += ", ";
    }
    out += eff;
  }
  return out;
}

std::set<std::string> parseEffectList(const std::string &text) {
  std::set<std::string> result;
  size_t start = 0;
  while (start < text.size()) {
    const size_t comma = text.find(',', start);
    const std::string item =
        trim(comma == std::string::npos ? text.substr(start) : text.substr(start, comma - start));
    if (!item.empty() && item != "none") {
      result.insert(item);
    }
    if (comma == std::string::npos) {
      break;
    }
    start = comma + 1;
  }
  return result;
}

bool isCppSourcePath(const std::string &path) {
  const std::string ext = std::filesystem::path(path).extension().string();
  return ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".C" || ext == ".hpp";
}

std::string shellQuote(const std::string &arg) {
  std::string out = "'";
  for (char c : arg) {
    if (c == '\'') {
      out += "'\\''";
    } else {
      out.push_back(c);
    }
  }
  out.push_back('\'');
  return out;
}

int runCommand(const std::string &command) {
  const int status = std::system(command.c_str());
#if !defined(_WIN32)
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  return status;
#endif
}

std::string readWholeFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

} // namespace

const std::set<std::string> *IrEffectReport::find(const std::string &name) const {
  auto it = effectsByName.find(name);
  if (it != effectsByName.end()) {
    return &it->second;
  }
  const std::string norm = normalizeSymbol(name);
  it = effectsByName.find(norm);
  if (it != effectsByName.end()) {
    return &it->second;
  }
  return nullptr;
}

bool analyzeLlvmIrText(const std::string &irText, IrEffectReport &report) {
  IrGraph graph;
  parseIrIntoGraph(irText, graph);
  resolveEffectsGraph(graph, report);
  return true;
}

bool analyzeSourcesEffects(const BindgenOptions &options,
                           IrEffectReport &report,
                           std::string &error) {
  if (options.sources.empty()) {
    error = "effect inference/verification requires at least one --source file\n";
    return false;
  }

  std::error_code ec;
  const std::filesystem::path tempDir =
      std::filesystem::temp_directory_path(ec) / ("primec_bindgen_ir_" + std::to_string(
#if !defined(_WIN32)
                                                                             ::getpid()
#else
                                                                             0
#endif
                                                                                 ));
  std::filesystem::create_directories(tempDir, ec);
  if (ec) {
    error = "cannot create temporary directory for LLVM IR: " + ec.message() + "\n";
    return false;
  }

  IrGraph graph;
  for (size_t i = 0; i < options.sources.size(); ++i) {
    const std::string &source = options.sources[i];
    if (!std::filesystem::exists(source, ec)) {
      std::filesystem::remove_all(tempDir, ec);
      error = "source file not found for effect analysis: " + source + "\n";
      return false;
    }

    const bool useCpp = options.cpp || isCppSourcePath(source);
    const std::filesystem::path irPath = tempDir / ("unit_" + std::to_string(i) + ".ll");
    const std::filesystem::path errPath = tempDir / ("unit_" + std::to_string(i) + ".err");

    std::string cmd = useCpp ? "clang++" : "clang";
    cmd += " -S -emit-llvm -O0 -fno-discard-value-names";
    if (!options.stdName.empty()) {
      cmd += " -std=" + shellQuote(options.stdName);
    }
    const std::string headerDir = std::filesystem::path(options.header).parent_path().string();
    if (!headerDir.empty()) {
      cmd += " -I" + shellQuote(headerDir);
    }
    for (const std::string &arg : options.clangArgs) {
      cmd += " " + shellQuote(arg);
    }
    cmd += " " + shellQuote(source) + " -o " + shellQuote(irPath.string()) + " 2> " +
           shellQuote(errPath.string());

    if (runCommand(cmd) != 0) {
      const std::string clangErr = readWholeFile(errPath.string());
      std::filesystem::remove_all(tempDir, ec);
      error = "failed to emit LLVM IR for " + source + ":\n" + clangErr;
      return false;
    }

    const std::string irText = readWholeFile(irPath.string());
    parseIrIntoGraph(irText, graph);
  }

  std::filesystem::remove_all(tempDir, ec);
  resolveEffectsGraph(graph, report);
  return true;
}

bool applyAndVerifyEffects(BindgenOptions &options,
                           const BindgenModule &module,
                           const IrEffectReport &report,
                           std::string &error) {
  std::ostringstream problems;

  auto findEffects = [&](const std::string &primary,
                         const std::string &secondary) -> const std::set<std::string> * {
    if (const auto *res = report.find(primary)) {
      return res;
    }
    if (!secondary.empty()) {
      return report.find(secondary);
    }
    return nullptr;
  };

  for (const BindgenItem &item : module.items) {
    if (item.kind != BindgenItem::Kind::Function) {
      continue;
    }
    const BindgenFunction &fn = item.function;
    const std::set<std::string> *inferred = findEffects(fn.cName, fn.name);

    const bool claimedPure =
        options.pureNames.count(fn.cName) != 0 || options.pureNames.count(fn.name) != 0;
    auto effIt = options.effects.find(fn.name);
    if (effIt == options.effects.end()) {
      effIt = options.effects.find(fn.cName);
    }
    const bool hasExplicitEffects = effIt != options.effects.end();

    if (options.verifyEffects) {
      if (claimedPure) {
        if (inferred == nullptr) {
          problems << "effect verification failed for " << fn.cName
                   << ": claimed pure, but no definition was found in analyzed sources (sound "
                      "fallback: ffi)\n";
        } else if (!inferred->empty()) {
          problems << "effect verification failed for " << fn.cName
                   << ": claimed pure, but LLVM IR analysis inferred effects("
                   << formatEffects(*inferred) << ")\n";
        }
      } else if (hasExplicitEffects) {
        const std::set<std::string> declared = parseEffectList(effIt->second);
        if (inferred == nullptr) {
          if (declared.count("ffi") == 0) {
            problems << "effect verification failed for " << fn.cName << ": declared effects("
                     << formatEffects(declared)
                     << "), but no definition was found in analyzed sources (sound fallback: "
                        "ffi)\n";
          }
        } else {
          std::set<std::string> missing;
          for (const std::string &eff : *inferred) {
            if (declared.count(eff) == 0) {
              missing.insert(eff);
            }
          }
          if (!missing.empty()) {
            problems << "effect verification failed for " << fn.cName << ": declared effects("
                     << formatEffects(declared) << "), but LLVM IR analysis inferred effects("
                     << formatEffects(*inferred) << ") (missing: " << formatEffects(missing)
                     << ")\n";
          }
        }
      }
    }

    if (options.inferEffects && !claimedPure && !hasExplicitEffects) {
      if (inferred == nullptr) {
        // Sound fallback for opaque / external declarations without IR definitions.
        options.effects[fn.cName] = "ffi";
      } else if (inferred->empty()) {
        options.pureNames.insert(fn.cName);
      } else {
        options.effects[fn.cName] = formatEffects(*inferred);
      }
    }
  }

  for (const BindgenClass &cls : module.classes) {
    for (const BindgenMember &member : cls.members) {
      if (member.role == "ctor") {
        continue;
      }
      const std::string qualified = cls.cppType + "::" + member.cppName;
      const std::set<std::string> *inferred = findEffects(qualified, member.name);
      auto effIt = options.effects.find(member.name);
      const bool hasExplicit = effIt != options.effects.end();
      const bool claimedPure =
          options.pureNames.count(member.name) != 0 || options.pureNames.count(qualified) != 0;

      if (options.verifyEffects && inferred != nullptr) {
        if (claimedPure && !inferred->empty()) {
          problems << "effect verification failed for " << qualified
                   << ": claimed pure, but LLVM IR analysis inferred effects("
                   << formatEffects(*inferred) << ")\n";
        } else if (hasExplicit) {
          const std::set<std::string> declared = parseEffectList(effIt->second);
          std::set<std::string> missing;
          for (const std::string &eff : *inferred) {
            if (declared.count(eff) == 0) {
              missing.insert(eff);
            }
          }
          if (!missing.empty()) {
            problems << "effect verification failed for " << qualified << ": declared effects("
                     << formatEffects(declared) << "), but LLVM IR analysis inferred effects("
                     << formatEffects(*inferred) << ") (missing: " << formatEffects(missing)
                     << ")\n";
          }
        }
      }

      if (options.inferEffects && !hasExplicit && !claimedPure) {
        if (inferred == nullptr) {
          options.effects[member.name] = "ffi";
        } else if (inferred->empty()) {
          options.effects[member.name] = "none";
        } else {
          options.effects[member.name] = formatEffects(*inferred);
        }
      }
    }
  }

  const std::string errText = problems.str();
  if (!errText.empty()) {
    error = errText;
    return false;
  }
  return true;
}

} // namespace primec_bindgen
