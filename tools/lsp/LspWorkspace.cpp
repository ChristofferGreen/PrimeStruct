#include "LspWorkspace.h"

#include "LspJson.h"
#include "LspTransport.h"
#include "primec/frontend/SourceOverrides.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/ProgramOutline.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <sstream>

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

size_t utf8SequenceLength(unsigned char lead) {
  if (lead < 0x80) {
    return 1;
  }
  if ((lead & 0xE0) == 0xC0) {
    return 2;
  }
  if ((lead & 0xF0) == 0xE0) {
    return 3;
  }
  if ((lead & 0xF8) == 0xF0) {
    return 4;
  }
  return 1;
}

int utf16UnitsForUtf8Seq(size_t seqLen) {
  return seqLen == 4 ? 2 : 1;
}

int utf8ByteOffsetToUtf16(std::string_view line, size_t byteOffset) {
  const size_t limit = std::min(byteOffset, line.size());
  size_t i = 0;
  int utf16Units = 0;
  while (i < limit) {
    const size_t seqLen = utf8SequenceLength(static_cast<unsigned char>(line[i]));
    const size_t step = (i + seqLen <= line.size()) ? seqLen : 1;
    utf16Units += utf16UnitsForUtf8Seq(step);
    i += step;
  }
  return utf16Units;
}

size_t utf16OffsetToUtf8Byte(std::string_view line, int utf16Offset, bool &pastEnd) {
  pastEnd = false;
  if (utf16Offset <= 0) {
    return 0;
  }
  size_t i = 0;
  int currentUtf16 = 0;
  while (i < line.size() && currentUtf16 < utf16Offset) {
    const size_t seqLen = utf8SequenceLength(static_cast<unsigned char>(line[i]));
    const size_t step = (i + seqLen <= line.size()) ? seqLen : 1;
    const int units = utf16UnitsForUtf8Seq(step);
    if (currentUtf16 + units > utf16Offset) {
      return i;
    }
    currentUtf16 += units;
    i += step;
  }
  if (currentUtf16 < utf16Offset) {
    pastEnd = true;
  }
  return i;
}

bool lineViewAt(std::string_view text, int zeroBasedLine, std::string_view &outLine) {
  if (zeroBasedLine < 0) {
    return false;
  }
  int currentLine = 0;
  size_t lineStart = 0;
  while (currentLine < zeroBasedLine && lineStart < text.size()) {
    const size_t nl = text.find('\n', lineStart);
    if (nl == std::string_view::npos) {
      return false;
    }
    lineStart = nl + 1;
    ++currentLine;
  }
  if (currentLine != zeroBasedLine) {
    return false;
  }
  size_t lineEnd = text.find('\n', lineStart);
  if (lineEnd == std::string_view::npos) {
    lineEnd = text.size();
  }
  if (lineEnd > lineStart && text[lineEnd - 1] == '\r') {
    --lineEnd;
  }
  outLine = text.substr(lineStart, lineEnd - lineStart);
  return true;
}

int columnToUtf16(const std::string *fileText, int oneBasedLine, int oneBasedCol) {
  const int zeroCol = toZeroBased(oneBasedCol);
  if (fileText == nullptr) {
    return zeroCol;
  }
  std::string_view line;
  if (!lineViewAt(*fileText, toZeroBased(oneBasedLine), line)) {
    return zeroCol;
  }
  return utf8ByteOffsetToUtf16(line, static_cast<size_t>(zeroCol));
}

LspRange spanToRange(const DiagnosticSpan &span, const std::string *fileText) {
  LspRange range;
  range.start.line = toZeroBased(span.line);
  range.start.character = columnToUtf16(fileText, span.line, span.column);
  if (span.endLine > 0) {
    range.end.line = toZeroBased(span.endLine);
    range.end.character = span.endColumn > 0 ? columnToUtf16(fileText, span.endLine, span.endColumn)
                                             : range.start.character + 1;
  } else {
    range.end.line = range.start.line;
    range.end.character = range.start.character + 1;
  }
  return range;
}

LspRange findImportLineRange(std::string_view docText, const std::string &importedPath) {
  const std::filesystem::path imported(importedPath);
  const std::string filename = imported.filename().string();
  const std::string stem = imported.stem().string();
  int lineIndex = 0;
  size_t lineStart = 0;
  while (lineStart <= docText.size()) {
    size_t lineEnd = docText.find('\n', lineStart);
    const bool atEnd = (lineEnd == std::string_view::npos);
    if (atEnd) {
      lineEnd = docText.size();
    }
    std::string_view line = docText.substr(lineStart, lineEnd - lineStart);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (line.find("import") != std::string_view::npos) {
      const bool matchesFile = !filename.empty() && line.find(filename) != std::string_view::npos;
      const bool matchesStem = !stem.empty() && line.find(stem) != std::string_view::npos;
      if (matchesFile || matchesStem) {
        const int endChar = std::max(1, utf8ByteOffsetToUtf16(line, line.size()));
        return {{lineIndex, 0}, {lineIndex, endChar}};
      }
    }
    if (atEnd) {
      break;
    }
    lineStart = lineEnd + 1;
    ++lineIndex;
  }
  return {{0, 0}, {0, 1}};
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

bool isLineColPrefix(char ch) {
  return std::isspace(static_cast<unsigned char>(ch)) != 0 || ch == ':';
}

bool tryParseLineColFromMessage(const std::string &message, int &line, int &col) {
  const char *data = message.data();
  const size_t size = message.size();
  size_t i = 0;
  while (i < size) {
    if (i > 0 && !isLineColPrefix(data[i - 1])) {
      ++i;
      continue;
    }
    if (!std::isdigit(static_cast<unsigned char>(data[i]))) {
      ++i;
      continue;
    }
    const char *lineStart = data + i;
    size_t pos = i;
    while (pos < size && std::isdigit(static_cast<unsigned char>(data[pos]))) {
      ++pos;
    }
    if (pos >= size || data[pos] != ':') {
      i = pos;
      continue;
    }
    const char *lineEnd = data + pos;
    ++pos;
    if (pos >= size || !std::isdigit(static_cast<unsigned char>(data[pos]))) {
      i = pos;
      continue;
    }
    const char *colStart = data + pos;
    while (pos < size && std::isdigit(static_cast<unsigned char>(data[pos]))) {
      ++pos;
    }
    if (pos >= size || data[pos] != ':') {
      i = pos;
      continue;
    }
    const char *colEnd = data + pos;

    int parsedLine = 0;
    int parsedCol = 0;
    const auto lineRes = std::from_chars(lineStart, lineEnd, parsedLine);
    const auto colRes = std::from_chars(colStart, colEnd, parsedCol);
    if (lineRes.ec == std::errc{} && lineRes.ptr == lineEnd && colRes.ec == std::errc{} &&
        colRes.ptr == colEnd) {
      line = parsedLine;
      col = parsedCol;
      return true;
    }
    i = pos + 1;
  }
  return false;
}

std::string annotateImportedMessage(const std::string &message,
                                    const std::string &normalizedFile,
                                    int origLine,
                                    int origCol) {
  std::string locPrefix = normalizedFile;
  if (origLine > 0) {
    locPrefix += ":" + std::to_string(origLine);
    if (origCol > 0) {
      locPrefix += ":" + std::to_string(origCol);
    }
  }
  if (message.find(normalizedFile) == std::string::npos) {
    return locPrefix + ": " + message;
  }
  if (origLine > 0) {
    const std::string lineColTag =
        ":" + std::to_string(origLine) + (origCol > 0 ? ":" + std::to_string(origCol) : "");
    if (message.find(lineColTag) == std::string::npos) {
      return locPrefix + ": " + message;
    }
  }
  return message;
}

std::vector<LspDiagnostic> extractDiagnostics(const CompilePipelineFailureResult &failure,
                                              const DocumentState &doc,
                                              const std::string &baseDir) {
  std::vector<LspDiagnostic> result;
  const char *code = stageDiagnosticCode(failure.failure.stage);
  const auto &info = failure.failure.diagnosticInfo;
  const std::string normalizedDocPath = sourceOverrideKey(normalizeAbsolutePath(doc.path, baseDir));

  auto pushDiagnostic = [&](const DiagnosticSpan &span, bool hasSpan, const std::string &message) {
    LspDiagnostic diag;
    diag.severity = 1;
    diag.code = code;
    diag.message = message;

    const std::string normalizedFile =
        span.file.empty() ? normalizedDocPath
                          : sourceOverrideKey(normalizeAbsolutePath(span.file, baseDir));
    const bool belongsToActiveDoc = span.file.empty() || normalizedFile == normalizedDocPath;

    int origLine = 0;
    int origCol = 0;
    if (hasSpan && span.line > 0) {
      origLine = span.line;
      origCol = span.column;
    } else {
      tryParseLineColFromMessage(message, origLine, origCol);
    }

    if (belongsToActiveDoc) {
      diag.file = doc.path;
      if (hasSpan && span.line > 0) {
        diag.range = spanToRange(span, &doc.text);
      } else if (origLine > 0) {
        diag.range.start = {toZeroBased(origLine), columnToUtf16(&doc.text, origLine, origCol)};
        diag.range.end = {diag.range.start.line, diag.range.start.character + 1};
      }
    } else {
      diag.file = normalizedFile;
      diag.range = findImportLineRange(doc.text, normalizedFile);
      diag.message = annotateImportedMessage(diag.message, normalizedFile, origLine, origCol);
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

using FileTextResolver = std::function<const std::string *(const std::string &)>;

std::vector<OutlineSymbol> parseOutlineSymbols(const std::string &outlineJson,
                                               const std::string &baseDir,
                                               const FileTextResolver &resolveFileText) {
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
      sym.file = sourceOverrideKey(normalizeAbsolutePath(src->stringOr("file"), baseDir));
      const std::string *fileText = resolveFileText ? resolveFileText(sym.file) : nullptr;
      const int line = static_cast<int>(src->intOr("line", 0));
      const int col = static_cast<int>(src->intOr("column", 0));
      const int endLine = static_cast<int>(src->intOr("endLine", line));
      const int endCol = static_cast<int>(src->intOr("endColumn", col + 1));
      sym.range.start = {toZeroBased(line), columnToUtf16(fileText, line, col)};
      sym.range.end = {toZeroBased(endLine),
                       endCol > 0 ? columnToUtf16(fileText, endLine, endCol)
                                  : sym.range.start.character + 1};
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
  documents[uri] = std::move(doc);
  DocumentState &stored = documents[uri];
  stored.analysis = analyzeDocument(stored);
  return &stored;
}

const DocumentState *
LspWorkspace::updateDocument(const std::string &uri, const std::string &text, int64_t version) {
  auto it = documents.find(uri);
  if (it == documents.end()) {
    return openDocument(uri, text, version);
  }
  it->second.text = text;
  it->second.version = version;
  DocumentAnalysis next = analyzeDocument(it->second);
  if (!next.succeeded &&
      (!it->second.analysis.symbols.empty() || !it->second.analysis.outlineJson.empty())) {
    next.symbols = std::move(it->second.analysis.symbols);
    next.outlineJson = std::move(it->second.analysis.outlineJson);
  }
  it->second.analysis = std::move(next);
  return &it->second;
}

void LspWorkspace::closeDocument(const std::string &uri) {
  documents.erase(uri);
}

const DocumentState *LspWorkspace::findDocument(const std::string &uri) const {
  const auto it = documents.find(uri);
  return it == documents.end() ? nullptr : &it->second;
}

DocumentAnalysis LspWorkspace::analyzeDocument(const DocumentState &doc) const {
  DocumentAnalysis analysis;

  std::map<std::string, std::string> overrides;
  for (const auto &[_, openDoc] : documents) {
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

  const std::string baseDir =
      std::filesystem::absolute(doc.path).lexically_normal().parent_path().string();

  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&result)) {
    analysis.succeeded = false;
    analysis.diagnostics = extractDiagnostics(*failure, doc, baseDir);
    return analysis;
  }

  std::map<std::string, std::optional<std::string>> fileTextCache;
  auto resolveFileText = [&](const std::string &path) -> const std::string * {
    if (path.empty()) {
      return nullptr;
    }
    const auto cached = fileTextCache.find(path);
    if (cached != fileTextCache.end()) {
      return cached->second.has_value() ? &*cached->second : nullptr;
    }
    for (const auto &[_, openDoc] : documents) {
      if (openDoc.path == path) {
        return &openDoc.text;
      }
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      fileTextCache.emplace(path, std::nullopt);
      return nullptr;
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    auto [inserted, _] = fileTextCache.emplace(path, oss.str());
    return &*inserted->second;
  };

  const CompilePipelineOutput &output = std::get<CompilePipelineSuccessResult>(result).output;
  analysis.succeeded = true;
  analysis.outlineJson = output.dumpOutput;
  analysis.symbols = parseOutlineSymbols(output.dumpOutput, baseDir, resolveFileText);
  return analysis;
}

std::string LspWorkspace::tokenAtPosition(std::string_view text, const LspPosition &pos) {
  if (pos.line < 0 || pos.character < 0) {
    return {};
  }
  std::string_view line;
  if (!lineViewAt(text, pos.line, line)) {
    return {};
  }
  bool pastEnd = false;
  size_t col = utf16OffsetToUtf8Byte(line, pos.character, pastEnd);
  if (pastEnd || line.empty()) {
    return {};
  }
  if (col == line.size() || !isIdentifierChar(line[col])) {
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
  size_t lineStart = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\n') {
      ++line;
      lineStart = i + 1;
    }
  }
  std::string_view lastLine = text.substr(lineStart);
  if (!lastLine.empty() && lastLine.back() == '\r') {
    lastLine.remove_suffix(1);
  }
  range.end = {line, utf8ByteOffsetToUtf16(lastLine, lastLine.size())};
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
  if (token.empty()) {
    return nullptr;
  }
  const OutlineSymbol *enclosing = findEnclosingSymbol(doc, pos);
  // Prefer callees of the enclosing definition matching the token.
  if (enclosing != nullptr) {
    for (const std::string &callee : enclosing->callees) {
      if (callee == token || callee == "/" + token || leafNameOfPath(callee) == token) {
        for (const OutlineSymbol &sym : doc.analysis.symbols) {
          if (sym.path == callee && sym.hasSource) {
            return &sym;
          }
        }
      }
    }
    if (matchesPathOrLeaf(*enclosing, token)) {
      return enclosing;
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
  return nullptr;
}

} // namespace primec::lsp
