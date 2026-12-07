#include "primec/support/TextFilterPipeline.h"

#include "TextFilterTokenTreePasses.h"
#include "primec/frontend/Lexer.h"

#include <utility>

namespace primec {

bool TextFilterPipeline::applyTokenTree(const TokenTree &input,
                                        TokenTree &output,
                                        std::string &error,
                                        const TextFilterOptions &options) const {
  TokenTree inputCopy = input;
  return applyTokenTree(std::move(inputCopy), output, error, options);
}

bool TextFilterPipeline::applyTokenTree(TokenTree &&input,
                                        TokenTree &output,
                                        std::string &error,
                                        const TextFilterOptions &options) const {
  error.clear();
  if (options.enabledFilters.empty() && options.rules.empty() && !options.allowEnvelopeTransforms) {
    output = std::move(input);
    return true;
  }
  return text_filter_detail::applyPerEnvelopeNodes(input.nodes,
                                                   output.nodes,
                                                   error,
                                                   options.enabledFilters,
                                                   options.rules,
                                                   false,
                                                   "",
                                                   "",
                                                   options.enabledFilters);
}

bool TextFilterPipeline::applyToTokenTree(const std::string &input,
                                          TokenTree &output,
                                          std::string &error,
                                          const TextFilterOptions &options) const {
  error.clear();
  TokenTree initialTree;
  {
    Lexer lexer(input);
    const std::vector<Token> rawTokens = lexer.tokenize(LexerOptions{.includeComments = true});
    if (!buildTokenTree(
            rawTokens, initialTree, error, TokenTreeBuildOptions{.tolerateUnclosed = true})) {
      return false;
    }
  }
  return applyTokenTree(std::move(initialTree), output, error, options);
}

bool TextFilterPipeline::apply(const std::string &input,
                               std::string &output,
                               std::string &error,
                               const TextFilterOptions &options) const {
  error.clear();
  if (options.enabledFilters.empty() && options.rules.empty() && !options.allowEnvelopeTransforms) {
    output = input;
    return true;
  }
  TokenTree filteredTree;
  if (!applyToTokenTree(input, filteredTree, error, options)) {
    output = input;
    return false;
  }
  output = formatTokenTree(filteredTree, input);
  return true;
}

} // namespace primec
