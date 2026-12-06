#pragma once

#include "TrackedText.h"

#include <string>
#include <vector>

namespace primec {

// The text a filter reads and writes: a `std::string` that can also remember where each byte came from.
using Text = text_filter::Text;

struct TextFilterOptions;
struct TextTransformRule;

struct TransformListScan {
  size_t end = std::string::npos;
  std::vector<std::string> textTransforms;
};

struct UnmatchedDelimiter {
  char openChar = '\0';
  size_t offset = 0;
  bool closesLater = false;
};

bool applyPass(const Text &input,
               Text &output,
               std::string &error,
               const TextFilterOptions &options,
               const std::vector<UnmatchedDelimiter> *chunkOpeners = nullptr);

bool rewriteBinaryOperatorsWithPrecedence(
    const Text &input,
    Text &output,
    std::string &error,
    const std::vector<UnmatchedDelimiter> *chunkOpeners = nullptr,
    bool isNested = false);

bool applyPerEnvelope(const Text &input,
                      Text &output,
                      std::string &error,
                      const std::vector<std::string> &filters,
                      const std::vector<TextTransformRule> &rules,
                      bool suppressLeadingOverride,
                      const std::string &baseNamespacePrefix,
                      const std::string &baseDefinitionPrefix,
                      const std::vector<std::string> &baseFilters);

bool isIdentifierStart(char c);
bool isIdentifierBody(char c);
bool isImportWildcardSlashStar(const std::string &input, size_t slashPos);
std::vector<UnmatchedDelimiter>
scanUnmatchedDelimiters(const std::string &input, size_t rangeStart, size_t rangeEnd);
bool isTransformListBoundary(const std::string &input, size_t index);
void skipWhitespaceAndComments(const std::string &input, size_t &pos);
size_t findMatchingCloseWithComments(const std::string &input, size_t openIndex, char openChar, char closeChar);
bool parseIdentifier(const std::string &input, size_t &pos, std::string &out);
bool scanTransformList(const std::string &input, size_t start, TransformListScan &out);
bool scanLambdaEnvelope(const std::string &input, size_t listStart, size_t &listEnd, size_t &envelopeEnd);
bool scanEnvelopeAfterList(const std::string &input, size_t start, size_t &envelopeEnd, std::string &nameOut);
// `lambdasJoinCalls`: a lambda inside call parentheses is part of the call's
// text instead of an envelope of its own (only valid where the lambda body
// takes the same filters as the surrounding text).
size_t
findNextTransformListStart(const std::string &input, size_t start, bool lambdasJoinCalls = false);
bool isCallParenAt(const std::string &input, size_t openIndex);
bool appendOperatorsTransform(const Text &input, Text &output, std::string &error);

} // namespace primec
