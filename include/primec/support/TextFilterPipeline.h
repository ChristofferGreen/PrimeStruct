#pragma once

#include <string>
#include <vector>

#include "primec/frontend/TokenTree.h"

namespace primec {

struct TextTransformRule {
  std::string path;
  bool wildcard = false;
  bool recursive = false;
  std::vector<std::string> transforms;
};

struct TextFilterOptions {
  std::vector<std::string> enabledFilters = {"collections", "operators", "implicit-utf8"};
  std::vector<TextTransformRule> rules;
  bool allowEnvelopeTransforms = true;

  bool hasFilter(const std::string &name) const {
    for (const auto &filter : enabledFilters) {
      if (filter == name) {
        return true;
      }
    }
    return false;
  }
};

class TextFilterPipeline {
public:
  bool apply(const std::string &input,
             std::string &output,
             std::string &error,
             const TextFilterOptions &options = {}) const;

  // Tokenizes `input` once with comments retained, builds a balanced `TokenTree`, and applies the
  // configured `[text(...)]` transforms while preserving original token `Span`s.
  bool applyToTokenTree(const std::string &input,
                        TokenTree &output,
                        std::string &error,
                        const TextFilterOptions &options = {}) const;

  // Applies the configured `[text(...)]` transforms to an existing `TokenTree`.
  bool applyTokenTree(const TokenTree &input,
                      TokenTree &output,
                      std::string &error,
                      const TextFilterOptions &options = {}) const;
  // The same, taking `input` apart as it goes so that the input and output trees are not both alive
  // in full; `input` is left unspecified.
  bool applyTokenTree(TokenTree &&input,
                      TokenTree &output,
                      std::string &error,
                      const TextFilterOptions &options = {}) const;
};

} // namespace primec
