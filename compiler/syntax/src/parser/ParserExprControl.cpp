#include "primec/frontend/Parser.h"
#include "primec/frontend/TokenClasses.h"

#include "ParserHelpers.h"

#include <utility>

namespace primec {
using namespace parser;

namespace {
} // namespace

bool Parser::tryParseIfStatementSugar(Expr &out,
                                      const std::string &namespacePrefix,
                                      bool &parsed,
                                      bool allowSingleBranchIfStatement) {
  parsed = false;
  if (!match(TokenKind::Identifier)) {
    return true;
  }
  const std::string keyword = tokens_[pos_].text;
  if (keyword != "if" && keyword != "match" && keyword != "ct_if") {
    return true;
  }
  size_t savedPos = pos_;
  Token name = consume(TokenKind::Identifier, "expected statement");
  if (name.kind == TokenKind::End) {
    return false;
  }
  if (!match(TokenKind::LParen)) {
    pos_ = savedPos;
    return true;
  }
  expect(TokenKind::LParen, "expected '(' after " + keyword);
  if (match(TokenKind::LBracket)) {
    size_t scan = pos_ + 1;
    while (scan < tokens_.size() && isIgnorableToken(tokens_[scan].kind)) {
      ++scan;
    }
    if (scan < tokens_.size() && tokens_[scan].kind == TokenKind::Identifier) {
      ++scan;
      while (scan < tokens_.size() && isIgnorableToken(tokens_[scan].kind)) {
        ++scan;
      }
      if (scan < tokens_.size() && tokens_[scan].kind == TokenKind::RBracket) {
        pos_ = savedPos;
        return true;
      }
    }
  }
  Expr condition;
  {
    BareBindingGuard bindingGuard(*this, false);
    if (!parseExpr(condition, namespacePrefix)) {
      return false;
    }
  }
  if (!match(TokenKind::RParen)) {
    pos_ = savedPos;
    return true;
  }
  expect(TokenKind::RParen, "expected ')' after " + keyword + " condition");
  if (!match(TokenKind::LBrace)) {
    pos_ = savedPos;
    return true;
  }
  std::vector<Expr> thenBody;
  {
    BraceListGuard braceGuard(*this, true, true);
    if (!parseBraceExprList(thenBody, namespacePrefix, true)) {
      return false;
    }
  }
  std::vector<Expr> elseBody;
  if (match(TokenKind::Identifier) && tokens_[pos_].text == "else") {
    consume(TokenKind::Identifier, "expected 'else'");
    {
      BraceListGuard braceGuard(*this, true, true);
      if (!parseBraceExprList(elseBody, namespacePrefix, true)) {
        return false;
      }
    }
  } else {
    if (keyword == "if" && allowSingleBranchIfStatement) {
      elseBody.clear();
    } else if (keyword == "if") {
      return fail("single-branch if is only allowed in statement position");
    } else {
      return fail(keyword + " statement requires else block");
    }
  }
  Expr thenCall;
  thenCall.setKind(Expr::Kind::Call);
  thenCall.setName("then");
  thenCall.setNamespacePrefix(namespacePrefix);
  thenCall.hasBodyArguments = true;
  thenCall.mutableBodyArguments() = std::move(thenBody);
  Expr elseCall;
  elseCall.setKind(Expr::Kind::Call);
  elseCall.setName("else");
  elseCall.setNamespacePrefix(namespacePrefix);
  elseCall.hasBodyArguments = true;
  elseCall.mutableBodyArguments() = std::move(elseBody);
  Expr ifCall;
  ifCall.setKind(Expr::Kind::Call);
  ifCall.setName(name.text);
  ifCall.setSourceName(name.text);
  ifCall.setNamespacePrefix(namespacePrefix);
  ifCall.sourceLine = name.line;
  ifCall.sourceColumn = name.column;
  ifCall.mutableArgs().push_back(std::move(condition));
  ifCall.mutableArgNames().push_back(std::nullopt);
  ifCall.mutableArgs().push_back(std::move(thenCall));
  ifCall.mutableArgNames().push_back(std::nullopt);
  ifCall.mutableArgs().push_back(std::move(elseCall));
  ifCall.mutableArgNames().push_back(std::nullopt);
  out = std::move(ifCall);
  parsed = true;
  return true;
}

bool Parser::tryParseLoopFormAfterName(Expr &out,
                                       const std::string &namespacePrefix,
                                       const std::string &keyword,
                                       const std::vector<Transform> &transforms,
                                       bool &parsed) {
  parsed = false;
  const size_t savedPos = pos_;
  if (!match(TokenKind::LParen)) {
    return true;
  }
  expect(TokenKind::LParen, "expected '(' after " + keyword);
  std::vector<Expr> slots;
  std::vector<std::optional<std::string>> slotNames;
  auto parseSlot = [&](Expr &slot) -> bool {
    std::optional<std::string> argName;
    if (match(TokenKind::LBracket)) {
      size_t savedLabelPos = pos_;
      expect(TokenKind::LBracket, "expected '['");
      skipComments();
      if (match(TokenKind::Identifier)) {
        Token name = consume(TokenKind::Identifier, "expected argument label");
        if (name.kind == TokenKind::End) {
          return false;
        }
        if (name.text.find('/') != std::string::npos) {
          return fail("named argument must be a simple identifier");
        }
        std::string nameError;
        if (!validateIdentifierText(name.text, nameError)) {
          return fail(nameError);
        }
        skipComments();
        if (match(TokenKind::RBracket)) {
          expect(TokenKind::RBracket, "expected ']' after argument label");
          size_t nextIndex = pos_;
          while (nextIndex < tokens_.size() && isIgnorableToken(tokens_[nextIndex].kind)) {
            ++nextIndex;
          }
          if (nextIndex < tokens_.size() && isArgumentLabelValueStart(tokens_[nextIndex].kind)) {
            bool looksLikeBinding = false;
            if (allowBareBindings_ && tokens_[nextIndex].kind == TokenKind::Identifier) {
              size_t afterName = nextIndex + 1;
              while (afterName < tokens_.size() && isIgnorableToken(tokens_[afterName].kind)) {
                ++afterName;
              }
              if (afterName < tokens_.size() && tokens_[afterName].kind == TokenKind::LBrace) {
                looksLikeBinding = true;
              }
            }
            if (!looksLikeBinding) {
              argName = name.text;
            } else {
              pos_ = savedLabelPos;
            }
          } else {
            pos_ = savedLabelPos;
          }
        } else {
          pos_ = savedLabelPos;
        }
      } else {
        pos_ = savedLabelPos;
      }
    }
    if (!parseExpr(slot, namespacePrefix)) {
      return false;
    }
    slotNames.push_back(argName);
    return true;
  };
  auto consumeSlotSeparator = [&]() {
    skipComments();
    if (match(TokenKind::Comma)) {
      expect(TokenKind::Comma, "expected ','");
      return;
    }
    if (match(TokenKind::Semicolon)) {
      expect(TokenKind::Semicolon, "expected ';'");
    }
  };
  int rangeForLine = 0;
  int rangeForColumn = 0;
  if (keyword == "for" && isRangeForSlots()) {
    size_t keywordIndex = savedPos;
    while (keywordIndex > 0) {
      --keywordIndex;
      if (!isIgnorableToken(tokens_[keywordIndex].kind)) {
        break;
      }
    }
    const Token forToken = tokens_[keywordIndex];
    rangeForLine = forToken.line;
    rangeForColumn = forToken.column;
    Expr element;
    Expr collection;
    if (!parseRangeForSlots(element, collection, namespacePrefix, forToken)) {
      return false;
    }
    slots.push_back(std::move(element));
    slots.push_back(std::move(collection));
  } else if (keyword == "for") {
    BareBindingGuard bindingGuard(*this, true);
    ArgumentLabelGuard labelGuard(*this);
    for (int i = 0; i < 3; ++i) {
      Expr slot;
      if (!parseSlot(slot)) {
        return false;
      }
      slots.push_back(std::move(slot));
      if (i < 2) {
        consumeSlotSeparator();
      }
    }
  } else {
    Expr slot;
    {
      BareBindingGuard bindingGuard(*this, false);
      if (!parseSlot(slot)) {
        return false;
      }
    }
    slots.push_back(std::move(slot));
  }
  if (!match(TokenKind::RParen)) {
    pos_ = savedPos;
    return true;
  }
  expect(TokenKind::RParen, "expected ')' after " + keyword);
  // Proof transforms sit between the header and the body: `while(c) [invariant(p) decreases(e)] { ... }`. A `[...]`
  // is such a list only when a `{` follows it; otherwise it is an index on the call and the loop form does not apply.
  std::vector<Transform> headerTransforms;
  if ((keyword == "for" || keyword == "while" || keyword == "loop") && match(TokenKind::LBracket)) {
    size_t scan = pos_;
    int depth = 0;
    bool closes = false;
    for (; scan < tokens_.size(); ++scan) {
      const TokenKind kind = tokens_[scan].kind;
      if (kind == TokenKind::LParen || kind == TokenKind::LBracket || kind == TokenKind::LBrace) {
        ++depth;
      } else if (kind == TokenKind::RParen || kind == TokenKind::RBracket || kind == TokenKind::RBrace) {
        --depth;
        if (depth == 0) {
          closes = kind == TokenKind::RBracket;
          break;
        }
        if (depth < 0) {
          break;
        }
      } else if (kind == TokenKind::End) {
        break;
      }
    }
    if (closes) {
      size_t next = scan + 1;
      while (next < tokens_.size() && isIgnorableToken(tokens_[next].kind)) {
        ++next;
      }
      if (next < tokens_.size() && tokens_[next].kind == TokenKind::LBrace) {
        if (!parseTransformList(headerTransforms)) {
          return false;
        }
      }
    }
  }
  if (!match(TokenKind::LBrace)) {
    pos_ = savedPos;
    return true;
  }
  std::vector<Expr> body;
  {
    BraceListGuard braceGuard(*this, true, true);
    if (!parseBraceExprList(body, namespacePrefix, true)) {
      return false;
    }
  }
  Expr bodyCall;
  bodyCall.setKind(Expr::Kind::Call);
  bodyCall.setName("do");
  bodyCall.setNamespacePrefix(namespacePrefix);
  bodyCall.hasBodyArguments = true;
  bodyCall.mutableBodyArguments() = std::move(body);

  Expr loopCall;
  loopCall.setKind(Expr::Kind::Call);
  loopCall.setName(keyword);
  loopCall.setNamespacePrefix(namespacePrefix);
  if (rangeForLine > 0) {
    loopCall.sourceLine = rangeForLine;
    loopCall.sourceColumn = rangeForColumn;
  }
  loopCall.mutableTransforms() = transforms;
  for (Transform &headerTransform : headerTransforms) {
    loopCall.mutableTransforms().push_back(std::move(headerTransform));
  }
  for (size_t i = 0; i < slots.size(); ++i) {
    auto &slot = slots[i];
    loopCall.mutableArgs().push_back(std::move(slot));
    if (i < slotNames.size()) {
      loopCall.mutableArgNames().push_back(slotNames[i]);
    } else {
      loopCall.mutableArgNames().push_back(std::nullopt);
    }
  }
  loopCall.mutableArgs().push_back(std::move(bodyCall));
  loopCall.mutableArgNames().push_back(std::nullopt);
  out = std::move(loopCall);
  parsed = true;
  return true;
}

bool Parser::isRangeForSlots() const {
  int depth = 0;
  for (size_t index = pos_; index < tokens_.size(); ++index) {
    switch (tokens_[index].kind) {
    case TokenKind::LParen:
    case TokenKind::LBracket:
    case TokenKind::LBrace:
      ++depth;
      break;
    case TokenKind::RParen:
    case TokenKind::RBracket:
    case TokenKind::RBrace:
      if (depth == 0) {
        return false;
      }
      --depth;
      break;
    case TokenKind::Colon:
      if (depth == 0) {
        return true;
      }
      break;
    case TokenKind::Semicolon:
    case TokenKind::End:
      if (depth == 0) {
        return false;
      }
      break;
    default:
      break;
    }
  }
  return false;
}

bool Parser::parseRangeForSlots(Expr &element,
                                Expr &collection,
                                const std::string &namespacePrefix,
                                const Token &forToken) {
  skipComments();
  if (!match(TokenKind::LBracket)) {
    return failAt(forToken.line,
                  forToken.column,
                  "range for requires an element type: for([T] item : items)");
  }
  std::vector<Transform> transforms;
  if (!parseTransformList(transforms)) {
    return false;
  }
  skipComments();
  Token name = consume(TokenKind::Identifier, "expected range for element name");
  if (name.kind == TokenKind::End) {
    return false;
  }
  std::string nameError;
  if (!validateIdentifierText(name.text, nameError)) {
    return fail(nameError);
  }
  skipComments();
  if (!expect(TokenKind::Colon, "expected ':' after range for element")) {
    return false;
  }
  element.setKind(Expr::Kind::Call);
  element.setName(name.text);
  element.setNamespacePrefix(namespacePrefix);
  element.sourceLine = name.line;
  element.sourceColumn = name.column;
  element.mutableTransforms() = std::move(transforms);
  element.isBinding = true;
  skipComments();
  return parseExpr(collection, namespacePrefix);
}

bool Parser::tryParseLambdaExpr(Expr &out, const std::string &namespacePrefix, bool &parsed) {
  parsed = false;
  if (!match(TokenKind::LBracket)) {
    return true;
  }
  const size_t savedPos = pos_;
  size_t scan = pos_ + 1;
  while (scan < tokens_.size() && tokens_[scan].kind != TokenKind::RBracket) {
    ++scan;
  }
  if (scan >= tokens_.size() || tokens_[scan].kind != TokenKind::RBracket) {
    pos_ = savedPos;
    return true;
  }
  size_t after = scan + 1;
  while (after < tokens_.size() && isIgnorableToken(tokens_[after].kind)) {
    ++after;
  }
  if (after >= tokens_.size() ||
      (tokens_[after].kind != TokenKind::LAngle && tokens_[after].kind != TokenKind::LParen)) {
    pos_ = savedPos;
    return true;
  }

  std::vector<std::string> captures;
  std::vector<Expr> initCaptures;
  std::vector<Transform> returnTransforms;
  if (!parseLambdaCaptureList(captures, initCaptures, returnTransforms, namespacePrefix)) {
    return false;
  }
  std::vector<std::string> templateArgs;
  std::vector<TemplateArgument> templateArgDetails;
  if (match(TokenKind::LAngle)) {
    if (!parseTemplateList(templateArgs, &templateArgDetails)) {
      return false;
    }
  }
  if (!expect(TokenKind::LParen, "expected '(' after lambda capture list")) {
    return false;
  }
  std::vector<Expr> params;
  if (!parseParameterList(params, namespacePrefix, nullptr)) {
    return false;
  }
  if (!expect(TokenKind::RParen, "expected ')' after lambda parameters")) {
    return false;
  }
  if (!match(TokenKind::LBrace)) {
    return fail("lambda requires a body");
  }
  std::vector<Expr> body;
  {
    struct ReturnContextGuard {
      explicit ReturnContextGuard(Parser &parser)
          : parser_(parser),
            previousTracker_(parser.returnTracker_),
            previousReturnsVoid_(parser.returnsVoidContext_),
            previousAllowImplicitVoid_(parser.allowImplicitVoidReturn_) {
        parser_.returnTracker_ = nullptr;
        parser_.returnsVoidContext_ = false;
        parser_.allowImplicitVoidReturn_ = true;
      }
      ~ReturnContextGuard() {
        parser_.returnTracker_ = previousTracker_;
        parser_.returnsVoidContext_ = previousReturnsVoid_;
        parser_.allowImplicitVoidReturn_ = previousAllowImplicitVoid_;
      }
      ReturnContextGuard(const ReturnContextGuard &) = delete;
      ReturnContextGuard &operator=(const ReturnContextGuard &) = delete;

    private:
      Parser &parser_;
      bool *previousTracker_;
      bool previousReturnsVoid_;
      bool previousAllowImplicitVoid_;
    } returnGuard(*this);

    BraceListGuard braceGuard(*this, true, true);
    if (!parseBraceExprList(body, namespacePrefix, true)) {
      return false;
    }
  }
  Expr lambda;
  lambda.setKind(Expr::Kind::Call);
  lambda.setName("lambda");
  lambda.setNamespacePrefix(namespacePrefix);
  lambda.mutableTemplateArgs() = std::move(templateArgs);
  lambda.mutableTemplateArgDetails() = std::move(templateArgDetails);
  lambda.mutableArgs() = std::move(params);
  lambda.mutableArgNames().resize(lambda.args().size());
  lambda.hasBodyArguments = true;
  lambda.mutableBodyArguments() = std::move(body);
  lambda.mutableLambdaCaptures() = std::move(captures);
  lambda.mutableLambdaInitCaptures() = std::move(initCaptures);
  lambda.mutableTransforms() = std::move(returnTransforms);
  lambda.isLambda = true;
  out = std::move(lambda);
  parsed = true;
  return true;
}

bool Parser::parseReturnStatement(Expr &out, const std::string &namespacePrefix) {
  Token name = consume(TokenKind::Identifier, "expected return statement");
  if (name.kind == TokenKind::End) {
    return false;
  }
  if (name.text != "return") {
    return fail("expected return statement");
  }
  Expr returnCall = {};
  returnCall.setKind(Expr::Kind::Call);
  returnCall.setName(name.text);
  returnCall.setSourceName(name.text);
  returnCall.setNamespacePrefix(namespacePrefix);
  returnCall.sourceLine = name.line;
  returnCall.sourceColumn = name.column;
  if (!expect(TokenKind::LParen, "expected '(' after return")) {
    return false;
  }
  if (match(TokenKind::RParen)) {
    if (!returnsVoidContext_ && !allowImplicitVoidReturn_) {
      return fail("return requires exactly one argument");
    }
    expect(TokenKind::RParen, "expected ')' after return");
    out = std::move(returnCall);
    if (returnTracker_) {
      *returnTracker_ = true;
    }
    return true;
  }
  if (returnsVoidContext_) {
    return fail("return value not allowed for void definition");
  }
  Expr arg;
  {
    BareBindingGuard bindingGuard(*this, false);
    if (!parseExpr(arg, namespacePrefix)) {
      return false;
    }
  }
  returnCall.mutableArgs().push_back(std::move(arg));
  returnCall.mutableArgNames().push_back(std::nullopt);
  if (!match(TokenKind::RParen)) {
    return fail("return requires exactly one argument");
  }
  if (!expect(TokenKind::RParen, "expected ')' after return argument")) {
    return false;
  }
  out = std::move(returnCall);
  if (returnTracker_) {
    *returnTracker_ = true;
  }
  return true;
}

} // namespace primec
