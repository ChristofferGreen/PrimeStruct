#include "primec/support/OptionsEffectFlags.h"

#include "primec/support/Ascii.h"

#include <algorithm>

namespace primec {
namespace {

std::vector<std::string> defaultEffectsList() {
  return {"io_out"};
}

// The effect names the VM and native back ends accept (docs/spec/language-core.md, Effects).
const std::vector<std::string> &knownEffectNames() {
  static const std::vector<std::string> names = {"io_out",
                                                 "io_err",
                                                 "heap_alloc",
                                                 "pathspace_notify",
                                                 "pathspace_insert",
                                                 "pathspace_take",
                                                 "pathspace_bind",
                                                 "pathspace_schedule",
                                                 "file_write",
                                                 "file_read",
                                                 "gpu_dispatch",
                                                 "task",
                                                 "net_io",
                                                 "atomic",
                                                 "lock",
                                                 "channel",
                                                 "build_run",
                                                 "ffi"};
  return names;
}

} // namespace

std::vector<std::string> parseDefaultEffects(const std::string &text) {
  std::vector<std::string> effects;
  size_t start = 0;
  auto addUnique = [&](const std::string &name) {
    for (const auto &existing : effects) {
      if (existing == name) {
        return;
      }
    }
    effects.push_back(name);
  };
  while (start <= text.size()) {
    size_t end = text.find(',', start);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string token = trimAscii(text.substr(start, end - start));
    if (!token.empty()) {
      if (token == "default") {
        for (const auto &name : defaultEffectsList()) {
          addUnique(name);
        }
      } else if (token == "none") {
        effects.clear();
      } else {
        addUnique(token);
      }
    }
    if (end == text.size()) {
      break;
    }
    start = end + 1;
  }
  return effects;
}

bool parseAllowEffects(const std::string &text, std::vector<std::string> &out, std::string &error) {
  out.clear();
  size_t start = 0;
  while (start <= text.size()) {
    const size_t comma = text.find(',', start);
    const size_t end = comma == std::string::npos ? text.size() : comma;
    const std::string token = trimAscii(text.substr(start, end - start));
    if (!token.empty() && token != "none") {
      const auto &known = knownEffectNames();
      if (std::find(known.begin(), known.end(), token) == known.end()) {
        error = "unknown effect in --allow-effects: " + token;
        return false;
      }
      if (std::find(out.begin(), out.end(), token) == out.end()) {
        out.push_back(token);
      }
    }
    if (end == text.size()) {
      break;
    }
    start = end + 1;
  }
  return true;
}

bool parseAllowImport(const std::string &text, std::vector<std::string> &out, std::string &error) {
  out.clear();
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find(',', start);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string token = trimAscii(text.substr(start, end - start));
    if (!token.empty() && token != "none") {
      if (token.front() != '/') {
        error = "--allow-import prefixes must be slash paths: " + token;
        return false;
      }
      if (token.size() >= 2 && token.compare(token.size() - 2, 2, "/*") == 0) {
        token.erase(token.size() - 2);
      }
      while (token.size() > 1 && token.back() == '/') {
        token.pop_back();
      }
      if (std::find(out.begin(), out.end(), token) == out.end()) {
        out.push_back(token);
      }
    }
    if (end == text.size()) {
      break;
    }
    start = end + 1;
  }
  return true;
}

} // namespace primec
