#pragma once

#include "primec/ast/Ast.h"
#include "primec/frontend/ExpandedSource.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace primec::lsp {

struct LspPosition {
  int line = 0;      // 0-based
  int character = 0; // 0-based
};

struct LspRange {
  LspPosition start;
  LspPosition end;
};

struct LspDiagnostic {
  std::string file;
  LspRange range;
  int severity = 1; // 1 = Error, 2 = Warning
  std::string code;
  std::string message;
};

struct OutlineSymbol {
  std::string path;
  std::string name;
  std::string kind;
  std::string visibility;
  bool hasSignature = false;
  std::vector<std::string> parameters;
  std::string returns;
  std::string summary;
  bool hasSource = false;
  std::string file;
  LspRange range;
  bool hasDeclaredEffects = false;
  std::vector<std::string> declaredEffects;
  std::vector<std::string> inferredEffects;
  std::vector<std::string> callees;
  std::vector<std::string> callers;
  std::vector<std::string> children;
  std::string purity;
  bool declaredPure = false;
  std::string proofStatus;
  std::string vacuityStatus;
  int64_t trustDebt = 0;
};

struct LspLocation {
  std::string uri;
  LspRange range;
};

struct LspTextEdit {
  LspRange range;
  std::string newText;
};

struct LspCodeAction {
  std::string title;
  std::string kind;
  std::string uri;
  std::vector<LspTextEdit> edits;
};

struct DocumentAnalysis {
  bool succeeded = false;
  std::vector<LspDiagnostic> diagnostics;
  std::vector<OutlineSymbol> symbols;
  Program program;
  ExpandedSource expandedSource;
  bool hasProgram = false;
};

struct DocumentState {
  std::string uri;
  std::string path;
  std::string text;
  int64_t version = 0;
  DocumentAnalysis analysis;
};

class LspWorkspace {
public:
  const DocumentState *
  openDocument(const std::string &uri, const std::string &text, int64_t version);
  const DocumentState *
  updateDocument(const std::string &uri, const std::string &text, int64_t version);
  void closeDocument(const std::string &uri);
  const DocumentState *findDocument(const std::string &uri) const;

  const OutlineSymbol *findDefinitionForPosition(const DocumentState &doc,
                                                 const LspPosition &pos) const;
  const OutlineSymbol *findEnclosingSymbol(const DocumentState &doc, const LspPosition &pos) const;
  std::vector<LspLocation> findReferencesForPosition(const DocumentState &doc,
                                                     const LspPosition &pos,
                                                     bool includeDeclaration) const;
  std::vector<LspCodeAction> collectCodeActions(const DocumentState &doc,
                                                const LspRange &range) const;
  static std::string tokenAtPosition(std::string_view text, const LspPosition &pos);
  static LspRange fullDocumentRange(std::string_view text);

private:
  DocumentAnalysis analyzeDocument(const DocumentState &doc) const;
  std::map<std::string, DocumentState> documents;
};

} // namespace primec::lsp
