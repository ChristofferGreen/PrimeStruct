#include "StdlibBareTypeNames.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec {
namespace {

bool isIdentifierChar(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// The import paths of one `import` line, normalized as the parser does (`/std/web` is `/std/web/*`).
std::vector<std::string> importPathsOfLine(std::string_view line) {
  size_t pos = 0;
  while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) {
    ++pos;
  }
  constexpr std::string_view keyword = "import";
  if (line.substr(pos, keyword.size()) != keyword || pos + keyword.size() >= line.size() ||
      (line[pos + keyword.size()] != ' ' && line[pos + keyword.size()] != '\t')) {
    return {};
  }
  pos += keyword.size();
  std::vector<std::string> paths;
  while (pos < line.size()) {
    const char c = line[pos];
    if (c == ' ' || c == '\t' || c == ',' || c == ';' || c == '\r') {
      ++pos;
      continue;
    }
    if (c != '/' || line.substr(pos, 2) == "//") {
      break;
    }
    const size_t start = pos;
    while (pos < line.size() &&
           (isIdentifierChar(line[pos]) || line[pos] == '/' || line[pos] == '*')) {
      ++pos;
    }
    std::string path(line.substr(start, pos - start));
    if (path.find('/', 1) == std::string::npos) {
      path += "/*";
    }
    paths.push_back(std::move(path));
  }
  return paths;
}

// The segments of the expanded text sorted by their first line, to find the source unit of a line.
class UnitLines {
public:
  explicit UnitLines(const ExpandedSource &source) : segments_(source.segments) {
    std::sort(segments_.begin(),
              segments_.end(),
              [](const SourceSegment &left, const SourceSegment &right) {
                return left.flattenedStartLine < right.flattenedStartLine;
              });
  }

  std::optional<size_t> unitOf(int line) const {
    auto it = std::upper_bound(
        segments_.begin(), segments_.end(), line, [](int value, const SourceSegment &segment) {
          return value < segment.flattenedStartLine;
        });
    while (it != segments_.begin()) {
      --it;
      if (line < it->flattenedEndLine ||
          (line == it->flattenedEndLine && it->flattenedEndColumn > 1)) {
        return it->unitId;
      }
      if (it->flattenedEndLine < line) {
        break;
      }
    }
    return std::nullopt;
  }

private:
  std::vector<SourceSegment> segments_;
};

// The imports written in each stdlib source unit, keyed by unit id.
std::unordered_map<size_t, std::vector<std::string>> stdlibUnitImports(const ExpandedSource &source,
                                                                       const UnitLines &unitLines) {
  std::unordered_map<size_t, std::vector<std::string>> imports;
  int lineNumber = 1;
  size_t lineStart = 0;
  const std::string &text = source.text;
  while (lineStart <= text.size()) {
    size_t lineEnd = text.find('\n', lineStart);
    if (lineEnd == std::string::npos) {
      lineEnd = text.size();
    }
    std::vector<std::string> paths =
        importPathsOfLine(std::string_view(text).substr(lineStart, lineEnd - lineStart));
    if (!paths.empty()) {
      if (const std::optional<size_t> unit = unitLines.unitOf(lineNumber);
          unit.has_value() && *unit < source.units.size() &&
          source.units[*unit].kind == SourceUnitKind::Stdlib) {
        std::vector<std::string> &unitImports = imports[*unit];
        unitImports.insert(unitImports.end(), paths.begin(), paths.end());
      }
    }
    if (lineEnd == text.size()) {
      break;
    }
    lineStart = lineEnd + 1;
    ++lineNumber;
  }
  return imports;
}

class StdlibBareTypeQualifier {
public:
  explicit StdlibBareTypeQualifier(const Program &program) {
    for (const Definition &def : program.definitions) {
      definedPaths_.insert(def.fullPath);
    }
    for (const std::string &importPath : program.imports) {
      loadedImports_.push_back(importPath);
    }
  }

  void qualify(Definition &def, const std::vector<std::string> &fileImports) {
    fileImports_ = &fileImports;
    namespacePrefix_ = def.namespacePrefix;
    for (Transform &transform : def.transforms) {
      qualifyTransform(transform);
    }
    for (Expr &param : def.parameters) {
      qualifyExpr(param);
    }
    for (Expr &stmt : def.statements) {
      qualifyExpr(stmt);
    }
    if (def.returnExpr.has_value()) {
      qualifyExpr(*def.returnExpr);
    }
  }

private:
  // The definitions an import list offers under `name`, without repeats.
  std::vector<std::string> exportedBy(const std::vector<std::string> &imports,
                                      const std::string &name) const {
    std::vector<std::string> paths;
    for (const std::string &importPath : imports) {
      std::string candidate;
      if (importPath.size() > 2 && importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
        candidate = importPath.substr(0, importPath.size() - 1) + name;
      } else if (importPath.size() > name.size() &&
                 importPath.compare(importPath.size() - name.size(), name.size(), name) == 0 &&
                 importPath[importPath.size() - name.size() - 1] == '/') {
        candidate = importPath;
      }
      if (!candidate.empty() && definedPaths_.count(candidate) > 0 &&
          std::find(paths.begin(), paths.end(), candidate) == paths.end()) {
        paths.push_back(std::move(candidate));
      }
    }
    return paths;
  }

  // The full path a bare type name in the current definition means, or empty when the merged imports already agree.
  std::string resolve(const std::string &name) {
    if (name.empty() || std::isupper(static_cast<unsigned char>(name.front())) == 0) {
      return {};
    }
    const std::string cacheKey = std::to_string(reinterpret_cast<std::uintptr_t>(fileImports_)) +
                                 "\n" + namespacePrefix_ + "\n" + name;
    if (auto cached = cache_.find(cacheKey); cached != cache_.end()) {
      return cached->second;
    }
    std::string result;
    if (definedPaths_.count("/" + name) == 0 && exportedBy(loadedImports_, name).size() > 1) {
      bool local = false;
      for (std::string scope = namespacePrefix_; !scope.empty() && !local; scope.erase(
               scope.find_last_of('/') == std::string::npos ? 0 : scope.find_last_of('/'))) {
        local = definedPaths_.count(scope + "/" + name) > 0;
      }
      if (!local) {
        const std::vector<std::string> own = exportedBy(*fileImports_, name);
        if (own.size() == 1) {
          result = own.front();
        }
      }
    }
    cache_.emplace(cacheKey, result);
    return result;
  }

  // Each bare identifier of a type text that names an ambiguous type gets its full path.
  std::string qualifyTypeText(const std::string &text) {
    std::string out;
    size_t pos = 0;
    while (pos < text.size()) {
      if (!isIdentifierChar(text[pos])) {
        out += text[pos++];
        continue;
      }
      const size_t start = pos;
      while (pos < text.size() && isIdentifierChar(text[pos])) {
        ++pos;
      }
      const std::string word = text.substr(start, pos - start);
      const bool partOfPath = start > 0 && text[start - 1] == '/';
      const std::string path = partOfPath ? std::string() : resolve(word);
      out += path.empty() ? word : path;
    }
    return out;
  }

  void qualifyTransform(Transform &transform) {
    if (transform.arguments.empty()) {
      transform.name = qualifyTypeText(transform.name);
    }
    for (std::string &arg : transform.templateArgs) {
      arg = qualifyTypeText(arg);
    }
  }

  void qualifyExpr(Expr &expr) {
    for (Transform &transform : expr.mutableTransformsSpan()) {
      qualifyTransform(transform);
    }
    if (expr.kind() == Expr::Kind::Call) {
      for (std::string &arg : expr.mutableTemplateArgsSpan()) {
        arg = qualifyTypeText(arg);
      }
      if (expr.isBraceConstructor && !expr.isMethodCall) {
        if (const std::string path = resolve(expr.name()); !path.empty()) {
          expr.setName(path);
        }
      }
    }
    for (Expr &arg : expr.mutableArgsSpan()) {
      qualifyExpr(arg);
    }
    for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
      qualifyExpr(arg);
    }
  }

  std::unordered_set<std::string> definedPaths_;
  std::vector<std::string> loadedImports_;
  const std::vector<std::string> *fileImports_ = nullptr;
  std::string namespacePrefix_;
  std::unordered_map<std::string, std::string> cache_;
};

} // namespace

void qualifyStdlibBareTypeNames(Program &program, const ExpandedSource &expandedSource) {
  if (expandedSource.segments.empty()) {
    return;
  }
  const UnitLines unitLines(expandedSource);
  const std::unordered_map<size_t, std::vector<std::string>> unitImports =
      stdlibUnitImports(expandedSource, unitLines);
  if (unitImports.empty()) {
    return;
  }
  StdlibBareTypeQualifier qualifier(program);
  for (Definition &def : program.definitions) {
    if (def.fullPath.rfind("/std/", 0) != 0 || def.sourceLine <= 0) {
      continue;
    }
    const std::optional<size_t> unit = unitLines.unitOf(def.sourceLine);
    if (!unit.has_value()) {
      continue;
    }
    const auto imports = unitImports.find(*unit);
    if (imports == unitImports.end()) {
      continue;
    }
    qualifier.qualify(def, imports->second);
  }
}

} // namespace primec
