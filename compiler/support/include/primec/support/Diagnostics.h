#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace primec {

enum class DiagnosticCode {
  ArgumentError,
  ImportError,
  TransformError,
  ParseError,
  UnsupportedDumpStage,
  SemanticError,
  LoweringError,
  IrSerializeError,
  EmitError,
  OutputError,
  RuntimeError,
};

enum class DiagnosticStabilityTier {
  Stable,
  Implementation,
};

struct DiagnosticStabilityContract {
  DiagnosticStabilityTier code = DiagnosticStabilityTier::Stable;
  DiagnosticStabilityTier message = DiagnosticStabilityTier::Implementation;
  DiagnosticStabilityTier primarySpan = DiagnosticStabilityTier::Implementation;
  DiagnosticStabilityTier notes = DiagnosticStabilityTier::Implementation;
};

struct DiagnosticSpan {
  std::string file;
  int line = 0;
  int column = 0;
  int endLine = 0;
  int endColumn = 0;
};

struct DiagnosticRelatedSpan {
  DiagnosticSpan span;
  std::string label;
};

struct DiagnosticSinkRecord {
  std::string message;
  DiagnosticSpan primarySpan;
  std::vector<DiagnosticRelatedSpan> relatedSpans;
  bool hasPrimarySpan = false;
};

struct DiagnosticSinkContext {
  DiagnosticSpan primarySpan;
  std::vector<DiagnosticRelatedSpan> relatedSpans;
  bool hasPrimarySpan = false;
};

struct DiagnosticSinkReport {
  std::string message;
  DiagnosticSpan primarySpan;
  std::vector<DiagnosticRelatedSpan> relatedSpans;
  bool hasPrimarySpan = false;
  std::vector<DiagnosticSinkRecord> records;
};

class DiagnosticSink {
public:
  explicit DiagnosticSink(DiagnosticSinkReport *report = nullptr) : report_(report) {}

  void reset();
  bool enabled() const { return report_ != nullptr; }

  void clearContext();
  DiagnosticSinkContext saveContext() const;
  void restoreContext(DiagnosticSinkContext context);
  void capturePrimarySpanIfUnset(const DiagnosticSpan &span);
  void capturePrimarySpanIfUnset(int line, int column, std::string_view file = {});
  void addRelatedSpan(const DiagnosticRelatedSpan &span);
  void addRelatedSpan(int line, int column, std::string label, std::string_view file = {});

  void setSummary(std::string message);
  DiagnosticSinkRecord makeRecord(std::string message) const;
  void setRecords(std::vector<DiagnosticSinkRecord> records);

private:
  DiagnosticSinkReport *report_ = nullptr;
};

// A text change that resolves a diagnostic: the span to replace and the text that replaces it.
struct DiagnosticFix {
  DiagnosticSpan span;
  std::string replacement;
};

struct DiagnosticRecord {
  std::string code;
  std::string message;
  std::string severity = "error";
  DiagnosticSpan primarySpan;
  std::vector<DiagnosticRelatedSpan> relatedSpans;
  std::vector<std::string> notes;
  // Written as `fixes` after `notes`, and only when there is one, so a diagnostic without a fix keeps its JSON.
  std::vector<DiagnosticFix> fixes;
  // A JSON object, written as `proof` after `notes` and only when there is one (`primec --prove --emit-diagnostics`:
  // docs/spec/integration-and-tooling.md, Proofs), so every other diagnostic keeps its JSON.
  std::string proof;
};

inline constexpr std::string_view VariadicArgsReferenceForwardingDiagnosticMessage =
    "variadic args<Reference<T>> requires reference values or location(...) forwarding";

std::string diagnosticCodeString(DiagnosticCode code);

std::string diagnosticStabilityTierString(DiagnosticStabilityTier tier);

DiagnosticStabilityContract diagnosticStabilityContract(DiagnosticCode code);
DiagnosticStabilityContract diagnosticStabilityContract(DiagnosticCode code,
                                                        std::string_view message);

DiagnosticRecord makeDiagnosticRecord(DiagnosticCode code,
                                      const std::string &message,
                                      const std::string &inputPath,
                                      const std::vector<std::string> &notes = {},
                                      const DiagnosticSpan *primarySpan = nullptr,
                                      const std::vector<DiagnosticRelatedSpan> &relatedSpans = {});

std::string encodeDiagnosticsJson(const std::vector<DiagnosticRecord> &diagnostics);

std::string formatDiagnosticText(const DiagnosticRecord &diagnostic,
                                 const std::string &messagePrefix = {},
                                 const std::string *sourceText = nullptr);

std::string formatDiagnosticsText(const std::vector<DiagnosticRecord> &diagnostics,
                                  const std::string &messagePrefix = {},
                                  const std::string *sourceText = nullptr);

// The text a span's snippet is cut from: the text of the file the span names, whose line numbers are the span's (a
// span in an imported file is a line of that file, not of the primary file). Null gives the span no snippet.
using DiagnosticSnippetSources = std::function<const std::string *(const DiagnosticSpan &)>;

std::string formatDiagnosticTextWithSources(const DiagnosticRecord &diagnostic,
                                            const std::string &messagePrefix,
                                            const DiagnosticSnippetSources &sources);

std::string formatDiagnosticsTextWithSources(const std::vector<DiagnosticRecord> &diagnostics,
                                             const std::string &messagePrefix,
                                             const DiagnosticSnippetSources &sources);

} // namespace primec
