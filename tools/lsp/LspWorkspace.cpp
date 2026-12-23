#include "LspWorkspace.h"

#include "LspJson.h"
#include "LspTransport.h"
#include "primec/frontend/SourceOverrides.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/ProgramOutline.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <regex>

namespace primec::lsp {
namespace {

int toZeroBased(int oneBased) {
  return oneBased > 0 ? oneBased - 1 : 0;
}

bool isIdentifierChar(char ch) {
  return std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_' || ch == '/';
}

std::string leafNameOfPath(const std::string &path) {
  const size_t slash = path.rfind('/');
  if (slash == std::string::npos || slash + 1 >= path.size()) {
    return path;
  }
  return path.substr(slash + 1);
}

std::string normalizeAbsolutePath(const std::string &path, const std::string &baseDir) {
  if (path.empty()) {
    return {};
  }
  std::filesystem::path p(path);
  if (p.is_relative() && !baseDir.empty()) {
    p = std::filesystem::path(baseDir) / p;
  }
  return p.lexically_normal().generic_string();
}

LspRange spanToRange(const DiagnosticSpan &span) {
  LspRange range;
  range.start.line = toZeroBased(span.line);
  range.start.character = toZeroBased(span.column);
  if (span.endLine > 0) {
    range.end.line = toZeroBased(span.endLine);
    range.end.character =
        span.endColumn > 0 ? toZeroBased(span.endColumn) : range.start.character + 1;
  } else {
    range.end.line = range.start.line;
    range.end.character = range.start.character + 1;
  }
  return range;
}

const char *stageDiagnosticCode(CompilePipelineErrorStage stage) {
  switch (stage) {
  case CompilePipelineErrorStage::Import:
    return "import_error";
  case CompilePipelineErrorStage::Transform:
    return "transform_error";
  case CompilePipelineErrorStage::Parse:
    return "parse_error";
  case CompilePipelineErrorStage::UnsupportedDumpStage:
    return "unsupported_dump_stage";
  case CompilePipelineErrorStage::DumpDefinition:
    return "dump_definition_error";
  case CompilePipelineErrorStage::Semantic:
    return "semantic_error";
  case CompilePipelineErrorStage::None:
    break;
  }
  return "compile_error";
}

bool tryParseLineColFromMessage(const std::string &message, int &line, int &col) {
  static const std::regex kLineColPattern(R"((?:^|[\s:])(\d+):(\d+):)");
  std::smatch match;
  if (std::regex_search(message, match, kLineColPattern)) {
    line = std::stoi(match[1].str());
    col = std::stoi(match[2].str());
    return true;
  }
  return false;
}

std::vector<LspDiagnostic> extractDiagnostics(const CompilePipelineFailureResult &failure,
                                              const std::string &docPath) {
  std::vector<LspDiagnostic> result;
  const char *code = stageDiagnosticCode(failure.failure.stage);
  const auto &info = failure.failure.diagnosticInfo;

  auto pushDiagnostic = [&](const DiagnosticSpan &span, bool hasSpan, const std::string &message) {
    LspDiagnostic diag;
    diag.severity = 1;
    diag.code = code;
    diag.message = message;
    diag.file = span.file.empty() ? docPath : span.file;
    if (hasSpan && span.line > 0) {
      diag.range = spanToRange(span);
    } else {
      int parsedLine = 0;
      int parsedCol = 0;
      if (tryParseLineColFromMessage(message, parsedLine, parsedCol)) {
        diag.range.start = {toZeroBased(parsedLine), toZeroBased(parsedCol)};
        diag.range.end = {diag.range.start.line, diag.range.start.character + 1};
      }
    }
    result.push_back(std::move(diag));
  };

  if (!info.records.empty()) {
    for (const DiagnosticSinkRecord &rec : info.records) {
      pushDiagnostic(rec.primarySpan,
                     rec.hasPrimarySpan,
                     rec.message.empty() ? failure.failure.message : rec.message);
    }
  } else if (!failure.failure.message.empty()) {
    pushDiagnostic(info.primarySpan, info.hasPrimarySpan, failure.failure.message);
  }
  return result;
}

std::vector<std::string> jsonStringArray(const JsonValue *val) {
  std::vector<std::string> out;
  if (val == nullptr || !val->isArray()) {
    return out;
  }
  out.reserve(val->asArray().size());
  for (const JsonValue &item : val->asArray()) {
    if (item.isString()) {
      out.push_back(item.asString());
    }
  }
  return out;
}

std::vector<OutlineSymbol> parseOutlineSymbols(const std::string &outlineJson,
                                               const std::string &baseDir) {
  std::vector<OutlineSymbol> symbols;
  JsonValue root;
  std::string error;
  if (!parseJson(outlineJson, root, error) || !root.isObject()) {
    return symbols;
  }
  const JsonValue *defs = root.find("definitions");
  if (defs == nullptr || !defs->isArray()) {
    return symbols;
  }
  for (const JsonValue &entry : defs->asArray()) {
    if (!entry.isObject()) {
      continue;
    }
    OutlineSymbol sym;
    sym.path = entry.stringOr("path");
    sym.name = leafNameOfPath(sym.path);
    sym.kind = entry.stringOr("kind");
    sym.visibility = entry.stringOr("visibility");
    sym.summary = entry.stringOr("summary");
    if (const JsonValue *sig = entry.find("signature"); sig != nullptr && sig->isObject()) {
      sym.hasSignature = true;
      sym.parameters = jsonStringArray(sig->find("parameters"));
      sym.returns = sig->stringOr("returns");
    }
    if (const JsonValue *src = entry.find("source"); src != nullptr && src->isObject()) {
      sym.hasSource = true;
      sym.file = normalizeAbsolutePath(src->stringOr("file"), baseDir);
      const int line = static_cast<int>(src->intOr("line", 0));
      const int col = static_cast<int>(src->intOr("column", 0));
      const int endLine = static_cast<int>(src->intOr("endLine", line));
      const int endCol = static_cast<int>(src->intOr("endColumn", col + 1));
      sym.range.start = {toZeroBased(line), toZeroBased(col)};
      sym.range.end = {toZeroBased(endLine),
                       endCol > 0 ? toZeroBased(endCol) : sym.range.start.character + 1};
    }
    if (const JsonValue *eff = entry.find("effects"); eff != nullptr && eff->isObject()) {
      if (const JsonValue *decl = eff->find("declared"); decl != nullptr && decl->isArray()) {
        sym.hasDeclaredEffects = true;
        sym.declaredEffects = jsonStringArray(decl);
      }
      sym.inferredEffects = jsonStringArray(eff->find("inferred"));
    }
    sym.callees = jsonStringArray(entry.find("callees"));
    sym.callers = jsonStringArray(entry.find("callers"));
    sym.children = jsonStringArray(entry.find("children"));
    sym.purity = entry.stringOr("purity");
    if (const JsonValue *pureVal = entry.find("pure"); pureVal != nullptr && pureVal->isBool()) {
      sym.declaredPure = pureVal->asBool();
    }
    sym.proofStatus = entry.stringOr("proof_status", "none");
    sym.vacuityStatus = entry.stringOr("vacuity_status", "none");
    sym.trustDebt = entry.intOr("trust_debt", 0);
    symbols.push_back(std::move(sym));
  }
  return symbols;
}

bool positionInRange(const LspPosition &pos, const LspRange &range) {
  if (pos.line < range.start.line || pos.line > range.end.line) {
    return false;
  }
  if (pos.line == range.start.line && pos.character < range.start.character) {
    return false;
  }
  if (pos.line == range.end.line && pos.character > range.end.character) {
    return false;
  }
  return true;
}

bool matchesPathOrLeaf(const OutlineSymbol &sym, const std::string &token) {
  if (token.empty()) {
    return false;
  }
  if (sym.path == token || sym.path == "/" + token) {
    return true;
  }
  if (token.front() != '/' && sym.name == token) {
    return true;
  }
  return false;
}

} // namespace

const DocumentState *
LspWorkspace::openDocument(const std::string &uri, const std::string &text, int64_t version) {
  DocumentState doc;
  doc.uri = uri;
  doc.path = sourceOverrideKey(fileUriToPath(uri));
  doc.text = text;
  doc.version = version;
  documents_[uri] = std::move(doc);
  DocumentState &stored = documents_[uri];
  stored.analysis = analyzeDocument(stored);
  return &stored;
}

const DocumentState *
LspWorkspace::updateDocument(const std::string &uri, const std::string &text, int64_t version) {
  auto it = documents_.find(uri);
  if (it == documents_.end()) {
    return openDocument(uri, text, version);
  }
  it->second.text = text;
  it->second.version = version;
  it->second.analysis = analyzeDocument(it->second);
  return &it->second;
}

void LspWorkspace::closeDocument(const std::string &uri) {
  documents_.erase(uri);
}

const DocumentState *LspWorkspace::findDocument(const std::string &uri) const {
  const auto it = documents_.find(uri);
  return it == documents_.end() ? nullptr : &it->second;
}

DocumentAnalysis LspWorkspace::analyzeDocument(const DocumentState &doc) const {
  DocumentAnalysis analysis;

  std::map<std::string, std::string> overrides;
  for (const auto &[_, openDoc] : documents_) {
    overrides[sourceOverrideKey(openDoc.path)] = openDoc.text;
  }
  const ScopedSourceOverrides scope(std::move(overrides));

  Options options;
  options.inputPath = doc.path;
  options.emitKind = "outline";
  options.skipSemanticProductForNonConsumingPath = false;
  addDefaultStdlibInclude(doc.path, options.importPaths);

  CompilePipelineRunConfig runConfig;
  runConfig.skipSemanticProductForNonConsumingPath = false;
  runConfig.skipOutlineEmit = false;

  CompilePipelineErrorStage errorStage = CompilePipelineErrorStage::None;
  std::string error;
  CompilePipelineDiagnosticInfo diagnosticInfo;
  CompilePipelineResult result =
      runCompilePipelineResult(options, runConfig, errorStage, error, &diagnosticInfo);

  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&result)) {
    analysis.succeeded = false;
    analysis.diagnostics = extractDiagnostics(*failure, doc.path);
    return analysis;
  }

  const CompilePipelineOutput &output = std::get<CompilePipelineSuccessResult>(result).output;
  analysis.succeeded = true;
  analysis.outlineJson = output.dumpOutput;
  const std::string baseDir =
      std::filesystem::absolute(doc.path).lexically_normal().parent_path().string();
  analysis.symbols = parseOutlineSymbols(output.dumpOutput, baseDir);
  return analysis;
}

std::string LspWorkspace::tokenAtPosition(std::string_view text, const LspPosition &pos) {
  if (pos.line < 0 || pos.character < 0) {
    return {};
  }
  int currentLine = 0;
  size_t lineStart = 0;
  while (currentLine < pos.line && lineStart < text.size()) {
    const size_t nl = text.find('\n', lineStart);
    if (nl == std::string_view::npos) {
      return {};
    }
    lineStart = nl + 1;
    ++currentLine;
  }
  if (currentLine != pos.line) {
    return {};
  }
  size_t lineEnd = text.find('\n', lineStart);
  if (lineEnd == std::string_view::npos) {
    lineEnd = text.size();
  }
  if (lineEnd > lineStart && text[lineEnd - 1] == '\r') {
    --lineEnd;
  }
  const std::string_view line = text.substr(lineStart, lineEnd - lineStart);
  size_t col = static_cast<size_t>(pos.character);
  if (col >= line.size()) {
    if (line.empty()) {
      return {};
    }
    col = line.size() - 1;
  }
  if (!isIdentifierChar(line[col])) {
    if (col > 0 && isIdentifierChar(line[col - 1])) {
      --col;
    } else {
      return {};
    }
  }
  size_t start = col;
  while (start > 0 && isIdentifierChar(line[start - 1])) {
    --start;
  }
  size_t end = col + 1;
  while (end < line.size() && isIdentifierChar(line[end])) {
    ++end;
  }
  std::string token(line.substr(start, end - start));
  while (!token.empty() && token.back() == '/') {
    token.pop_back();
  }
  return token;
}

LspRange LspWorkspace::fullDocumentRange(std::string_view text) {
  LspRange range;
  range.start = {0, 0};
  int line = 0;
  int col = 0;
  for (char ch : text) {
    if (ch == '\n') {
      ++line;
      col = 0;
    } else {
      ++col;
    }
  }
  range.end = {line, col};
  return range;
}

const OutlineSymbol *LspWorkspace::findEnclosingSymbol(const DocumentState &doc,
                                                       const LspPosition &pos) const {
  const OutlineSymbol *best = nullptr;
  for (const OutlineSymbol &sym : doc.analysis.symbols) {
    if (!sym.hasSource || sym.kind == "namespace") {
      continue;
    }
    if (sym.file != doc.path || !positionInRange(pos, sym.range)) {
      continue;
    }
    if (best == nullptr || (sym.range.end.line - sym.range.start.line) <=
                               (best->range.end.line - best->range.start.line)) {
      best = &sym;
    }
  }
  return best;
}

const OutlineSymbol *LspWorkspace::findDefinitionForPosition(const DocumentState &doc,
                                                             const LspPosition &pos) const {
  const std::string token = tokenAtPosition(doc.text, pos);
  if (!token.empty()) {
    // Prefer callees of the enclosing definition matching the token.
    if (const OutlineSymbol *enclosing = findEnclosingSymbol(doc, pos)) {
      for (const std::string &callee : enclosing->callees) {
        if (callee == token || callee == "/" + token || leafNameOfPath(callee) == token) {
          for (const OutlineSymbol &sym : doc.analysis.symbols) {
            if (sym.path == callee && sym.hasSource) {
              return &sym;
            }
          }
        }
      }
    }
    // Prefer exact full-path match with source location.
    for (const OutlineSymbol &sym : doc.analysis.symbols) {
      if (sym.hasSource && sym.kind != "namespace" &&
          (sym.path == token || sym.path == "/" + token)) {
        return &sym;
      }
    }
    // Prefer same-file leaf match.
    for (const OutlineSymbol &sym : doc.analysis.symbols) {
      if (sym.hasSource && sym.kind != "namespace" && sym.file == doc.path &&
          matchesPathOrLeaf(sym, token)) {
        return &sym;
      }
    }
    // Fallback to any symbol with source matching leaf.
    for (const OutlineSymbol &sym : doc.analysis.symbols) {
      if (sym.hasSource && sym.kind != "namespace" && matchesPathOrLeaf(sym, token)) {
        return &sym;
      }
    }
  }
  return findEnclosingSymbol(doc, pos);
}

} // namespace primec::lsp
