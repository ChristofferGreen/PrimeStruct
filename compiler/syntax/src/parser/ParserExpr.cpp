#include "primec/frontend/Parser.h"
#include "primec/support/Ascii.h"
#include "primec/frontend/TokenClasses.h"
#include "primec/frontend/StringLiteral.h"

#include "ParserHelpers.h"

#include <cctype>
#include <exception>
#include <limits>
#include <utility>

namespace primec {
using namespace parser;

namespace {
bool isControlKeyword(const std::string &name) {
  return name == "if" || name == "else" || name == "loop" || name == "while" || name == "for" ||
         name == "match" || name == "ct_if" || name == "ct_for";
}

bool isLoopFormKeyword(const std::string &name) {
  return name == "loop" || name == "while" || name == "for";
}

bool isSurfaceControlFlowBody(const std::string &name) {
  return name == "if" || name == "match" || name == "ct_if" ||
         isLoopFormKeyword(name);
}

std::string stripNumericSeparators(const std::string &text) {
  if (text.find('_') == std::string::npos) {
    return text;
  }
  std::string cleaned;
  cleaned.reserve(text.size());
  for (char c : text) {
    if (c != '_') {
      cleaned.push_back(c);
    }
  }
  return cleaned;
}

void markBareTypeofTemplateArgAsSymbol(Expr &call) {
  if (call.name() != "typeof" || call.templateArgs().size() != 1 ||
      call.templateArgDetails().size() != 1 ||
      call.templateArgDetails().front().text != call.templateArgs().front()) {
    return;
  }
  std::string ignoredError;
  if (!validateIdentifierText(call.templateArgs().front(), ignoredError)) {
    return;
  }
  call.mutableTemplateArgDetails().front() = TemplateArgument::symbol(call.templateArgs().front());
}
} // namespace

bool Parser::parseExpr(Expr &expr, const std::string &namespacePrefix) {
  SeparatorWhitespaceGuard separatorGuard(*this, false);
  skipComments();
  const Token &startToken = tokens_[pos_];
  const int startLine = startToken.line;
  const int startColumn = startToken.column;

  auto assignSourceIfMissing = [&](Expr &target) {
    if (target.sourceLine == 0 && startLine > 0) {
      target.sourceLine = startLine;
    }
    if (target.sourceColumn == 0 && startColumn > 0) {
      target.sourceColumn = startColumn;
    }
    if (target.sourceName().empty() && !target.name().empty()) {
      target.setSourceName(target.name());
    }
  };

  auto looksLikeArgumentLabel = [&](size_t start, size_t &afterLabel) -> bool {
    if (start >= tokens_.size() || tokens_[start].kind != TokenKind::LBracket) {
      return false;
    }
    size_t scan = start + 1;
    while (scan < tokens_.size() && isIgnorableToken(tokens_[scan].kind)) {
      ++scan;
    }
    if (scan >= tokens_.size() || tokens_[scan].kind != TokenKind::Identifier) {
      return false;
    }
    ++scan;
    while (scan < tokens_.size() && isIgnorableToken(tokens_[scan].kind)) {
      ++scan;
    }
    if (scan >= tokens_.size() || tokens_[scan].kind != TokenKind::RBracket) {
      return false;
    }
    afterLabel = scan + 1;
    return true;
  };
  // After `expr[name]`, a following `[...]` is a second index (`rows[k][j]`) rather than the value of a
  // labeled argument (`f(a [b] [c] x)`) unless that bracket group is itself followed on the same line by
  // a name or `(`: the value forms that start with `[` are `[T] name...` and `[captures](params)`.
  auto isChainedIndexRead = [&](size_t bracketIndex) -> bool {
    if (bracketIndex >= tokens_.size() || tokens_[bracketIndex].kind != TokenKind::LBracket) {
      return false;
    }
    size_t scan = bracketIndex;
    int depth = 0;
    while (scan < tokens_.size()) {
      if (tokens_[scan].kind == TokenKind::LBracket) {
        ++depth;
      } else if (tokens_[scan].kind == TokenKind::RBracket && --depth == 0) {
        break;
      }
      ++scan;
    }
    if (scan >= tokens_.size()) {
      return false;
    }
    const int closeLine = tokens_[scan].line;
    ++scan;
    while (scan < tokens_.size() && isIgnorableToken(tokens_[scan].kind)) {
      ++scan;
    }
    if (scan >= tokens_.size() || tokens_[scan].line != closeLine) {
      return true;
    }
    return tokens_[scan].kind != TokenKind::Identifier && tokens_[scan].kind != TokenKind::LParen;
  };
  auto isPrimitiveBraceType = [&](const std::string &name) -> bool {
    if (name.empty() || name.find('/') != std::string::npos) {
      return false;
    }
    return name == "int" || name == "i32" || name == "i64" || name == "u64" || name == "u8" ||
           name == "i8" || name == "i16" || name == "u16" || name == "u32" || name == "bool" ||
           name == "float" || name == "f32" || name == "f64";
  };
  auto isCollectionBraceType = [&](std::string name) -> bool {
    if (!name.empty() && name.front() == '/') {
      name.erase(name.begin());
    }
    return name == "array" || name == "vector" || name == "map" || name == "soa";
  };
  auto isLikelyTypeBraceConstructor = [&](const Expr &call,
                                          bool hasExplicitTemplateList = false) -> bool {
    if (call.name().empty()) {
      return false;
    }
    if (call.name().find('/') != std::string::npos || !call.templateArgs().empty() ||
        hasExplicitTemplateList) {
      return true;
    }
    return std::isupper(static_cast<unsigned char>(call.name().front())) != 0;
  };
  auto parseBraceConstructor = [&](Expr &call, Expr &out) -> bool {
    call.isBraceConstructor = true;
    if (call.templateArgs().empty() && isPrimitiveBraceType(call.name())) {
      call.mutableTemplateArgs().push_back(call.name());
      call.setName("convert");
    }
    if (tryParseBraceConstructorArgumentList(
            call.mutableArgs(), call.mutableArgNames(), namespacePrefix)) {
      // For empty argument lists in non-collection brace constructors, use block form
      if (call.args().empty() && !isCollectionBraceType(call.name())) {
        Expr block;
        block.setKind(Expr::Kind::Call);
        block.setName("block");
        block.setNamespacePrefix(namespacePrefix);
        block.hasBodyArguments = true;
        // Block has empty body arguments
        call.mutableArgs().push_back(std::move(block));
        call.mutableArgNames().push_back(std::nullopt);
      }
      out = std::move(call);
      return true;
    }
    Expr block;
    block.setKind(Expr::Kind::Call);
    block.setName("block");
    block.setNamespacePrefix(namespacePrefix);
    block.hasBodyArguments = true;
    if (!parseValueBlock(block.mutableBodyArguments(), namespacePrefix)) {
      return false;
    }
    if (isCollectionBraceType(call.name())) {
      call.mutableArgs() = std::move(block.mutableBodyArguments());
      call.mutableArgNames().assign(call.args().size(), std::nullopt);
      out = std::move(call);
      return true;
    }
    call.mutableArgs().push_back(std::move(block));
    call.mutableArgNames().push_back(std::nullopt);
    out = std::move(call);
    return true;
  };
  auto parsePrimary = [&](Expr &out) -> bool {
    if (match(TokenKind::LParen)) {
      expect(TokenKind::LParen, "expected '('");
      Expr inner;
      {
        BareBindingGuard bindingGuard(*this, false);
        if (!parseExpr(inner, namespacePrefix)) {
          return false;
        }
      }
      if (!expect(TokenKind::RParen, "expected ')' to close expression")) {
        return false;
      }
      out = std::move(inner);
      return true;
    }
    if (allowSurfaceSyntax_ && match(TokenKind::Identifier) &&
        (tokens_[pos_].text == "if" || tokens_[pos_].text == "match" ||
         tokens_[pos_].text == "ct_if")) {
      bool parsed = false;
      if (!tryParseIfStatementSugar(out, namespacePrefix, parsed, false)) {
        return false;
      }
      if (parsed) {
        return true;
      }
    }
    if (match(TokenKind::LBracket)) {
      bool parsedLambda = false;
      if (!tryParseLambdaExpr(out, namespacePrefix, parsedLambda)) {
        return false;
      }
      if (parsedLambda) {
        return true;
      }
    }
    if (match(TokenKind::KeywordImport)) {
      return fail("import statements are not expressions");
    }
    if (match(TokenKind::LBracket)) {
      std::vector<Transform> transforms;
      if (!parseTransformList(transforms)) {
        return false;
      }
      const bool bindingTransforms = isBindingTransformList(transforms);
      Token name =
          consume(TokenKind::Identifier,
                  "expected identifier after `[...]`; `[label] value` never constructs a value, "
                  "write variant construction with braces: Type{[variant] value}");
      if (name.kind == TokenKind::End) {
        return false;
      }
      if (allowSurfaceSyntax_ && isLoopFormKeyword(name.text)) {
        bool parsedLoop = false;
        if (!tryParseLoopFormAfterName(out, namespacePrefix, name.text, transforms, parsedLoop)) {
          return false;
        }
        if (parsedLoop) {
          return true;
        }
      }
      std::string nameError;
      if (!validateIdentifierText(name.text, nameError)) {
        if (!isControlKeyword(name.text) || (!match(TokenKind::LParen) && !match(TokenKind::LAngle))) {
          return fail(nameError);
        }
      }
      std::vector<std::string> templateArgs;
      std::vector<TemplateArgument> templateArgDetails;
      bool hasExplicitTemplateList = false;
      if (match(TokenKind::LAngle)) {
        hasExplicitTemplateList = true;
        if (!parseTemplateList(templateArgs, &templateArgDetails)) {
          return false;
        }
      }
      Expr call;
      call.setKind(Expr::Kind::Call);
      call.setName(name.text);
      call.setSourceName(name.text);
      call.setNamespacePrefix(namespacePrefix);
      call.mutableTemplateArgs() = std::move(templateArgs);
      call.mutableTemplateArgDetails() = std::move(templateArgDetails);
      call.mutableTransforms() = std::move(transforms);
      if (match(TokenKind::LParen)) {
        expect(TokenKind::LParen, "expected '(' after identifier");
        if (!parseCallArgumentList(call.mutableArgs(), call.mutableArgNames(), namespacePrefix)) {
          return false;
        }
        if (!validateNamedArgumentOrdering(call.argNames())) {
          return false;
        }
        if (!expect(TokenKind::RParen, "expected ')' to close call")) {
          return false;
        }
        if (match(TokenKind::LBrace)) {
          if (!allowSurfaceSyntax_ && isSurfaceControlFlowBody(call.name())) {
            return fail("control-flow body sugar requires canonical call form");
          }
          call.hasBodyArguments = true;
          if (call.name() == "block") {
            if (!parseValueBlock(call.mutableBodyArguments(), namespacePrefix)) {
              return false;
            }
          } else {
            pickArmListPending_ = call.name() == "pick";
            if (!parseBraceExprList(call.mutableBodyArguments(),
                                    namespacePrefix,
                                    allowSingleBranchIfStatementBlocks_)) {
              return false;
            }
          }
        }
        out = std::move(call);
        return true;
      }
      if (match(TokenKind::LBrace)) {
        if (hasTransformNamed(call.transforms(), "spawn")) {
          return fail("spawn transform is only valid on executions");
        }
        if (!bindingTransforms && (!allowBareBindings_ || isPrimitiveBraceType(call.name()) ||
                                   isCollectionBraceType(call.name()) ||
                                   isLikelyTypeBraceConstructor(call, hasExplicitTemplateList))) {
          return parseBraceConstructor(call, out);
        }
        if (!call.templateArgs().empty()) {
          return fail("template arguments require a call");
        }
        call.isBinding = true;
        if (!parseBindingInitializerList(
                call.mutableArgs(), call.mutableArgNames(), namespacePrefix)) {
          return false;
        }
        if (!finalizeBindingInitializer(call)) {
          return false;
        }
        out = std::move(call);
        return true;
      }
      if (bindingTransforms) {
        if (hasTransformNamed(call.transforms(), "spawn")) {
          return fail("spawn transform is only valid on executions");
        }
        call.isBinding = true;
        out = std::move(call);
        return true;
      }
      return fail("transform-prefixed execution requires arguments");
    }
    if (match(TokenKind::Number)) {
      Token number = consume(TokenKind::Number, "expected number");
      if (number.kind == TokenKind::End) {
        return false;
      }
      out.setNamespacePrefix(namespacePrefix);
      std::string text = number.text;
      int intWidth = 0;
      bool isUnsigned = false;
      size_t suffixLen = 0;
      if (text.size() >= 3 && text.compare(text.size() - 3, 3, "i32") == 0) {
        intWidth = 32;
        isUnsigned = false;
        suffixLen = 3;
      } else if (text.size() >= 3 && text.compare(text.size() - 3, 3, "i64") == 0) {
        intWidth = 64;
        isUnsigned = false;
        suffixLen = 3;
      } else if (text.size() >= 3 && text.compare(text.size() - 3, 3, "u64") == 0) {
        intWidth = 64;
        isUnsigned = true;
        suffixLen = 3;
      } else if (text.size() >= 3 && text.compare(text.size() - 3, 3, "i16") == 0) {
        intWidth = 16;
        isUnsigned = false;
        suffixLen = 3;
      } else if (text.size() >= 3 && text.compare(text.size() - 3, 3, "u16") == 0) {
        intWidth = 16;
        isUnsigned = true;
        suffixLen = 3;
      } else if (text.size() >= 3 && text.compare(text.size() - 3, 3, "u32") == 0) {
        intWidth = 32;
        isUnsigned = true;
        suffixLen = 3;
      } else if (text.size() >= 2 && text.compare(text.size() - 2, 2, "i8") == 0) {
        intWidth = 8;
        isUnsigned = false;
        suffixLen = 2;
      } else if (text.size() >= 2 && text.compare(text.size() - 2, 2, "u8") == 0) {
        intWidth = 8;
        isUnsigned = true;
        suffixLen = 2;
      }
      if (suffixLen == 0) {
        int floatWidth = 32;
        bool isFloat = false;
        bool hasFloatWidthSuffix = false;
        bool hasShortFloatSuffix = false;
        if (text.size() >= 3 && text.compare(text.size() - 3, 3, "f64") == 0) {
          floatWidth = 64;
          isFloat = true;
          hasFloatWidthSuffix = true;
          text = text.substr(0, text.size() - 3);
        } else if (text.size() >= 3 && text.compare(text.size() - 3, 3, "f32") == 0) {
          floatWidth = 32;
          isFloat = true;
          hasFloatWidthSuffix = true;
          text = text.substr(0, text.size() - 3);
        } else if (!text.empty() && text.back() == 'f') {
          floatWidth = 32;
          isFloat = true;
          hasShortFloatSuffix = true;
          text.pop_back();
        } else if (text.find('.') != std::string::npos || text.find('e') != std::string::npos ||
                   text.find('E') != std::string::npos) {
          floatWidth = 32;
          isFloat = true;
        }
        if (!isFloat) {
          return fail(
              "integer literal requires a type suffix (i8, i16, i32, i64, u8, u16, u32 or u64)");
        }
        if (!allowSurfaceSyntax_ && !hasFloatWidthSuffix) {
          return fail("float literal requires f32/f64 suffix in canonical mode");
        }
        text = stripNumericSeparators(text);
        if (!isValidFloatLiteral(text)) {
          return fail("invalid float literal");
        }
        out.setKind(Expr::Kind::FloatLiteral);
        out.setFloatValue(text);
        out.floatWidth = floatWidth;
        // A float written without `f`, `f32` or `f64` takes the type an expected type asks for.
        out.hasImplicitSuffix = !hasFloatWidthSuffix && !hasShortFloatSuffix;
        return true;
      }
      out.setKind(Expr::Kind::Literal);
      text = text.substr(0, text.size() - suffixLen);
      text = stripNumericSeparators(text);
      if (text.empty()) {
        return fail("invalid integer literal");
      }
      bool negative = false;
      size_t start = 0;
      if (text[0] == '-') {
        if (isUnsigned) {
          return fail("invalid integer literal");
        }
        negative = true;
        start = 1;
        if (start >= text.size()) {
          return fail("invalid integer literal");
        }
      }
      int base = 10;
      std::string digits = text.substr(start);
      if (digits.size() >= 2 && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
        base = 16;
        digits = digits.substr(2);
        if (digits.empty()) {
          return fail("invalid integer literal");
        }
        for (char c : digits) {
          if (!isHexDigitChar(c)) {
            return fail("invalid integer literal");
          }
        }
      } else {
        for (char c : digits) {
          if (!std::isdigit(static_cast<unsigned char>(c))) {
            return fail("invalid integer literal");
          }
        }
      }
      out.intWidth = intWidth;
      out.isUnsigned = isUnsigned;
      out.hasImplicitSuffix = number.implicitSuffix && intWidth == 32;
      try {
        if (isUnsigned) {
          unsigned long long value = std::stoull(digits, nullptr, base);
          if (intWidth == 8 && value > 0xFFull) {
            return fail("u8 literal out of range");
          }
          if (intWidth == 16 && value > 0xFFFFull) {
            return fail("u16 literal out of range");
          }
          if (intWidth == 32 && value > 0xFFFFFFFFull) {
            return fail("u32 literal out of range");
          }
          out.setLiteralValue(static_cast<uint64_t>(value));
        } else {
          long long value = 0;
          if (negative) {
            unsigned long long magnitude = std::stoull(digits, nullptr, base);
            const unsigned long long maxMagnitude = (1ULL << 63);
            if (magnitude > maxMagnitude) {
              return fail("integer literal out of range");
            }
            if (magnitude == maxMagnitude) {
              value = std::numeric_limits<long long>::min();
            } else {
              value = -static_cast<long long>(magnitude);
            }
          } else if (out.hasImplicitSuffix) {
            // A plain literal may be wider than i32: the expected-type conversion decides later whether it fits.
            unsigned long long magnitude = 0;
            try {
              magnitude = std::stoull(digits, nullptr, base);
            } catch (const std::out_of_range &) {
              return fail("integer literal out of range");
            }
            if (magnitude >
                static_cast<unsigned long long>(std::numeric_limits<long long>::max())) {
              out.wideLiteral = Expr::WideLiteral::BeyondI64;
            }
            value = static_cast<long long>(magnitude);
          } else {
            value = std::stoll(digits, nullptr, base);
          }
          if (intWidth == 8 || intWidth == 16) {
            const long long low = intWidth == 8 ? -128 : -32768;
            const long long high = intWidth == 8 ? 127 : 32767;
            if (value < low || value > high) {
              return fail(std::string(intWidth == 8 ? "i8" : "i16") + " literal out of range");
            }
          }
          if (intWidth == 32) {
            if (value < std::numeric_limits<int32_t>::min() ||
                value > std::numeric_limits<int32_t>::max()) {
              if (!out.hasImplicitSuffix) {
                return fail("integer literal out of range");
              }
              if (out.wideLiteral == Expr::WideLiteral::None) {
                out.wideLiteral = Expr::WideLiteral::BeyondI32;
              }
            }
          }
          out.setLiteralValue(static_cast<uint64_t>(value));
        }
      } catch (const std::exception &) {
        return fail("invalid integer literal");
      }
      return true;
    }
    if (match(TokenKind::String)) {
      Token text = consume(TokenKind::String, "expected string literal");
      if (text.kind == TokenKind::End) {
        return false;
      }
      if (!allowSurfaceSyntax_) {
        std::string literalText;
        std::string suffix;
        if (!splitStringLiteralToken(text.text, literalText, suffix)) {
          return fail("invalid string literal");
        }
        if (literalText.empty() || literalText.front() != '"') {
          return fail("canonical string literal requires double quotes");
        }
        if (suffix != "utf8" && suffix != "ascii") {
          return fail("canonical string literal requires utf8/ascii suffix");
        }
      }
      std::string normalized;
      std::string parseError;
      if (!normalizeStringLiteralToken(text.text, normalized, parseError)) {
        return fail(parseError);
      }
      if (!allowSurfaceSyntax_ && normalized != text.text) {
        return fail("canonical string literal must use normalized escapes");
      }
      out.setKind(Expr::Kind::StringLiteral);
      out.setNamespacePrefix(namespacePrefix);
      out.setStringValue(std::move(normalized));
      return true;
    }
    if (match(TokenKind::Identifier)) {
      Token name = consume(TokenKind::Identifier, "expected identifier");
      if (name.kind == TokenKind::End) {
        return false;
      }
      if (name.text == "true" || name.text == "false") {
        out.setKind(Expr::Kind::BoolLiteral);
        out.setNamespacePrefix(namespacePrefix);
        out.boolValue = name.text == "true";
        return true;
      }
      if (allowSurfaceSyntax_ && isLoopFormKeyword(name.text)) {
        bool parsedLoop = false;
        const std::vector<Transform> noTransforms;
        if (!tryParseLoopFormAfterName(out, namespacePrefix, name.text, noTransforms, parsedLoop)) {
          return false;
        }
        if (parsedLoop) {
          return true;
        }
      }
      std::string nameError;
      if (!validateIdentifierText(name.text, nameError)) {
        if (!isControlKeyword(name.text) || (!match(TokenKind::LParen) && !match(TokenKind::LAngle))) {
          return fail(nameError);
        }
      }
      std::vector<std::string> templateArgs;
      std::vector<TemplateArgument> templateArgDetails;
      bool hasExplicitTemplateList = false;
      if (match(TokenKind::LAngle)) {
        hasExplicitTemplateList = true;
        if (!parseTemplateList(templateArgs, &templateArgDetails)) {
          return false;
        }
      }
      Expr call;
      call.setKind(Expr::Kind::Call);
      call.setName(name.text);
      call.setSourceName(name.text);
      call.setNamespacePrefix(namespacePrefix);
      call.mutableTemplateArgs() = std::move(templateArgs);
      call.mutableTemplateArgDetails() = std::move(templateArgDetails);
      bool hasCallSyntax = false;
      bool sawParen = false;
      if (match(TokenKind::LParen)) {
        expect(TokenKind::LParen, "expected '(' after identifier");
        hasCallSyntax = true;
        sawParen = true;
        const bool quantifier =
            (name.text == "forall" || name.text == "exists") && pos_ + 1 < tokens_.size() &&
            tokens_[pos_].kind == TokenKind::Identifier &&
            tokens_[pos_ + 1].kind == TokenKind::Identifier && tokens_[pos_ + 1].text == "in";
        if (quantifier) {
          if (!parseQuantifierHeader(call, namespacePrefix)) {
            return false;
          }
        } else if (!parseCallArgumentList(
                       call.mutableArgs(), call.mutableArgNames(), namespacePrefix)) {
          return false;
        }
        if (!validateNamedArgumentOrdering(call.argNames())) {
          return false;
        }
        if (!expect(TokenKind::RParen, "expected ')' to close call")) {
          return false;
        }
      }
      if (match(TokenKind::LBrace)) {
        if (!sawParen) {
          if (!allowBareBindings_ || isPrimitiveBraceType(call.name()) ||
              isCollectionBraceType(call.name()) ||
              isLikelyTypeBraceConstructor(call, hasExplicitTemplateList)) {
            return parseBraceConstructor(call, out);
          } else if (allowBareBindings_) {
            if (!call.templateArgs().empty()) {
              return fail("template arguments require a call");
            }
            call.isBinding = true;
            if (!parseBindingInitializerList(
                    call.mutableArgs(), call.mutableArgNames(), namespacePrefix)) {
              return false;
            }
            if (!finalizeBindingInitializer(call)) {
              return false;
            }
            out = std::move(call);
            return true;
          } else {
            return fail("call body requires parameter list");
          }
        } else {
          if (!allowSurfaceSyntax_ && isSurfaceControlFlowBody(call.name())) {
            return fail("control-flow body sugar requires canonical call form");
          }
          hasCallSyntax = true;
          call.hasBodyArguments = true;
          if (call.name() == "block") {
            if (!parseValueBlock(call.mutableBodyArguments(), namespacePrefix)) {
              return false;
            }
          } else {
            pickArmListPending_ = call.name() == "pick";
            if (!parseBraceExprList(call.mutableBodyArguments(),
                                    namespacePrefix,
                                    allowSingleBranchIfStatementBlocks_)) {
              return false;
            }
          }
        }
      }
      if (hasCallSyntax) {
        out = std::move(call);
        return true;
      }
      if (!call.templateArgs().empty()) {
        if (call.name() == "typeof") {
          markBareTypeofTemplateArgAsSymbol(call);
          out = std::move(call);
          return true;
        }
        return fail("template arguments require a call");
      }
      out.setKind(Expr::Kind::Name);
      out.setName(name.text);
      out.setSourceName(name.text);
      out.setNamespacePrefix(namespacePrefix);
      return true;
    }
    return fail("unexpected token in expression");
  };

  Expr current;
  if (!parsePrimary(current)) {
    return false;
  }
  assignSourceIfMissing(current);

  if (current.isBinding) {
    assignSourceIfMissing(current);
    expr = std::move(current);
    return true;
  }

  auto looksLikeBindingAfterExpr = [&]() -> bool {
    if (!allowBareBindings_) {
      return false;
    }
    if (!match(TokenKind::LBracket)) {
      return false;
    }
    size_t scan = pos_;
    int depth = 0;
    while (scan < tokens_.size()) {
      TokenKind kind = tokens_[scan].kind;
      if (kind == TokenKind::LBracket) {
        ++depth;
      } else if (kind == TokenKind::RBracket) {
        --depth;
        if (depth == 0) {
          ++scan;
          break;
        }
      }
      ++scan;
    }
    if (depth != 0) {
      return false;
    }
    while (scan < tokens_.size() && isIgnorableToken(tokens_[scan].kind)) {
      ++scan;
    }
    if (scan >= tokens_.size() || tokens_[scan].kind != TokenKind::Identifier) {
      return false;
    }
    ++scan;
    while (scan < tokens_.size() && isIgnorableToken(tokens_[scan].kind)) {
      ++scan;
    }
    return scan < tokens_.size() && tokens_[scan].kind == TokenKind::LBrace;
  };

  while (true) {
    // `..` ends an expression: it separates the bounds of a quantifier range (`forall(k in 0..n)`).
    const bool rangeDots = match(TokenKind::Dot) && pos_ + 1 < tokens_.size() &&
                           tokens_[pos_ + 1].kind == TokenKind::Dot;
    if (match(TokenKind::Dot) && !rangeDots) {
      expect(TokenKind::Dot, "expected '.'");
      Token member = consume(TokenKind::Identifier, "expected member identifier");
      if (member.kind == TokenKind::End) {
        return false;
      }
      std::string nameError;
      if (!validateIdentifierText(member.text, nameError)) {
        return fail(nameError);
      }
      std::vector<std::string> templateArgs;
      std::vector<TemplateArgument> templateArgDetails;
      if (match(TokenKind::LAngle)) {
        if (!parseTemplateList(templateArgs, &templateArgDetails)) {
          return false;
        }
      }
      if (match(TokenKind::LParen)) {
        expect(TokenKind::LParen, "expected '(' after member name");
        Expr call;
        call.setKind(Expr::Kind::Call);
        call.setName(member.text);
        call.setSourceName(member.text);
        call.setNamespacePrefix(namespacePrefix);
        call.isMethodCall = true;
        call.sourceIsMethodCall = true;
        call.mutableTemplateArgs() = std::move(templateArgs);
        call.mutableTemplateArgDetails() = std::move(templateArgDetails);
        if (!parseCallArgumentList(call.mutableArgs(), call.mutableArgNames(), namespacePrefix)) {
          return false;
        }
        if (!validateNamedArgumentOrdering(call.argNames())) {
          return false;
        }
        if (!expect(TokenKind::RParen, "expected ')' to close call")) {
          return false;
        }
        call.mutableArgs().insert(call.args().begin(), current);
        call.mutableArgNames().insert(call.argNames().begin(), std::nullopt);
        if (match(TokenKind::LBrace)) {
          call.hasBodyArguments = true;
          pickArmListPending_ = call.name() == "pick";
          if (!parseBraceExprList(call.mutableBodyArguments(),
                                  namespacePrefix,
                                  allowSingleBranchIfStatementBlocks_)) {
            return false;
          }
        }
        current = std::move(call);
        continue;
      }
      if (!templateArgs.empty()) {
        return fail("template arguments require a call");
      }
      Expr access;
      access.setKind(Expr::Kind::Call);
      access.setName(member.text);
      access.setSourceName(member.text);
      access.setNamespacePrefix(namespacePrefix);
      access.isMethodCall = true;
      access.sourceIsMethodCall = true;
      access.isFieldAccess = true;
      access.mutableArgs().push_back(current);
      access.mutableArgNames().push_back(std::nullopt);
      current = std::move(access);
      continue;
    }
    if (match(TokenKind::LBracket)) {
      if (tokens_[pos_].line > startLine) {
        break;
      }
      if (looksLikeBindingAfterExpr()) {
        break;
      }
      if (allowArgumentLabels_) {
        size_t afterLabel = 0;
        if (looksLikeArgumentLabel(pos_, afterLabel)) {
          size_t nextIndex = afterLabel;
          while (nextIndex < tokens_.size() && isIgnorableToken(tokens_[nextIndex].kind)) {
            ++nextIndex;
          }
          if (nextIndex < tokens_.size() && isArgumentLabelValueStart(tokens_[nextIndex].kind) &&
              !isChainedIndexRead(nextIndex)) {
            break;
          }
        }
      }
      if (!allowSurfaceSyntax_) {
        return fail("indexing sugar requires canonical at(value, index)");
      }
      expect(TokenKind::LBracket, "expected '[' after expression");
      Expr indexExpr;
      if (!parseExpr(indexExpr, namespacePrefix)) {
        return false;
      }
      if (!expect(TokenKind::RBracket, "expected ']' after index expression")) {
        return false;
      }
      Expr call;
      call.setKind(Expr::Kind::Call);
      call.setName("at");
      call.setSourceName("at");
      call.setNamespacePrefix(namespacePrefix);
      call.mutableArgs().push_back(current);
      call.mutableArgs().push_back(std::move(indexExpr));
      call.mutableArgNames().resize(call.args().size());
      current = std::move(call);
      if (match(TokenKind::LParen) && tokens_[pos_].line == tokens_[pos_ - 1].line) {
        // `handlers[i](x)`: calling an indexed callable is its `call` method.
        expect(TokenKind::LParen, "expected '('");
        Expr invoke;
        invoke.setKind(Expr::Kind::Call);
        invoke.setName("call");
        invoke.setSourceName("call");
        invoke.setNamespacePrefix(namespacePrefix);
        invoke.isMethodCall = true;
        invoke.sourceIsMethodCall = true;
        if (!parseCallArgumentList(
                invoke.mutableArgs(), invoke.mutableArgNames(), namespacePrefix)) {
          return false;
        }
        if (!validateNamedArgumentOrdering(invoke.argNames())) {
          return false;
        }
        if (!expect(TokenKind::RParen, "expected ')' to close call")) {
          return false;
        }
        invoke.mutableArgs().insert(invoke.args().begin(), current);
        invoke.mutableArgNames().insert(invoke.argNames().begin(), std::nullopt);
        current = std::move(invoke);
      }
      continue;
    }
    if (match(TokenKind::Question)) {
      expect(TokenKind::Question, "expected '?'");
      Expr call;
      call.setKind(Expr::Kind::Call);
      call.setName("try");
      call.setSourceName("try");
      call.setNamespacePrefix(namespacePrefix);
      call.mutableArgs().push_back(current);
      call.mutableArgNames().push_back(std::nullopt);
      current = std::move(call);
      continue;
    }
    break;
  }

  assignSourceIfMissing(current);
  expr = std::move(current);
  return true;
}

bool Parser::parseQuantifierHeader(Expr &call, const std::string &namespacePrefix) {
  Token variable = consume(TokenKind::Identifier, "expected the quantifier variable");
  if (variable.kind == TokenKind::End) {
    return false;
  }
  Token word = consume(TokenKind::Identifier, "expected 'in' after the quantifier variable");
  if (word.kind == TokenKind::End) {
    return false;
  }
  Expr name;
  name.setKind(Expr::Kind::Name);
  name.setName(variable.text);
  name.setNamespacePrefix(namespacePrefix);
  name.sourceLine = variable.line;
  name.sourceColumn = variable.column;
  Expr low;
  Expr high;
  if (!parseExpr(low, namespacePrefix)) {
    return false;
  }
  if (!expect(TokenKind::Dot, "expected '..' between the bounds of a quantifier range") ||
      !expect(TokenKind::Dot, "expected '..' between the bounds of a quantifier range")) {
    return false;
  }
  if (!parseExpr(high, namespacePrefix)) {
    return false;
  }
  call.mutableArgs().push_back(std::move(name));
  call.mutableArgs().push_back(std::move(low));
  call.mutableArgs().push_back(std::move(high));
  call.mutableArgNames().assign(3, std::nullopt);
  return true;
}

} // namespace primec
