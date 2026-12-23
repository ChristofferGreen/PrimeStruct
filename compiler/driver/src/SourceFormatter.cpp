#include "primec/pipeline/SourceFormatter.h"

#include "primec/frontend/Lexer.h"

#include <algorithm>
#include <vector>

namespace primec {
namespace {

bool isOpener(TokenKind kind) {
  return kind == TokenKind::LParen || kind == TokenKind::LBracket || kind == TokenKind::LBrace;
}

bool isCloser(TokenKind kind) {
  return kind == TokenKind::RParen || kind == TokenKind::RBracket || kind == TokenKind::RBrace;
}

bool endsOperand(TokenKind kind) {
  return kind == TokenKind::Identifier || kind == TokenKind::Number || kind == TokenKind::String ||
         kind == TokenKind::RParen || kind == TokenKind::RBracket;
}

bool startsOperand(TokenKind kind) {
  return kind == TokenKind::Identifier || kind == TokenKind::Number || kind == TokenKind::String ||
         kind == TokenKind::LParen || kind == TokenKind::LBracket;
}

bool isArithmetic(TokenKind kind) {
  return kind == TokenKind::Plus || kind == TokenKind::Minus || kind == TokenKind::Star ||
         kind == TokenKind::Slash;
}

bool isLineComment(const std::string &text) {
  return text.size() >= 2 && text[0] == '/' && text[1] == '/';
}

std::string normalizeCommentText(std::string text) {
  if (isLineComment(text)) {
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
      text.pop_back();
    }
    return text;
  }
  std::string normalized;
  normalized.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
      continue;
    }
    normalized.push_back(text[i]);
  }
  return normalized;
}

// A token or comment trivia item of the file and the whitespace in front of it.
struct Piece {
  Token token;
  std::string text;
  // Line breaks between the previous token and this one; 0 on the first line of a run.
  int newlines = 0;
  bool spaced = false;
  bool isComment = false;
  bool isTrailingComment = false;
};

class Layout {
public:
  explicit Layout(std::vector<Piece> pieces) : pieces_(std::move(pieces)) {
  }

  std::string write() const {
    std::string out;
    int depth = 0;
    bool pendingTopLevelBreak = false;
    for (size_t i = 0; i < pieces_.size(); ++i) {
      const Piece &piece = pieces_[i];
      const TokenKind kind = piece.token.kind;
      if (i == 0) {
        // The text starts at its first token or comment.
      } else if (piece.newlines > 0) {
        const bool topLevelBoundary = depth == 0 && pendingTopLevelBreak;
        const int breaks = (piece.newlines >= 2 || topLevelBoundary) ? 2 : 1;
        out.append(static_cast<size_t>(breaks), '\n');
        pendingTopLevelBreak = false;
        const int indent = std::max(0, depth - (!piece.isComment && isCloser(kind) ? 1 : 0));
        out.append(static_cast<size_t>(indent) * 2, ' ');
      } else {
        out += gap(i);
      }
      out += piece.text;
      if (!piece.isComment) {
        if (isOpener(kind)) {
          ++depth;
        } else if (isCloser(kind)) {
          depth = std::max(0, depth - 1);
        }
        pendingTopLevelBreak = (depth == 0 && kind == TokenKind::RBrace);
      }
    }
    if (!out.empty()) {
      out.push_back('\n');
    }
    return out;
  }

private:
  bool sameLine(size_t index) const {
    return index > 0 && index < pieces_.size() && pieces_[index].newlines == 0;
  }

  // Whether the arithmetic token at `index` has an operand on each side on its own line.
  bool isBinaryOperator(size_t index) const {
    return index > 0 && index + 1 < pieces_.size() && isArithmetic(pieces_[index].token.kind) &&
           endsOperand(pieces_[index - 1].token.kind) &&
           startsOperand(pieces_[index + 1].token.kind) && sameLine(index) && sameLine(index + 1);
  }

  // The space between token `index - 1` and token `index` on one line.
  std::string gap(size_t index) const {
    const Piece &piece = pieces_[index];
    const Piece &previousPiece = pieces_[index - 1];
    const TokenKind previous = previousPiece.token.kind;
    const TokenKind kind = piece.token.kind;
    if (piece.isComment) {
      if (isLineComment(piece.text) || piece.isTrailingComment) {
        return " ";
      }
      if (previous == TokenKind::LParen || previous == TokenKind::LBracket) {
        return "";
      }
      return " ";
    }
    if (previousPiece.isComment) {
      if (kind == TokenKind::RParen || kind == TokenKind::RBracket || kind == TokenKind::Comma ||
          kind == TokenKind::Semicolon) {
        return "";
      }
      return " ";
    }
    if (previous == TokenKind::LParen || previous == TokenKind::LBracket) {
      return "";
    }
    if (kind == TokenKind::RParen || kind == TokenKind::RBracket || kind == TokenKind::Comma ||
        kind == TokenKind::Semicolon) {
      return "";
    }
    if (previous == TokenKind::Comma || previous == TokenKind::Semicolon) {
      return " ";
    }
    if (kind == TokenKind::Dot || previous == TokenKind::Dot) {
      return "";
    }
    if (isBinaryOperator(index) || isBinaryOperator(index - 1)) {
      return " ";
    }
    if (kind == TokenKind::LParen &&
        (previous == TokenKind::Identifier || previous == TokenKind::RParen ||
         previous == TokenKind::RAngle || previous == TokenKind::RBracket)) {
      return "";
    }
    if (previous == TokenKind::RBracket && kind == TokenKind::Identifier) {
      return " ";
    }
    if (previous == TokenKind::RParen && kind == TokenKind::LBrace) {
      return " ";
    }
    return piece.spaced ? " " : "";
  }

  std::vector<Piece> pieces_;
};

} // namespace

SourceFormatResult formatSourceText(const std::string &text) {
  SourceFormatResult result;
  Lexer lexer(text);
  LexerOptions options;
  options.includeComments = true;
  std::vector<Piece> pieces;
  size_t previousEnd = 0;
  bool valid = true;
  lexer.forEachToken(options, [&](Token &&token) {
    if (!result.error.empty() || token.kind == TokenKind::End) {
      return;
    }
    if (token.kind == TokenKind::Invalid) {
      valid = false;
      result.error = "the file does not lex";
      result.line = token.line;
      result.column = token.column;
      return;
    }
    Piece piece;
    const size_t start = token.span.start;
    const size_t end = token.span.end;
    piece.isComment = (token.kind == TokenKind::Comment);
    piece.text = text.substr(start, end - start);
    if (piece.isComment) {
      piece.text = normalizeCommentText(std::move(piece.text));
    }
    piece.newlines =
        static_cast<int>(std::count(text.begin() + static_cast<std::ptrdiff_t>(previousEnd),
                                    text.begin() + static_cast<std::ptrdiff_t>(start),
                                    '\n'));
    piece.spaced = start > previousEnd;
    previousEnd = end;
    piece.token = std::move(token);
    pieces.push_back(std::move(piece));
  });
  (void)valid;
  if (!result.error.empty()) {
    return result;
  }
  // The first token or comment has no line break in front of it, whatever the file starts with.
  if (!pieces.empty()) {
    pieces.front().newlines = 0;
  }
  // Classify each comment as trailing (same line after code and ends its line) vs leading/inline.
  for (size_t i = 0; i < pieces.size(); ++i) {
    if (!pieces[i].isComment) {
      continue;
    }
    const bool followsSameLine = i > 0 && pieces[i].newlines == 0;
    const bool endsLine = i + 1 == pieces.size() || pieces[i + 1].newlines > 0;
    pieces[i].isTrailingComment = followsSameLine && endsLine;
  }
  result.text = Layout(std::move(pieces)).write();
  return result;
}

} // namespace primec
