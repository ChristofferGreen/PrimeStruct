#include "primec/pipeline/RaiseLint.h"

#include <algorithm>
#include <string>

namespace primec {
namespace {

// The "Internal implementation, bridge, or substrate-oriented code" list of docs/CodeExamples.md. A trailing `/` names
// a directory, a `*` ends a file-name prefix; scripts/check_raise_lint_exemptions.py compares this list with the
// document.
constexpr const char *ExemptPatterns[] = {
    "stdlib/std/bench_non_math/",
    "stdlib/std/collections/collections.prime",
    "stdlib/std/collections/experimental_vector.prime",
    "stdlib/std/collections/experimental_map.prime",
    "stdlib/std/collections/experimental_soa_vector.prime",
    "stdlib/std/collections/experimental_soa_vector_conversions.prime",
    "stdlib/std/collections/internal_*",
    "stdlib/std/gfx/experimental.prime",
};

bool endsWith(const std::string &text, const std::string &suffix) {
  return text.size() >= suffix.size() &&
         text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Whether `path` holds the relative pattern `pattern` at a path-segment boundary.
bool matches(const std::string &path, const std::string &pattern) {
  const bool directory = endsWith(pattern, "/");
  const bool prefix = endsWith(pattern, "*");
  const std::string literal = prefix ? pattern.substr(0, pattern.size() - 1) : pattern;
  size_t from = 0;
  while (true) {
    const size_t at = path.find(literal, from);
    if (at == std::string::npos) {
      return false;
    }
    from = at + 1;
    if (at != 0 && path[at - 1] != '/') {
      continue;
    }
    if (directory) {
      return true;
    }
    const size_t after = at + literal.size();
    if (prefix) {
      // The prefix ends the directory part of the file name: nothing after it may be a `/`.
      if (path.find('/', after) == std::string::npos) {
        return true;
      }
    } else if (after == path.size()) {
      return true;
    }
  }
}

} // namespace

bool isRaiseLintExempt(const std::string &path) {
  std::string normalized = path;
  std::replace(normalized.begin(), normalized.end(), '\\', '/');
  return std::any_of(std::begin(ExemptPatterns),
                     std::end(ExemptPatterns),
                     [&](const char *pattern) { return matches(normalized, pattern); });
}

} // namespace primec
