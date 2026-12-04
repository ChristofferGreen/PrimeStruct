#include "TextFilterPipelineInternal.h"
#include "primec/support/Ascii.h"

#include "TextFilterHelpers.h"
#include "TextFilterUnaryRewrites.h"
#include "primec/support/TextFilterPipeline.h"

#include <cctype>
#include <string_view>

namespace primec {
using namespace text_filter;

namespace {

// `array<u8>` is stored as packed bytes: a header (count, capacity) and a byte region, which is the layout of
// `vector<u8>`, so the spelling `array<u8>` names that type (docs/spec/type-system.md). Strings and comments are left
// alone, and so is a longer name that ends in `array<u8>`.
bool aliasPackedByteArrays(const Text &input, Text &aliased) {
  constexpr std::string_view spelling = "array<u8>";
  if (input.find(spelling) == std::string::npos) {
    return false;
  }
  aliased.clear();
  aliased.reserve(input.size());
  bool replaced = false;
  for (size_t index = 0; index < input.size();) {
    const char c = input[index];
    if (c == '"' || c == '\'') {
      const size_t end = skipQuotedForward(input, index);
      const size_t stop = end == std::string::npos ? input.size() : end;
      aliased.append(input.substr(index, stop - index));
      index = stop;
      continue;
    }
    if (c == 'i' && input.compare(index, 7, "import ") == 0 &&
        (index == 0 || input[index - 1] == '\n' || input[index - 1] == ' ' || input[index - 1] == '\t')) {
      // An import line (`import /std/text/*` has a `/*` that is not a comment).
      const size_t newline = input.find('\n', index);
      const size_t stop = newline == std::string::npos ? input.size() : newline;
      aliased.append(input.substr(index, stop - index));
      index = stop;
      continue;
    }
    if (isCommentStart(input, index)) {
      size_t stop = input.size();
      if (input[index + 1] == '/') {
        const size_t newline = input.find('\n', index);
        stop = newline == std::string::npos ? input.size() : newline;
      } else {
        const size_t close = input.find("*/", index + 2);
        stop = close == std::string::npos ? input.size() : close + 2;
      }
      aliased.append(input.substr(index, stop - index));
      index = stop;
      continue;
    }
    if (input.compare(index, spelling.size(), spelling) == 0 &&
        (index == 0 || !(std::isalnum(static_cast<unsigned char>(input[index - 1])) || input[index - 1] == '_' ||
                         input[index - 1] == '/' || input[index - 1] == '.'))) {
      aliased.append("vector<u8>");
      index += spelling.size();
      replaced = true;
      continue;
    }
    aliased.pushCopy(input, index);
    ++index;
  }
  return replaced;
}

} // namespace

bool applyPass(const Text &input,
               Text &output,
               std::string &error,
               const primec::TextFilterOptions &options) {
  if (options.hasFilter("collections")) {
    Text aliased;
    if (aliasPackedByteArrays(input, aliased)) {
      return applyPass(aliased, output, error, options);
    }
  }
  output.clear();
  output.reserve(input.size());
  error.clear();
  if (options.hasFilter("append_operators")) {
    return appendOperatorsTransform(input, output, error);
  }
  const bool enableCollections = options.hasFilter("collections");
  const bool enableOperators = options.hasFilter("operators");
  const bool enableImplicitUtf8 = options.hasFilter("implicit-utf8");
  auto isNonOperandKeyword = [](std::string_view token) -> bool {
    return token == "return" || token == "import" || token == "namespace";
  };
  auto hasNonOperandKeywordBefore = [&](size_t index) -> bool {
    if (index == 0) {
      return false;
    }
    size_t end = index;
    while (end > 0 && std::isspace(static_cast<unsigned char>(input[end - 1]))) {
      --end;
    }
    size_t start = end;
    while (start > 0 && isTokenChar(input[start - 1])) {
      --start;
    }
    if (start == end) {
      return false;
    }
    return isNonOperandKeyword(std::string_view(input.data() + start, end - start));
  };

	  auto rewriteCollectionLiteral = [&](size_t &index) -> bool {
	    if (!enableCollections) {
	      return false;
	    }
	    const std::string publicSoaName = std::string("soa");
	    const std::string names[] = {"array", "vector", publicSoaName};
	    for (const auto &name : names) {
	      const size_t nameLen = name.size();
	      if (index + nameLen > input.size()) {
	        continue;
	      }
	      if (input.compare(index, nameLen, name) != 0) {
	        continue;
	      }
	      if (index > 0 && (isTokenChar(input[index - 1]) || input[index - 1] == '/')) {
	        continue;
	      }
	      if (index + nameLen < input.size() && isTokenChar(input[index + nameLen])) {
	        continue;
	      }
	      if (hasNonOperandKeywordBefore(index)) {
	        continue;
	      }
	      size_t pos = index + nameLen;
	      while (pos < input.size() && std::isspace(static_cast<unsigned char>(input[pos]))) {
	        ++pos;
	      }
	      bool sawTemplateList = false;
	      if (pos < input.size() && input[pos] == '<') {
	        size_t close = findMatchingClose(input, pos, '<', '>');
	        if (close == std::string::npos) {
	          error = "unterminated template list in collection literal";
	          return false;
	        }
	        pos = close + 1;
	        sawTemplateList = true;
	        while (pos < input.size() && std::isspace(static_cast<unsigned char>(input[pos]))) {
	          ++pos;
	        }
	      }
	      if (pos >= input.size() || (input[pos] != '{' && input[pos] != '[')) {
	        continue;
	      }
	      const char openChar = input[pos];
	      const char closeChar = (openChar == '{') ? '}' : ']';
	      if (openChar == '[' && !sawTemplateList) {
	        continue;
	      }
	      size_t closeBrace = findMatchingClose(input, pos, openChar, closeChar);
	      if (closeBrace == std::string::npos) {
	        error = "unterminated collection literal";
	        return false;
	      }
              const Text inner = input.substr(pos + 1, closeBrace - (pos + 1));
              Text filteredInner;
              std::string innerError;
              if (!applyPass(inner, filteredInner, innerError, options)) {
                error = innerError;
                return false;
              }
      output.append(input.substr(index, pos - index));
      output.append("{");
      output.append(filteredInner);
      output.append("}");
      index = closeBrace;
      return true;
    }
    return false;
  };


  auto trySkipImportDirective = [&](size_t &index) -> bool {
    constexpr std::string_view ImportToken = "import";
    if (index + ImportToken.size() <= input.size() &&
        input.compare(index, ImportToken.size(), ImportToken.data()) == 0) {
    } else {
      return false;
    }
    if (index > 0 && (isTokenChar(input[index - 1]) || input[index - 1] == '/')) {
      return false;
    }
    size_t scan = index + ImportToken.size();
    if (scan < input.size() && (isTokenChar(input[scan]) || input[scan] == '/')) {
      if (!(input[scan] == '/' && scan + 1 < input.size() &&
            (input[scan + 1] == '/' || input[scan + 1] == '*'))) {
        return false;
      }
    }
    auto skipWhitespaceAndComments = [&](size_t &pos) -> bool {
      bool advanced = true;
      while (advanced) {
        advanced = false;
        while (pos < input.size() && std::isspace(static_cast<unsigned char>(input[pos]))) {
          ++pos;
          advanced = true;
        }
        if (pos + 1 < input.size() && input[pos] == '/') {
          if (input[pos + 1] == '/') {
            pos += 2;
            while (pos < input.size() && input[pos] != '\n') {
              ++pos;
            }
            advanced = true;
            continue;
          }
          if (input[pos + 1] == '*') {
            size_t end = input.find("*/", pos + 2);
            if (end == std::string::npos) {
              return false;
            }
            pos = end + 2;
            advanced = true;
            continue;
          }
        }
      }
      return true;
    };
    if (!skipWhitespaceAndComments(scan)) {
      return false;
    }
    if (scan >= input.size() || input[scan] != '<') {
      return false;
    }
    size_t pos = scan + 1;
    bool inString = false;
    char quote = '\0';
    while (pos < input.size()) {
      char c = input[pos];
      if (inString) {
        if (c == quote) {
          inString = false;
        }
        ++pos;
        continue;
      }
      if (c == '/' && pos + 1 < input.size()) {
        if (input[pos + 1] == '/') {
          pos += 2;
          while (pos < input.size() && input[pos] != '\n') {
            ++pos;
          }
          continue;
        }
        if (input[pos + 1] == '*') {
          size_t end = input.find("*/", pos + 2);
          if (end == std::string::npos) {
            return false;
          }
          pos = end + 2;
          continue;
        }
      }
      if (c == '"' || c == '\'') {
        inString = true;
        quote = c;
        ++pos;
        continue;
      }
      if (c == '>') {
        ++pos;
        output.append(input.substr(index, pos - index));
        index = pos - 1;
        return true;
      }
      ++pos;
    }
    return false;
  };

  for (size_t i = 0; i < input.size(); ++i) {
    if (trySkipImportDirective(i)) {
      continue;
    }
    if (input[i] == '/' && i + 1 < input.size() && input[i + 1] == '/') {
      size_t end = i + 2;
      while (end < input.size() && input[end] != '\n') {
        ++end;
      }
      output.append(input.substr(i, end - i));
      i = end > 0 ? end - 1 : i;
      continue;
    }

    if (input[i] == '/' && i + 1 < input.size() && input[i + 1] == '*') {
      size_t end = input.find("*/", i + 2);
      if (end == std::string::npos) {
        output.append(input.substr(i));
        break;
      }
      end += 2;
      output.append(input.substr(i, end - i));
      i = end > 0 ? end - 1 : i;
      continue;
    }

    if (input[i] == 'R' && i + 2 < input.size() && input[i + 1] == '"' && input[i + 2] == '(') {
      size_t end = i + 3;
      bool foundTerminator = false;
      while (end + 1 < input.size()) {
        if (input[end] == ')' && input[end + 1] == '"') {
          end += 2;
          foundTerminator = true;
          break;
        }
        ++end;
      }
      if (!foundTerminator) {
        end = input.size();
      }
      size_t suffixStart = end;
      size_t suffixEnd = suffixStart;
      if (foundTerminator && suffixStart < input.size() && isStringSuffixStart(input[suffixStart])) {
        ++suffixEnd;
        while (suffixEnd < input.size() && isStringSuffixBody(input[suffixEnd])) {
          ++suffixEnd;
        }
        output.append(input.substr(i, suffixEnd - i));
        i = suffixEnd > 0 ? suffixEnd - 1 : i;
        continue;
      }
      output.append(input.substr(i, end - i));
      if (foundTerminator && enableImplicitUtf8) {
        output.append("utf8");
      }
      i = end > 0 ? end - 1 : i;
      continue;
    }

    if (input[i] == '"' || input[i] == '\'') {
      char quote = input[i];
      size_t end = i + 1;
      bool foundTerminator = false;
      while (end < input.size()) {
        if (input[end] == '\\' && end + 1 < input.size()) {
          end += 2;
          continue;
        }
        if (input[end] == quote) {
          ++end;
          foundTerminator = true;
          break;
        }
        ++end;
      }
      size_t suffixStart = end;
      size_t suffixEnd = suffixStart;
      if (foundTerminator && suffixStart < input.size() && isStringSuffixStart(input[suffixStart])) {
        ++suffixEnd;
        while (suffixEnd < input.size() && isStringSuffixBody(input[suffixEnd])) {
          ++suffixEnd;
        }
        output.append(input.substr(i, suffixEnd - i));
        i = suffixEnd > 0 ? suffixEnd - 1 : i;
        continue;
      }
      output.append(input.substr(i, end - i));
      if (foundTerminator && enableImplicitUtf8) {
        output.append("utf8");
      }
      i = end > 0 ? end - 1 : i;
      continue;
    }

    if (input[i] == '/' && i + 1 < input.size()) {
      if (input[i + 1] == '/') {
        size_t end = i + 2;
        while (end < input.size() && input[end] != '\n') {
          ++end;
        }
        output.append(input.substr(i, end - i));
        i = end > 0 ? end - 1 : i;
        continue;
      }
      if (input[i + 1] == '*') {
        size_t end = i + 2;
        bool closed = false;
        while (end + 1 < input.size()) {
          if (input[end] == '*' && input[end + 1] == '/') {
            end += 2;
            closed = true;
            break;
          }
          ++end;
        }
        if (!closed) {
          error = "unterminated block comment";
          return false;
        }
        output.append(input.substr(i, end - i));
        i = end > 0 ? end - 1 : i;
        continue;
      }
    }

    if (rewriteCollectionLiteral(i)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }

    if (input[i] == '<' && looksLikeTemplateList(input, i)) {
      size_t close = findMatchingClose(input, i, '<', '>');
      if (close == std::string::npos) {
        error = "unterminated template list";
        return false;
      }
      output.append(input.substr(i, close - i + 1));
      i = close;
      continue;
    }

    if (input[i] == '/' && (i == 0 || isSeparator(input[i - 1]))) {
      size_t leftIndex = i;
      while (leftIndex > 0 && std::isspace(static_cast<unsigned char>(input[leftIndex - 1]))) {
        --leftIndex;
      }
      if (leftIndex == 0 || !isLeftOperandEndChar(input[leftIndex - 1]) ||
          hasNonOperandKeywordBefore(leftIndex)) {
        size_t start = i;
        size_t end = i + 1;
        while (end < input.size() && !isSeparator(input[end])) {
          ++end;
        }
        output.append(input.substr(start, end - start));
        i = end - 1;
        continue;
      }
    }

    if (options.hasFilter("implicit-i32")) {
      bool startsNumber = false;
      if (isDigitChar(input[i]) && (i == 0 || (!isTokenChar(input[i - 1]) && input[i - 1] != '.'))) {
        startsNumber = true;
      } else if (input[i] == '-' && i + 1 < input.size() && isDigitChar(input[i + 1]) &&
                 isUnaryPrefixPosition(input, i)) {
        startsNumber = true;
      }
      if (startsNumber) {
        size_t start = i;
        if (input[i] == '-') {
          ++i;
        }
        size_t digitsStart = i;
        bool isHex = false;
        if (i + 1 < input.size() && input[i] == '0' && (input[i + 1] == 'x' || input[i + 1] == 'X')) {
          isHex = true;
          i += 2;
          digitsStart = i;
          bool sawDigit = false;
          while (i < input.size()) {
            if (isHexDigitChar(input[i])) {
              sawDigit = true;
              ++i;
              continue;
            }
            if (input[i] == '_' && sawDigit && i + 1 < input.size() &&
                isHexDigitChar(input[i + 1])) {
              ++i;
              continue;
            }
            break;
          }
        } else {
          bool sawDigit = false;
          while (i < input.size()) {
            if (isDigitChar(input[i])) {
              sawDigit = true;
              ++i;
              continue;
            }
            if (input[i] == '_' && sawDigit && i + 1 < input.size() && isDigitChar(input[i + 1])) {
              ++i;
              continue;
            }
            break;
          }
        }
        size_t digitsEnd = i;
        bool hasDot = false;
        bool hasExponent = false;
        if (!isHex && i < input.size() && input[i] == '.') {
          hasDot = true;
          ++i;
          while (i < input.size() && isDigitChar(input[i])) {
            ++i;
          }
        }
        if (!isHex && i < input.size() && (input[i] == 'e' || input[i] == 'E')) {
          size_t expPos = i + 1;
          if (expPos < input.size() && (input[expPos] == '+' || input[expPos] == '-')) {
            ++expPos;
          }
          size_t expDigits = expPos;
          while (expPos < input.size() && isDigitChar(input[expPos])) {
            ++expPos;
          }
          if (expPos > expDigits) {
            i = expPos;
            hasExponent = true;
          }
        }
        size_t literalEnd = i;
        if (digitsStart == digitsEnd) {
          output.pushCopy(input, start);
          i = start;
          continue;
        }
        bool hasFloatSuffix = false;
        size_t floatSuffixLen = 0;
        if (literalEnd + 2 < input.size() && input.compare(literalEnd, 3, "f64") == 0) {
          hasFloatSuffix = true;
          floatSuffixLen = 3;
        } else if (literalEnd + 2 < input.size() && input.compare(literalEnd, 3, "f32") == 0) {
          hasFloatSuffix = true;
          floatSuffixLen = 3;
        } else if (literalEnd < input.size() && input[literalEnd] == 'f') {
          hasFloatSuffix = true;
          floatSuffixLen = 1;
        }
        if (hasFloatSuffix) {
          output.append(input.substr(start, (literalEnd + floatSuffixLen) - start));
          i = literalEnd + floatSuffixLen - 1;
          continue;
        }
        if (hasDot || hasExponent) {
          output.append(input.substr(start, literalEnd - start));
          i = literalEnd - 1;
          continue;
        }
        if (literalEnd + 2 < input.size() &&
            (input.compare(literalEnd, 3, "i32") == 0 || input.compare(literalEnd, 3, "i64") == 0 ||
             input.compare(literalEnd, 3, "u64") == 0)) {
          output.append(input.substr(start, literalEnd - start + 3));
          i = literalEnd + 2;
          continue;
        }
        if (literalEnd + 1 < input.size() && input.compare(literalEnd, 2, "u8") == 0 &&
            (literalEnd + 2 >= input.size() ||
             !(std::isalnum(static_cast<unsigned char>(input[literalEnd + 2])) ||
               input[literalEnd + 2] == '_'))) {
          output.append(input.substr(start, literalEnd - start + 2));
          i = literalEnd + 1;
          continue;
        }
        if (literalEnd < input.size()) {
          char next = input[literalEnd];
          if (std::isalpha(static_cast<unsigned char>(next)) || next == '_' || next == '.') {
            output.append(input.substr(start, literalEnd - start));
            i = literalEnd - 1;
            continue;
          }
        }
        output.append(input.substr(start, literalEnd - start));
        output.append("i32");
        output.push_back(ImplicitSuffixMarker);
        i = literalEnd - 1;
        continue;
      }
    }

    if (enableOperators) {
      if (rewriteUnaryIncrement(input, output, i, options)) {
        continue;
      }
      if (rewriteUnaryDecrement(input, output, i, options)) {
        continue;
      }
      if (rewriteUnaryAddressOf(input, output, i, options)) {
        continue;
      }
      if (rewriteUnaryDeref(input, output, i, options)) {
        continue;
      }
      if (rewriteUnaryNot(input, output, i, options)) {
        continue;
      }
      if (rewriteUnaryMinus(input, output, i, options)) {
        continue;
      }
    }

    output.pushCopy(input, i);
  }
  if (enableOperators) {
    Text stage1 = std::move(output);
    if (!rewriteBinaryOperatorsWithPrecedence(stage1, output, error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
