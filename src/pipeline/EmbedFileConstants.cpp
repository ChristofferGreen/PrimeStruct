#include "EmbedFileConstants.h"

#include "primec/frontend/StringLiteral.h"
#include "primec/support/SourceLocationMapper.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>

namespace primec {
namespace {

// The literal token of `bytes`, in the normalized escapes the parser gives a string literal.
std::string stringLiteralToken(const std::string &bytes) {
  std::string token;
  token.reserve(bytes.size() + bytes.size() / 8 + 8);
  token.push_back('"');
  for (const char c : bytes) {
    switch (c) {
    case '\n':
      token.append("\\n");
      break;
    case '\r':
      token.append("\\r");
      break;
    case '\t':
      token.append("\\t");
      break;
    case '\\':
      token.append("\\\\");
      break;
    case '"':
      token.append("\\\"");
      break;
    case '\0':
      token.append("\\0");
      break;
    default:
      token.push_back(c);
      break;
    }
  }
  token.append("\"utf8");
  return token;
}

class FileEmbedder {
public:
  FileEmbedder(const ExpandedSource &source,
               std::vector<std::string> userEmbedPaths,
               std::vector<std::string> &embeddedFiles,
               std::string &error)
      : source_(source), userEmbedPaths_(std::move(userEmbedPaths)), embeddedFiles_(embeddedFiles),
        error_(error) {
  }

  bool rewrite(Expr &expr) {
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (!rewrite(arg)) {
        return false;
      }
    }
    for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
      if (!rewrite(arg)) {
        return false;
      }
    }
    if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || expr.isBinding ||
        expr.name() != "embed" || callsUserEmbed(expr)) {
      return true;
    }
    return embedCall(expr);
  }

private:
  // True when the namespace of the call, or one around it, defines an `embed` of its own.
  bool callsUserEmbed(const Expr &expr) const {
    std::string scope = expr.namespacePrefix();
    while (true) {
      if (std::binary_search(userEmbedPaths_.begin(), userEmbedPaths_.end(), scope + "/embed")) {
        return true;
      }
      const std::size_t slash = scope.rfind('/');
      if (slash == std::string::npos || scope.empty()) {
        return false;
      }
      scope.erase(slash);
    }
  }

  bool embedCall(Expr &expr) {
    const std::string where = callSite(expr);
    if (expr.args().size() != 1 || expr.args().front().kind() != Expr::Kind::StringLiteral ||
        !expr.templateArgs().empty() || expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      error_ = "embed takes one string literal path" + where;
      return false;
    }
    ParsedStringLiteral path;
    std::string parseError;
    if (!parseStringLiteralToken(expr.args().front().stringValue(), path, parseError)) {
      error_ = "embed path is not a string literal: " + parseError + where;
      return false;
    }
    const std::filesystem::path resolved = resolvePath(expr, path.decoded);
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(resolved, ec);
    std::ifstream file(resolved, std::ios::binary);
    if (ec || !file) {
      error_ = "embed cannot read file: " + resolved.string() + where;
      return false;
    }
    if (size > MaxEmbeddedFileBytes) {
      error_ = "embed file is " + std::to_string(size) + " bytes, over the limit of " +
               std::to_string(MaxEmbeddedFileBytes) + ": " + resolved.string() + where;
      return false;
    }
    const std::string bytes((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());
    Expr literal;
    literal.setKind(Expr::Kind::StringLiteral);
    literal.setNamespacePrefix(expr.namespacePrefix());
    literal.setStringValue(stringLiteralToken(bytes));
    literal.sourceLine = expr.sourceLine;
    literal.sourceColumn = expr.sourceColumn;
    expr = std::move(literal);
    const std::string recorded = resolved.string();
    if (std::find(embeddedFiles_.begin(), embeddedFiles_.end(), recorded) == embeddedFiles_.end()) {
      embeddedFiles_.push_back(recorded);
    }
    return true;
  }

  std::optional<SourceUnitLocation> locate(const Expr &expr) const {
    if (expr.sourceLine <= 0) {
      return std::nullopt;
    }
    return mapExpandedSourceLocation(source_, expr.sourceLine, std::max(expr.sourceColumn, 1));
  }

  // The path relative to the directory of the file the call is written in, absolute and lexically normal.
  std::filesystem::path resolvePath(const Expr &expr, const std::string &path) const {
    std::filesystem::path target(path);
    if (target.is_relative()) {
      const std::optional<SourceUnitLocation> location = locate(expr);
      const std::filesystem::path sourceFile =
          location.has_value() ? location->file : std::string();
      target = sourceFile.parent_path() / target;
    }
    std::error_code ec;
    const std::filesystem::path absolute = std::filesystem::absolute(target, ec);
    return (ec ? target : absolute).lexically_normal();
  }

  std::string callSite(const Expr &expr) const {
    const std::optional<SourceUnitLocation> location = locate(expr);
    if (!location.has_value()) {
      return {};
    }
    return " (at " + location->file + ":" + std::to_string(location->line) + ":" +
           std::to_string(location->column) + ")";
  }

  const ExpandedSource &source_;
  std::vector<std::string> userEmbedPaths_;
  std::vector<std::string> &embeddedFiles_;
  std::string &error_;
};

// The sorted paths of the program's own definitions named `embed`.
std::vector<std::string> userEmbedPaths(const Program &program) {
  std::vector<std::string> paths;
  for (const Definition &definition : program.definitions) {
    const std::string &path = definition.fullPath;
    if (path.size() >= 6 && path.compare(path.size() - 6, 6, "/embed") == 0) {
      paths.push_back(path);
    }
  }
  std::sort(paths.begin(), paths.end());
  return paths;
}

} // namespace

bool embedFileConstants(Program &program,
                        const ExpandedSource &expandedSource,
                        std::vector<std::string> &embeddedFiles,
                        std::string &error) {
  // Most programs embed nothing: skip the walk unless the source spells a call.
  if (expandedSource.text.find("embed") == std::string::npos) {
    return true;
  }
  FileEmbedder embedder(expandedSource, userEmbedPaths(program), embeddedFiles, error);
  auto rewriteAll = [&](std::vector<Expr> &exprs) {
    return std::all_of(
        exprs.begin(), exprs.end(), [&](Expr &expr) { return embedder.rewrite(expr); });
  };
  for (Definition &definition : program.definitions) {
    if (!rewriteAll(definition.parameters) || !rewriteAll(definition.statements) ||
        (definition.returnExpr.has_value() && !embedder.rewrite(*definition.returnExpr))) {
      return false;
    }
  }
  for (Execution &execution : program.executions) {
    if (!rewriteAll(execution.arguments) || !rewriteAll(execution.bodyArguments)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
