#include "DefinitionReferences.h"

#include "primec/pipeline/ProgramOutline.h"
#include "primec/support/SourceLocationMapper.h"

#include <algorithm>
#include <optional>
#include <set>
#include <tuple>

namespace primec {
namespace {

bool isPathCharacter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
         c == '/';
}

class ReferenceCollector {
public:
  ReferenceCollector(const Definition &definition,
                     const std::unordered_set<std::string> &definedPaths)
      : definition_(definition), definedPaths_(definedPaths) {
  }

  std::vector<std::string> run() {
    addTransforms(definition_.transforms);
    for (const std::string &arg : definition_.templateArgs) {
      addText(arg);
    }
    for (const Expr &parameter : definition_.parameters) {
      addExpr(parameter);
    }
    for (const Expr &statement : definition_.statements) {
      addExpr(statement);
    }
    if (definition_.returnExpr.has_value()) {
      addExpr(*definition_.returnExpr);
    }
    return std::vector<std::string>(found_.begin(), found_.end());
  }

private:
  // One identifier or path: absolute, or relative to the definition's namespaces, innermost first.
  void addName(const std::string &name) {
    if (name.empty() || name == "/") {
      return;
    }
    if (name.front() == '/') {
      if (definedPaths_.count(name) != 0) {
        found_.insert(name);
      }
      return;
    }
    for (std::string scope = parentDefinitionPath(definition_.fullPath); !scope.empty();
         scope = parentDefinitionPath(scope)) {
      const std::string candidate = scope + "/" + name;
      if (definedPaths_.count(candidate) != 0) {
        found_.insert(candidate);
        return;
      }
    }
    const std::string root = "/" + name;
    if (definedPaths_.count(root) != 0) {
      found_.insert(root);
    }
  }

  // Type text such as `Reference<Point>`: every identifier or path in it.
  void addText(const std::string &text) {
    std::string token;
    for (const char c : text) {
      if (isPathCharacter(c)) {
        token += c;
        continue;
      }
      addName(token);
      token.clear();
    }
    addName(token);
  }

  void addTransforms(const std::vector<Transform> &transforms) {
    for (const Transform &transform : transforms) {
      addText(transform.name);
      for (const std::string &arg : transform.templateArgs) {
        addText(arg);
      }
    }
  }

  void addExpr(const Expr &expr) {
    addTransforms(expr.transforms());
    if (!expr.resolvedCallPath().empty()) {
      addName(expr.resolvedCallPath());
    }
    if (expr.kind() == Expr::Kind::Call || expr.kind() == Expr::Kind::Name) {
      addText(expr.name());
    }
    for (const std::string &arg : expr.templateArgs()) {
      addText(arg);
    }
    for (const Expr &arg : expr.args()) {
      addExpr(arg);
    }
    for (const Expr &body : expr.bodyArguments()) {
      addExpr(body);
    }
    for (const Expr &capture : expr.lambdaInitCaptures()) {
      addExpr(capture);
    }
  }

  const Definition &definition_;
  const std::unordered_set<std::string> &definedPaths_;
  std::set<std::string> found_;
};

} // namespace

std::string parentDefinitionPath(const std::string &path) {
  const size_t slash = path.rfind('/');
  if (slash == std::string::npos || slash == 0) {
    return "";
  }
  return path.substr(0, slash);
}

std::vector<std::string>
collectDefinitionReferences(const Definition &definition,
                            const std::unordered_set<std::string> &definedPaths) {
  return ReferenceCollector(definition, definedPaths).run();
}

namespace {

bool matchesTargetOutlinePath(const std::string &candidate, const std::string &targetPath) {
  return candidate == targetPath || outlineDefinitionPath(candidate) == targetPath;
}

class ReferenceLocationCollector {
public:
  ReferenceLocationCollector(const Definition &definition,
                             const std::unordered_set<std::string> &definedPaths,
                             const SourceLocationMapper &mapper,
                             const std::string &targetPath,
                             std::vector<DefinitionReferenceLocation> &out)
      : definition_(definition), definedPaths_(definedPaths), mapper_(mapper),
        targetPath_(targetPath), out_(out) {
  }

  void run() {
    addTransforms(definition_.transforms, definition_.sourceLine, definition_.sourceColumn);
    for (const Expr &parameter : definition_.parameters) {
      addExpr(parameter);
    }
    for (const Expr &statement : definition_.statements) {
      addExpr(statement);
    }
    if (definition_.returnExpr.has_value()) {
      addExpr(*definition_.returnExpr);
    }
  }

private:
  std::optional<std::string> resolveName(const std::string &name) const {
    if (name.empty() || name == "/") {
      return std::nullopt;
    }
    if (name.front() == '/') {
      if (definedPaths_.count(name) != 0) {
        return name;
      }
      return std::nullopt;
    }
    for (std::string scope = parentDefinitionPath(definition_.fullPath); !scope.empty();
         scope = parentDefinitionPath(scope)) {
      const std::string candidate = scope + "/" + name;
      if (definedPaths_.count(candidate) != 0) {
        return candidate;
      }
    }
    const std::string root = "/" + name;
    if (definedPaths_.count(root) != 0) {
      return root;
    }
    return std::nullopt;
  }

  void recordLocation(int expandedLine,
                      int expandedColumn,
                      size_t tokenLength,
                      const std::string &resolved) {
    if (expandedLine <= 0 || expandedColumn <= 0 ||
        !matchesTargetOutlinePath(resolved, targetPath_)) {
      return;
    }
    const std::optional<SourceUnitLocation> loc =
        mapper_.mapExpandedSourceLocation(expandedLine, expandedColumn);
    if (!loc.has_value() || loc->unitKind == SourceUnitKind::Generated ||
        loc->unitKind == SourceUnitKind::Unknown || loc->file.empty() || loc->line <= 0) {
      return;
    }
    DefinitionReferenceLocation ref;
    ref.file = loc->file;
    ref.line = loc->line;
    ref.column = loc->column > 0 ? loc->column : 1;
    ref.endLine = ref.line;
    ref.endColumn = ref.column + static_cast<int>(tokenLength > 0 ? tokenLength : 1);
    ref.targetPath = targetPath_;
    out_.push_back(std::move(ref));
  }

  void addText(const std::string &text, int line, int column) {
    std::string token;
    size_t tokenStart = 0;
    for (size_t i = 0; i < text.size(); ++i) {
      const char c = text[i];
      if (isPathCharacter(c)) {
        if (token.empty()) {
          tokenStart = i;
        }
        token += c;
        continue;
      }
      if (!token.empty()) {
        if (const auto resolved = resolveName(token); resolved.has_value()) {
          recordLocation(line, column + static_cast<int>(tokenStart), token.size(), *resolved);
        }
        token.clear();
      }
    }
    if (!token.empty()) {
      if (const auto resolved = resolveName(token); resolved.has_value()) {
        recordLocation(line, column + static_cast<int>(tokenStart), token.size(), *resolved);
      }
    }
  }

  void addTransforms(const std::vector<Transform> &transforms, int line, int column) {
    for (const Transform &transform : transforms) {
      const int txLine = transform.sourceLine > 0 ? transform.sourceLine : line;
      const int txCol = transform.sourceColumn > 0 ? transform.sourceColumn : column;
      addText(transform.name, txLine, txCol);
      for (const std::string &arg : transform.templateArgs) {
        addText(arg, txLine, txCol);
      }
    }
  }

  void addExpr(const Expr &expr) {
    addTransforms(expr.transforms(), expr.sourceLine, expr.sourceColumn);
    bool matchedByResolvedPath = false;
    if (!expr.resolvedCallPath().empty()) {
      if (const auto resolved = resolveName(expr.resolvedCallPath()); resolved.has_value()) {
        const size_t nameLen = expr.name().empty() ? resolved->size() : expr.name().size();
        recordLocation(expr.sourceLine, expr.sourceColumn, nameLen, *resolved);
        matchedByResolvedPath = true;
      }
    }
    if (!matchedByResolvedPath &&
        (expr.kind() == Expr::Kind::Call || expr.kind() == Expr::Kind::Name)) {
      addText(expr.name(), expr.sourceLine, expr.sourceColumn);
    }
    for (const std::string &arg : expr.templateArgs()) {
      addText(arg, expr.sourceLine, expr.sourceColumn);
    }
    for (const Expr &arg : expr.args()) {
      addExpr(arg);
    }
    for (const Expr &body : expr.bodyArguments()) {
      addExpr(body);
    }
    for (const Expr &capture : expr.lambdaInitCaptures()) {
      addExpr(capture);
    }
  }

  const Definition &definition_;
  const std::unordered_set<std::string> &definedPaths_;
  const SourceLocationMapper &mapper_;
  const std::string &targetPath_;
  std::vector<DefinitionReferenceLocation> &out_;
};

} // namespace

std::vector<DefinitionReferenceLocation> collectDefinitionReferenceLocations(
    const Program &program, const ExpandedSource &source, const std::string &targetPath) {
  std::vector<DefinitionReferenceLocation> locations;
  if (targetPath.empty()) {
    return locations;
  }
  std::unordered_set<std::string> definedPaths;
  definedPaths.reserve(program.definitions.size());
  for (const Definition &def : program.definitions) {
    if (!def.fullPath.empty()) {
      definedPaths.insert(def.fullPath);
    }
  }
  if (definedPaths.empty()) {
    return locations;
  }
  const SourceLocationMapper mapper(source);
  for (const Definition &def : program.definitions) {
    ReferenceLocationCollector(def, definedPaths, mapper, targetPath, locations).run();
  }
  std::sort(locations.begin(),
            locations.end(),
            [](const DefinitionReferenceLocation &left, const DefinitionReferenceLocation &right) {
              return std::tie(left.file, left.line, left.column, left.endLine, left.endColumn) <
                     std::tie(right.file, right.line, right.column, right.endLine, right.endColumn);
            });
  locations.erase(std::unique(locations.begin(),
                              locations.end(),
                              [](const DefinitionReferenceLocation &left,
                                 const DefinitionReferenceLocation &right) {
                                return left.file == right.file && left.line == right.line &&
                                       left.column == right.column &&
                                       left.endLine == right.endLine &&
                                       left.endColumn == right.endColumn;
                              }),
                  locations.end());
  return locations;
}

} // namespace primec
