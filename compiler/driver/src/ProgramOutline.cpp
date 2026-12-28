#include "primec/pipeline/ProgramOutline.h"

#include "primec/semantics/PurityAnalysis.h"
#include "primec/semantics/PurityAssertions.h"
#include "primec/semantics/TestTransform.h"
#include "primec/semantics/SemanticsSummaryTransform.h"
#include "primec/semantics/SemanticsValidateTransforms.h"
#include "DeclarationText.h"
#include "DefinitionHash.h"
#include "DefinitionReferences.h"
#include "InterfaceGenerics.h"
#include "OutlineLevel.h"

#include "primec/pipeline/OutlineCoverage.h"
#include "primec/pipeline/OutlineTrust.h"
#include "primec/support/Json.h"
#include "primec/support/SourceLocationMapper.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>

namespace primec {
namespace {

// The part of a closure's path that follows the definition it was written in.
constexpr const char *LambdaPathMarker = "__lambda";

bool hasTransform(const std::vector<Transform> &transforms, const char *name) {
  return std::any_of(transforms.begin(), transforms.end(), [&](const Transform &transform) {
    return transform.name == name;
  });
}

bool isHexDigits(const std::string &text, size_t from) {
  if (from >= text.size()) {
    return false;
  }
  for (size_t i = from; i < text.size(); ++i) {
    if (std::isxdigit(static_cast<unsigned char>(text[i])) == 0) {
      return false;
    }
  }
  return true;
}

// `/keep__tead9077f04525e0f/run` -> `/keep/run`: every template instance is reported under its template.
std::string stripInstanceSuffixes(const std::string &path) {
  std::string out;
  size_t start = 0;
  while (start < path.size()) {
    size_t end = path.find('/', start + 1);
    if (end == std::string::npos) {
      end = path.size();
    }
    std::string segment = path.substr(start, end - start);
    const size_t marker = segment.find("__t");
    if (marker != std::string::npos && marker > 1 && isHexDigits(segment, marker + 3)) {
      segment.resize(marker);
    }
    out += segment;
    start = end;
  }
  return out;
}

// The path a definition or call target is reported under: closures belong to the definition they were written in and
// template instances to their template. Empty for a closure whose owner is not known.
std::string outlinePathOf(const std::string &path) {
  std::string owner = path;
  const size_t lambda = owner.find(LambdaPathMarker);
  if (lambda != std::string::npos) {
    owner.resize(lambda);
    while (!owner.empty() && owner.back() == '/') {
      owner.pop_back();
    }
  }
  return stripInstanceSuffixes(owner);
}

// The boxes of `Function<R, A...>` values and the routines the compiler writes for them have no source of their own.
bool isGeneratedFunctionBox(const Definition &definition) {
  return definition.fullPath.rfind("/__Function", 0) == 0 ||
         definition.fullPath.rfind("/__fn_", 0) == 0;
}

// What the semantic product knows about the definitions, by path.
struct ProductFacts {
  std::unordered_map<std::string, std::string> returnTypes;
  std::unordered_map<std::string, std::string> categories;
  std::unordered_map<std::string, std::string> summaries;
};

ProductFacts collectProductFacts(const SemanticProgram &semanticProgram) {
  ProductFacts facts;
  for (const SemanticProgramReturnFact &fact : semanticProgram.returnFacts) {
    const std::string path(semanticProgramReturnFactDefinitionPath(semanticProgram, fact));
    facts.returnTypes.emplace(
        path, fact.bindingTypeText.empty() ? fact.returnKind : fact.bindingTypeText);
  }
  for (const SemanticProgramTypeMetadata &type : semanticProgram.typeMetadata) {
    facts.categories.emplace(type.fullPath, type.category);
  }
  for (const SemanticProgramSumTypeMetadata &sum : semanticProgram.sumTypeMetadata) {
    facts.categories.emplace(sum.fullPath, "sum");
  }
  for (const SemanticProgramDefinition &definition : semanticProgram.definitions) {
    if (!definition.summary.empty()) {
      facts.summaries.emplace(definition.fullPath, definition.summary);
    }
  }
  return facts;
}

struct OutlineSource {
  std::string unit;
  std::string file;
  int line = 0;
  int column = 0;
  // The `}` that closes the definition; 0 when it is not in the same file.
  int endLine = 0;
  int endColumn = 0;
  // The path the compiler read the file from, absolute and normal: what the lint's files are keyed by.
  std::string absoluteFile = {};
};

// One entry of the outline: a definition, or a namespace (a written one or the prefix of a path).
struct OutlineNode {
  std::string path;
  std::string kind;
  std::string visibility;
  bool hasSignature = false;
  std::vector<std::string> parameters;
  std::string returns;
  std::string summary;
  std::optional<OutlineSource> source;
  bool declaresEffects = false;
  std::set<std::string> declaredEffects;
  std::set<std::string> inferredEffects;
  // The purity level (semantics::PurityLevel) and the definition responsible for it; empty cause when pure.
  int purity = 0;
  std::string purityCause;
  // Whether the definition carries `[pure]`.
  bool declaredPure = false;
  // Whether the definition carries `[test]`.
  bool declaredTest = false;
  std::set<std::string> callees;
  std::set<std::string> callers;
  std::set<std::string> children;
  size_t descendants = 0;
  // The raisable and the low-level constructs (OutlineLevel.h) in the definition's own text; an entry with children also
  // counts what is beneath it once the outline is aggregated. Written only when the lint ran.
  int raisable = 0;
  int lowLevel = 0;
  // The instructions reached by the tests (OutlineCoverage.h); an entry with children also counts what is beneath it.
  // Set only when the outline was made with a coverage document, and for a definition or namespace the document knows.
  std::optional<OutlineCoverageEntry> coverage;
  // The machine trust (OutlineTrust.h) of a function or method, or of the lowest one beneath an entry, and the function that
  // sets it. -1 when nothing here has one (a test, a type without methods). Set only with a coverage document, which `tested`
  // needs.
  int trust = -1;
  std::string trustCause;
  // True for a stdlib definition: it is listed when the program's own definitions reach it.
  bool isStdlib = false;
  // The template instances reported under this entry.
  size_t instances = 0;
  // The template parameters of a generic definition, as written.
  std::vector<std::string> templateParameters;
  // The hashes of the definition; a namespace has none.
  std::optional<DefinitionHashes> hashes;
  // The runtime contracts of the definition, `require` first and then `ensure`, as written (kind and predicate text).
  std::vector<std::pair<std::string, std::string>> contracts;
  // Formal verification metadata (docs/architecture/FormalVerificationPlan.md, section 4.2).
  OutlineProofStatus proofStatus = OutlineProofStatus::None;
  int proofBound = 0;
  bool hasProofStatus = false;
  OutlineVacuityStatus vacuityStatus = OutlineVacuityStatus::None;
  bool hasProve = false;
  int boundedN = 0;
  int assumeCount = 0;
  int trustDebt = 0;
};

int parseBoundedArg(const Transform &prove) {
  if (prove.arguments.size() != 1) {
    return 0;
  }
  const std::string &text = prove.arguments.front();
  constexpr std::string_view Prefix = "bounded(";
  if (text.size() <= Prefix.size() + 1 || text.compare(0, Prefix.size(), Prefix) != 0 ||
      text.back() != ')') {
    return 0;
  }
  std::string digits;
  for (size_t i = Prefix.size();
       i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) != 0;
       ++i) {
    digits += text[i];
  }
  return digits.empty() || digits.size() > 6 ? 0 : std::stoi(digits);
}

const Transform *
effectiveProveTransform(const Definition &definition,
                        const std::unordered_map<std::string, const Definition *> &byPath) {
  for (const Transform &transform : definition.transforms) {
    if (transform.name == "prove") {
      return &transform;
    }
  }
  std::string scope = definition.fullPath;
  for (size_t slash = scope.rfind('/'); slash != std::string::npos && slash > 0;
       slash = scope.rfind('/')) {
    scope = scope.substr(0, slash);
    const auto found = byPath.find(scope);
    if (found == byPath.end() || !hasTransform(found->second->transforms, "namespace")) {
      continue;
    }
    for (const Transform &transform : found->second->transforms) {
      if (transform.name == "prove") {
        return &transform;
      }
    }
  }
  return nullptr;
}

int countAssumeCallsInExpr(const Expr &expr) {
  int count = 0;
  if (expr.isCall() && expr.name() == "assume") {
    ++count;
  }
  for (const Expr &arg : expr.args()) {
    count += countAssumeCallsInExpr(arg);
  }
  for (const Expr &body : expr.bodyArguments()) {
    count += countAssumeCallsInExpr(body);
  }
  for (const Expr &capture : expr.lambdaInitCaptures()) {
    count += countAssumeCallsInExpr(capture);
  }
  return count;
}

int countAssumeCalls(const Definition &definition) {
  int count = 0;
  for (const Expr &parameter : definition.parameters) {
    count += countAssumeCallsInExpr(parameter);
  }
  for (const Expr &statement : definition.statements) {
    count += countAssumeCallsInExpr(statement);
  }
  if (definition.returnExpr.has_value()) {
    count += countAssumeCallsInExpr(*definition.returnExpr);
  }
  return count;
}

// The `require(...)` and `ensure(...)` predicates of a definition, in the order they are written.
std::vector<std::pair<std::string, std::string>> contractsOf(const Definition &definition) {
  std::vector<std::pair<std::string, std::string>> contracts;
  for (const char *kind : {"require", "ensure"}) {
    for (const Transform &transform : definition.transforms) {
      if (transform.name == kind && transform.templateArgs.empty()) {
        for (const std::string &predicate : transform.arguments) {
          contracts.emplace_back(kind, predicate);
        }
      }
    }
  }
  return contracts;
}

// The unit kind of a source position, or Unknown when the position maps nowhere.
std::optional<SourceUnitLocation> locate(const SourceLocationMapper &mapper, int line, int column) {
  if (line <= 0) {
    return std::nullopt;
  }
  return mapper.mapExpandedSourceLocation(line, column);
}

// A file name without the machine: the primary and imported sources relative to the base directory, and a stdlib file
// from the `std` directory on.
std::string
displayFile(const std::string &file, SourceUnitKind kind, const std::string &baseDirectory) {
  if (kind == SourceUnitKind::Stdlib) {
    const size_t stdlib = file.rfind("/stdlib/");
    return stdlib == std::string::npos ? file
                                       : file.substr(stdlib + std::string("/stdlib/").size());
  }
  if (!baseDirectory.empty() && file.size() > baseDirectory.size() + 1 &&
      file.compare(0, baseDirectory.size(), baseDirectory) == 0 &&
      file[baseDirectory.size()] == '/') {
    return file.substr(baseDirectory.size() + 1);
  }
  return file;
}

// The `source` of a definition whose name is at `location`: the end is the closing `}` when it maps to the same file.
OutlineSource outlineSourceOf(const Definition &definition,
                              const SourceUnitLocation &location,
                              const SourceLocationMapper &mapper,
                              const ProgramOutlineOptions &options) {
  OutlineSource source{std::string(sourceUnitKindName(location.unitKind)),
                       displayFile(location.file, location.unitKind, options.baseDirectory),
                       location.line,
                       location.column};
  source.absoluteFile =
      std::filesystem::absolute(location.file).lexically_normal().generic_string();
  const std::optional<SourceUnitLocation> end =
      locate(mapper, definition.sourceEndLine, definition.sourceEndColumn);
  if (end.has_value() && end->unitId == location.unitId && end->file == location.file) {
    source.endLine = end->line;
    source.endColumn = end->column;
  }
  return source;
}

std::string visibilityOf(const Definition &definition) {
  if (hasTransform(definition.transforms, "namespace")) {
    return "";
  }
  return hasTransform(definition.transforms, "public") &&
                 !hasTransform(definition.transforms, "private")
             ? "public"
             : "private";
}

// An enum is expanded to a struct with one `value` field and a static constant of its own type per value.
bool isExpandedEnum(const Definition &definition) {
  size_t constants = 0;
  size_t fields = 0;
  for (const Expr &statement : definition.statements) {
    if (!statement.isBinding) {
      return false;
    }
    if (!hasTransform(statement.transforms(), "static")) {
      if (statement.name() != "value") {
        return false;
      }
      ++fields;
    } else if (hasTransform(statement.transforms(), definition.fullPath.c_str())) {
      ++constants;
    } else {
      return false;
    }
  }
  return fields == 1 && constants > 0;
}

std::string kindOf(const Definition &definition,
                   const ProductFacts &facts,
                   const std::unordered_map<std::string, std::string> &categoryOfPath) {
  if (hasTransform(definition.transforms, "namespace")) {
    return "namespace";
  }
  const auto category = facts.categories.find(definition.fullPath);
  if (category != facts.categories.end()) {
    if (category->second == "sum") {
      return "sum";
    }
    return category->second == "enum" || isExpandedEnum(definition) ? "enum" : "struct";
  }
  if (hasTransform(definition.transforms, "struct")) {
    return "struct";
  }
  if (definition.isNested) {
    const auto parent = categoryOfPath.find(parentDefinitionPath(definition.fullPath));
    if (parent != categoryOfPath.end()) {
      return "method";
    }
  }
  return "function";
}

// The callees of a definition: the definitions its body calls, by the path the validator resolved.
class CallCollector {
public:
  explicit CallCollector(std::set<std::string> &callees) : callees_(callees) {
  }

  void add(const Definition &definition) {
    for (const Expr &parameter : definition.parameters) {
      addExpr(parameter);
    }
    for (const Expr &statement : definition.statements) {
      addExpr(statement);
    }
    if (definition.returnExpr.has_value()) {
      addExpr(*definition.returnExpr);
    }
  }

private:
  void addExpr(const Expr &expr) {
    if (!expr.resolvedCallPath().empty()) {
      callees_.insert(outlinePathOf(expr.resolvedCallPath()));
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

  std::set<std::string> &callees_;
};

// Keeps the worse purity level; on a tie the cause that sorts first, so the outline does not depend on visiting order.
void foldPurity(OutlineNode &node, int level, const std::string &cause) {
  if (level > node.purity || (level == node.purity && level > 0 && cause < node.purityCause)) {
    node.purity = level;
    node.purityCause = cause;
  }
}

void foldInto(OutlineNode &node, const OutlineNode &other) {
  foldPurity(node, other.purity, other.purityCause);
  node.declaredPure = node.declaredPure || other.declaredPure;
  node.declaredTest = node.declaredTest || other.declaredTest;
  node.declaredEffects.insert(other.declaredEffects.begin(), other.declaredEffects.end());
  node.declaresEffects = node.declaresEffects || other.declaresEffects;
  node.inferredEffects.insert(other.inferredEffects.begin(), other.inferredEffects.end());
  node.callees.insert(other.callees.begin(), other.callees.end());
  if (node.summary.empty()) {
    node.summary = other.summary;
  }
  node.instances += other.instances;
}

// The entries of the definitions of the program, keyed by the path they are reported under.
std::map<std::string, OutlineNode> collectDefinitionNodes(const Program &program,
                                                          const ProductFacts &facts,
                                                          const SourceLocationMapper &mapper,
                                                          const ProgramOutlineOptions &options,
                                                          std::string &error) {
  std::unordered_map<std::string, std::string> categoryOfPath;
  for (const auto &[path, category] : facts.categories) {
    categoryOfPath.emplace(path, category);
  }
  std::map<std::string, OutlineNode> nodes;
  // Definitions are visited in path order so the entry a template's instances fold into does not depend on the order
  // the compiler produced them in.
  std::vector<const Definition *> ordered;
  for (const Definition &definition : program.definitions) {
    ordered.push_back(&definition);
  }
  std::sort(ordered.begin(), ordered.end(), [](const Definition *left, const Definition *right) {
    return left->fullPath < right->fullPath;
  });
  for (const Definition *definition : ordered) {
    if ((options.omitEntry && definition->fullPath == options.entryPath) ||
        isGeneratedFunctionBox(*definition)) {
      continue;
    }
    const std::string path = outlinePathOf(definition->fullPath);
    if (path.empty() || definition->fullPath.find(LambdaPathMarker) != std::string::npos) {
      continue;
    }
    const std::optional<SourceUnitLocation> location =
        locate(mapper, definition->sourceLine, definition->sourceColumn);
    if (!location.has_value() || location->unitKind == SourceUnitKind::Generated ||
        location->unitKind == SourceUnitKind::Unknown) {
      continue;
    }
    OutlineNode node;
    node.path = path;
    node.instances = path != definition->fullPath ? 1 : 0;
    node.kind = kindOf(*definition, facts, categoryOfPath);
    node.visibility = visibilityOf(*definition);
    node.isStdlib = location->unitKind == SourceUnitKind::Stdlib;
    node.source = outlineSourceOf(*definition, *location, mapper, options);
    const auto summary = facts.summaries.find(definition->fullPath);
    if (summary != facts.summaries.end()) {
      node.summary = summary->second;
    }
    if (node.kind == "function" || node.kind == "method") {
      node.hasSignature = true;
      for (const Expr &parameter : definition->parameters) {
        node.parameters.push_back(declarationParameterText(parameter));
      }
      const auto returnType = facts.returnTypes.find(definition->fullPath);
      if (returnType != facts.returnTypes.end()) {
        node.returns = returnType->second;
      } else if (const auto declared = std::find_if(definition->transforms.begin(),
                                                    definition->transforms.end(),
                                                    [](const Transform &transform) {
                                                      return transform.name == "return" &&
                                                             !transform.templateArgs.empty();
                                                    });
                 declared != definition->transforms.end()) {
        node.returns = declared->templateArgs.front();
      } else {
        error = "no resolved return type for " + definition->fullPath;
        return {};
      }
    }
    if (node.kind != "namespace") {
      node.hashes = hashDefinition(*definition, node.returns);
    }
    for (const Transform &transform : definition->transforms) {
      if (transform.name == "effects" && transform.templateArgs.empty()) {
        node.declaresEffects = true;
        node.declaredEffects.insert(transform.arguments.begin(), transform.arguments.end());
      }
    }
    if (const auto inferred = program.inferredEffects.find(definition->fullPath);
        inferred != program.inferredEffects.end()) {
      node.inferredEffects.insert(inferred->second.begin(), inferred->second.end());
    }
    node.declaredPure = semantics::isDeclaredPure(*definition);
    node.declaredTest = semantics::isDeclaredTest(*definition);
    node.contracts = contractsOf(*definition);
    if (const auto purity = program.purity.find(definition->fullPath);
        purity != program.purity.end()) {
      foldPurity(node, purity->second.level, purity->second.cause);
    }
    CallCollector(node.callees).add(*definition);
    if (node.kind != "function" && node.kind != "method") {
      node.callees.erase(path);
    }
    const auto existing = nodes.find(path);
    if (existing == nodes.end()) {
      nodes.emplace(path, std::move(node));
    } else {
      foldInto(existing->second, node);
    }
  }
  return nodes;
}

// The return type of a definition as written (`return<T>` or the single type transform `[T]`), `auto` when it has none.
std::string writtenReturnType(const Definition &definition) {
  std::vector<Transform> transforms = definition.transforms;
  std::string error;
  if (!semantics::applySingleTypeToReturn(transforms, true, definition.fullPath, error)) {
    return "auto";
  }
  for (const Transform &transform : transforms) {
    if (transform.name == "return" && !transform.templateArgs.empty()) {
      return transform.templateArgs.front();
    }
  }
  return "auto";
}

// Lists the generic definitions as parsed (validation replaces a generic by its instances, so one that nothing
// instantiates is not in `program`), and the methods of a generic struct. An entry gets the template parameters and
// the signature as written; an instantiated generic keeps what its instances add (effects, callees, the instance
// count) but not their concrete types.
void addGenericDefinitions(std::map<std::string, OutlineNode> &nodes,
                           const std::vector<Definition> &parsedDefinitions,
                           const SourceLocationMapper &mapper,
                           const ProgramOutlineOptions &options) {
  std::unordered_map<std::string, const Definition *> byPath;
  for (const Definition &definition : parsedDefinitions) {
    byPath.emplace(definition.fullPath, &definition);
  }
  for (const Definition &definition : parsedDefinitions) {
    const auto parent =
        definition.isNested ? byPath.find(parentDefinitionPath(definition.fullPath)) : byPath.end();
    const bool inGenericStruct = parent != byPath.end() && isGenericDefinition(*parent->second);
    if ((!isGenericDefinition(definition) && !inGenericStruct) ||
        hasTransform(definition.transforms, "namespace") || isGeneratedFunctionBox(definition) ||
        definition.fullPath.find(LambdaPathMarker) != std::string::npos ||
        (options.omitEntry && definition.fullPath == options.entryPath)) {
      continue;
    }
    const std::optional<SourceUnitLocation> location =
        locate(mapper, definition.sourceLine, definition.sourceColumn);
    if (!location.has_value() || location->unitKind == SourceUnitKind::Generated ||
        location->unitKind == SourceUnitKind::Unknown) {
      continue;
    }
    const auto [it, inserted] = nodes.try_emplace(definition.fullPath);
    OutlineNode &node = it->second;
    if (inserted) {
      node.path = definition.fullPath;
      node.kind = hasTransform(definition.transforms, "struct") ? "struct"
                  : hasTransform(definition.transforms, "sum")  ? "sum"
                  : inGenericStruct                             ? "method"
                                                                : "function";
      node.visibility = visibilityOf(definition);
      node.isStdlib = location->unitKind == SourceUnitKind::Stdlib;
      node.source = outlineSourceOf(definition, *location, mapper, options);
      node.summary = semantics::definitionSummaryText(definition.transforms);
      for (const Transform &transform : definition.transforms) {
        if (transform.name == "effects" && transform.templateArgs.empty()) {
          node.declaresEffects = true;
          node.declaredEffects.insert(transform.arguments.begin(), transform.arguments.end());
        }
      }
    }
    node.templateParameters = definition.templateArgs;
    if (node.kind == "function" || node.kind == "method") {
      node.hasSignature = true;
      node.parameters.clear();
      for (const Expr &parameter : definition.parameters) {
        node.parameters.push_back(declarationParameterText(parameter));
      }
      node.returns = writtenReturnType(definition);
    }
    node.contracts = contractsOf(definition);
    // A template, and every instance reported under it, has the hashes of the template as written.
    node.hashes = hashDefinition(definition, node.hasSignature ? node.returns : std::string());
  }
}

// Keeps the program's own definitions and the stdlib definitions they reach through calls (all of them with
// `includeStdlib`), and drops the calls to what is left out.
void dropUnreachedStdlib(std::map<std::string, OutlineNode> &nodes, bool includeStdlib) {
  std::set<std::string> kept;
  std::vector<std::string> pending;
  for (const auto &[path, node] : nodes) {
    if (!node.isStdlib || includeStdlib) {
      kept.insert(path);
      pending.push_back(path);
    }
  }
  while (!pending.empty()) {
    const std::string path = std::move(pending.back());
    pending.pop_back();
    for (const std::string &callee : nodes.at(path).callees) {
      if (nodes.count(callee) != 0 && kept.insert(callee).second) {
        pending.push_back(callee);
      }
    }
  }
  for (auto it = nodes.begin(); it != nodes.end();) {
    it = kept.count(it->first) == 0 ? nodes.erase(it) : std::next(it);
  }
  for (auto &[path, node] : nodes) {
    for (auto callee = node.callees.begin(); callee != node.callees.end();) {
      callee = nodes.count(*callee) == 0 ? node.callees.erase(callee) : std::next(callee);
    }
  }
}

void addCallers(std::map<std::string, OutlineNode> &nodes) {
  for (const auto &[path, node] : nodes) {
    for (const std::string &callee : node.callees) {
      nodes.at(callee).callers.insert(path);
    }
  }
}

// Adds an entry for every namespace path that has definitions beneath it and no entry of its own, and links each
// entry to its parent.
void addNamespaces(std::map<std::string, OutlineNode> &nodes) {
  std::set<std::string> missing;
  for (const auto &[path, node] : nodes) {
    for (std::string parent = parentDefinitionPath(path); !parent.empty();
         parent = parentDefinitionPath(parent)) {
      if (nodes.count(parent) == 0) {
        missing.insert(parent);
      }
    }
  }
  for (const std::string &path : missing) {
    OutlineNode node;
    node.path = path;
    node.kind = "namespace";
    nodes.emplace(path, std::move(node));
  }
  for (const auto &[path, node] : nodes) {
    const std::string parent = parentDefinitionPath(path);
    if (!parent.empty() && nodes.count(parent) != 0) {
      nodes.at(parent).children.insert(path);
    }
  }
}

// A namespace answers for what is inside it: the union of the effects beneath it and the number of entries beneath it.
void aggregateNamespaces(std::map<std::string, OutlineNode> &nodes) {
  // Longest paths first, so a child is complete before its parent reads it.
  std::vector<std::string> byDepth;
  for (const auto &entry : nodes) {
    byDepth.push_back(entry.first);
  }
  std::sort(byDepth.begin(), byDepth.end(), [](const std::string &left, const std::string &right) {
    return left.size() != right.size() ? left.size() > right.size() : left < right;
  });
  for (const std::string &path : byDepth) {
    OutlineNode &node = nodes.at(path);
    for (const std::string &child : node.children) {
      const OutlineNode &childNode = nodes.at(child);
      node.descendants += 1 + childNode.descendants;
      node.raisable += childNode.raisable;
      node.lowLevel += childNode.lowLevel;
      if (childNode.coverage.has_value()) {
        if (!node.coverage.has_value()) {
          node.coverage.emplace();
        }
        addOutlineCoverage(*node.coverage, *childNode.coverage);
      }
      if (node.kind != "function" && node.kind != "method") {
        foldOutlineTrust(node.trust, node.trustCause, childNode.trust, childNode.trustCause);
      }
      if (node.kind == "namespace") {
        node.inferredEffects.insert(childNode.inferredEffects.begin(),
                                    childNode.inferredEffects.end());
        foldPurity(node, childNode.purity, childNode.purityCause);
      }
      if (node.kind != "function" && node.kind != "method") {
        const bool childEligible = (childNode.kind == "function" || childNode.kind == "method")
                                       ? !childNode.declaredTest
                                       : childNode.hasProofStatus;
        if (childEligible) {
          foldOutlineProofStatus(node.hasProofStatus,
                                 node.proofStatus,
                                 node.proofBound,
                                 childNode.proofStatus,
                                 childNode.proofBound);
          foldOutlineVacuityStatus(node.vacuityStatus, childNode.vacuityStatus);
          node.trustDebt += childNode.trustDebt;
        }
      }
    }
  }
}

void applyProofFacts(std::map<std::string, OutlineNode> &nodes,
                     const std::vector<Definition> &definitions) {
  std::unordered_map<std::string, const Definition *> byPath;
  for (const Definition &definition : definitions) {
    byPath.emplace(definition.fullPath, &definition);
  }
  for (const Definition &definition : definitions) {
    const std::string path = outlinePathOf(definition.fullPath);
    const auto found = nodes.find(path);
    if (found == nodes.end()) {
      continue;
    }
    OutlineNode &node = found->second;
    if (node.kind != "function" && node.kind != "method") {
      continue;
    }
    if (!node.declaredTest) {
      if (const Transform *prove = effectiveProveTransform(definition, byPath); prove != nullptr) {
        node.hasProve = true;
        const int bound = parseBoundedArg(*prove);
        if (bound > 0 && (node.boundedN == 0 || bound < node.boundedN)) {
          node.boundedN = bound;
        }
      }
    }
    node.assumeCount += countAssumeCalls(definition);
  }
  for (auto &[path, node] : nodes) {
    if (node.kind != "function" && node.kind != "method") {
      continue;
    }
    if (node.hasProve) {
      if (node.boundedN > 0) {
        node.proofStatus = OutlineProofStatus::Bounded;
        node.proofBound = node.boundedN;
      } else {
        node.proofStatus = OutlineProofStatus::Proved;
      }
      if (!node.contracts.empty()) {
        node.vacuityStatus = OutlineVacuityStatus::Checked;
      }
    } else if (node.declaredTest && !node.parameters.empty()) {
      node.proofStatus = OutlineProofStatus::PropertyTested;
    } else {
      node.proofStatus = OutlineProofStatus::None;
    }
    node.hasProofStatus = !node.declaredTest;
  }
  // Transitive trust debt per callable node (cycle-safe BFS over callees).
  for (auto &[path, node] : nodes) {
    if (node.kind != "function" && node.kind != "method") {
      continue;
    }
    if (node.declaredTest) {
      node.trustDebt = 0;
      continue;
    }
    int debt = node.assumeCount + (node.boundedN > 0 ? 1 : 0);
    std::set<std::string> visited;
    std::vector<std::string> queue;
    visited.insert(path);
    queue.push_back(path);
    for (size_t head = 0; head < queue.size(); ++head) {
      const OutlineNode &cur = nodes.at(queue[head]);
      for (const std::string &calleePath : cur.callees) {
        const auto calleeIt = nodes.find(calleePath);
        if (calleeIt == nodes.end() || !visited.insert(calleePath).second) {
          continue;
        }
        const OutlineNode &callee = calleeIt->second;
        if ((callee.kind != "function" && callee.kind != "method") || callee.declaredTest) {
          continue;
        }
        debt += callee.assumeCount;
        if (callee.boundedN > 0) {
          ++debt;
        }
        if (callee.proofStatus == OutlineProofStatus::None ||
            callee.proofStatus == OutlineProofStatus::Failed) {
          ++debt;
        }
        queue.push_back(calleePath);
      }
    }
    node.trustDebt = debt;
  }
}

// The path of the definition each finding lies in ("" for one in no listed definition), after the counts of the
// definitions are set from the lint result.
std::vector<std::string> applyLevel(std::map<std::string, OutlineNode> &nodes,
                                    const ProgramOutlineLint &lint) {
  std::vector<std::string> paths;
  std::vector<LevelDefinitionSpan> spans;
  for (const auto &[path, node] : nodes) {
    if (node.source.has_value() && !node.isStdlib && node.source->endLine > 0) {
      paths.push_back(path);
      spans.push_back(LevelDefinitionSpan{node.source->absoluteFile,
                                          node.source->line,
                                          node.source->column,
                                          node.source->endLine,
                                          node.source->endColumn});
    }
  }
  const LevelTally tally = tallyLevel(spans, lint.findings, lint.files);
  for (size_t i = 0; i < paths.size(); ++i) {
    OutlineNode &node = nodes.at(paths[i]);
    node.raisable = tally.counts[i].raisable;
    node.lowLevel = tally.counts[i].lowLevel;
  }
  std::vector<std::string> owners;
  for (const int owner : tally.findingOwner) {
    owners.push_back(owner < 0 ? std::string() : paths[static_cast<size_t>(owner)]);
  }
  return owners;
}

// The entry of each definition the coverage document lists.
void applyCoverage(std::map<std::string, OutlineNode> &nodes, const OutlineCoverage &coverage) {
  for (auto &[path, node] : nodes) {
    const auto found = coverage.definitions.find(path);
    if (found != coverage.definitions.end() && node.kind != "namespace") {
      node.coverage = found->second;
    }
  }
}

// The trust of each function and method that is not a test; the function that sets it is itself.
void applyTrust(std::map<std::string, OutlineNode> &nodes) {
  for (auto &[path, node] : nodes) {
    if ((node.kind == "function" || node.kind == "method") && !node.declaredTest) {
      const bool tested = node.coverage.has_value() && !node.coverage->tests.empty();
      node.trust = static_cast<int>(outlineTrustOf(!node.contracts.empty(), tested));
      node.trustCause = path;
    }
  }
}

class JsonWriter {
public:
  explicit JsonWriter(std::string &out) : out_(out) {
  }

  void string(const std::string &text) {
    out_ += "\"" + jsonEscape(text) + "\"";
  }

  void stringArray(const std::set<std::string> &values) {
    out_ += "[";
    bool first = true;
    for (const std::string &value : values) {
      out_ += first ? "" : ", ";
      string(value);
      first = false;
    }
    out_ += "]";
  }

  void stringArray(const std::vector<std::string> &values) {
    out_ += "[";
    for (size_t i = 0; i < values.size(); ++i) {
      out_ += i == 0 ? "" : ", ";
      string(values[i]);
    }
    out_ += "]";
  }

  void raw(const std::string &text) {
    out_ += text;
  }

private:
  std::string &out_;
};

// The `coverage` member of a node: the instructions reached and their number (null when unknown) and the tests that reached
// them, or null when the document says nothing of the definition.
void writeCoverage(JsonWriter &json, const std::optional<OutlineCoverageEntry> &coverage) {
  json.raw(",\n      \"coverage\": ");
  if (!coverage.has_value()) {
    json.raw("null");
    return;
  }
  json.raw("{\"reached\": " + std::to_string(coverage->reached) + ", \"total\": " +
           (coverage->total.has_value() ? std::to_string(*coverage->total) : std::string("null")) +
           ", \"tests\": ");
  json.stringArray(coverage->tests);
  json.raw("}");
}

// The `trust` member of a node (`none`, `tested`, `contracted`, or null for what has no function beneath it) and, for a
// namespace or type, the function that sets its level (null for a function itself).
void writeTrust(JsonWriter &json, const OutlineNode &node) {
  json.raw(",\n      \"trust\": ");
  if (node.trust < 0) {
    json.raw("null");
  } else {
    json.string(outlineTrustName(static_cast<OutlineTrust>(node.trust)));
  }
  json.raw(",\n      \"trustCause\": ");
  if (node.trust < 0 || node.kind == "function" || node.kind == "method") {
    json.raw("null");
  } else {
    json.string(node.trustCause);
  }
}

void writeNode(JsonWriter &json, const OutlineNode &node, bool withLevel, bool withCoverage) {
  json.raw("    {\n      \"path\": ");
  json.string(node.path);
  json.raw(",\n      \"kind\": ");
  json.string(node.kind);
  json.raw(",\n      \"visibility\": ");
  if (node.kind == "namespace") {
    json.raw("null");
  } else {
    json.string(node.visibility);
  }
  json.raw(",\n      \"signature\": ");
  if (node.hasSignature) {
    json.raw("{\"parameters\": ");
    json.stringArray(node.parameters);
    json.raw(", \"returns\": ");
    json.string(node.returns);
    json.raw("}");
  } else {
    json.raw("null");
  }
  json.raw(",\n      \"summary\": ");
  json.string(node.summary);
  json.raw(",\n      \"source\": ");
  if (node.source.has_value()) {
    json.raw("{\"unit\": ");
    json.string(node.source->unit);
    json.raw(", \"file\": ");
    json.string(node.source->file);
    json.raw(", \"line\": " + std::to_string(node.source->line) +
             ", \"column\": " + std::to_string(node.source->column) +
             ", \"endLine\": " + std::to_string(node.source->endLine) +
             ", \"endColumn\": " + std::to_string(node.source->endColumn) + "}");
  } else {
    json.raw("null");
  }
  json.raw(",\n      \"effects\": {\"declared\": ");
  if (node.declaresEffects) {
    json.stringArray(node.declaredEffects);
  } else {
    json.raw("null");
  }
  json.raw(", \"inferred\": ");
  json.stringArray(node.inferredEffects);
  json.raw("},\n      \"callees\": ");
  json.stringArray(node.callees);
  json.raw(",\n      \"callers\": ");
  json.stringArray(node.callers);
  json.raw(",\n      \"children\": ");
  json.stringArray(node.children);
  json.raw(",\n      \"descendants\": " + std::to_string(node.descendants));
  json.raw(",\n      \"instances\": " + std::to_string(node.instances));
  json.raw(",\n      \"templateParameters\": ");
  json.stringArray(node.templateParameters);
  json.raw(",\n      \"hash\": ");
  if (node.hashes.has_value()) {
    json.raw("{\"scheme\": ");
    json.string(DefinitionHashScheme);
    json.raw(", \"signature\": ");
    json.string(node.hashes->signature);
    json.raw(", \"body\": ");
    json.string(node.hashes->body);
    json.raw(", \"whole\": ");
    json.string(node.hashes->whole);
    json.raw("}");
  } else {
    json.raw("null");
  }
  json.raw(",\n      \"purity\": ");
  json.string(semantics::purityLevelName(static_cast<semantics::PurityLevel>(node.purity)));
  json.raw(",\n      \"purityCause\": ");
  if (node.purity > 0) {
    json.string(node.purityCause);
  } else {
    json.raw("null");
  }
  json.raw(std::string(",\n      \"pure\": ") + (node.declaredPure ? "true" : "false"));
  json.raw(",\n      \"contracts\": [");
  for (size_t i = 0; i < node.contracts.size(); ++i) {
    json.raw(i == 0 ? "{\"kind\": " : ", {\"kind\": ");
    json.string(node.contracts[i].first);
    json.raw(", \"text\": ");
    json.string(node.contracts[i].second);
    json.raw("}");
  }
  json.raw("]");
  json.raw(",\n      \"proof_status\": ");
  json.string(outlineProofStatusText(node.proofStatus, node.proofBound));
  json.raw(",\n      \"vacuity_status\": ");
  json.string(outlineVacuityStatusName(node.vacuityStatus));
  json.raw(",\n      \"trust_debt\": " + std::to_string(node.trustDebt));
  if (node.declaredTest) {
    json.raw(",\n      \"test\": true");
  }
  if (withLevel) {
    json.raw(",\n      \"raisable\": " + std::to_string(node.raisable) +
             ",\n      \"lowLevel\": " + std::to_string(node.lowLevel));
  }
  if (withCoverage) {
    writeCoverage(json, node.coverage);
    writeTrust(json, node);
  }
  json.raw("\n    }");
}

// The `lint` object that closes an outline made with the raise lint: the rule and its findings, each with the
// definition it lies in and the replacement.
void writeLint(JsonWriter &json,
               const ProgramOutlineLint &lint,
               const std::vector<std::string> &owners,
               const ProgramOutlineOptions &options) {
  json.raw(",\n  \"lint\": {\"rule\": \"raise\", \"findings\": [");
  for (size_t i = 0; i < lint.findings.size(); ++i) {
    const RaiseFinding &finding = lint.findings[i];
    json.raw(i == 0 ? "\n    {\"code\": " : ",\n    {\"code\": ");
    json.string(finding.code);
    json.raw(", \"rule\": ");
    json.string(finding.rule);
    json.raw(", \"definition\": ");
    json.string(owners[i]);
    json.raw(", \"file\": ");
    json.string(displayFile(finding.file, SourceUnitKind::Primary, options.baseDirectory));
    json.raw(", \"line\": " + std::to_string(finding.line) + ", \"column\": " +
             std::to_string(finding.column) + ", \"endLine\": " + std::to_string(finding.endLine) +
             ", \"endColumn\": " + std::to_string(finding.endColumn) + ", \"original\": ");
    json.string(finding.original);
    json.raw(", \"replacement\": ");
    json.string(finding.replacement);
    json.raw("}");
  }
  json.raw(lint.findings.empty() ? "]}" : "\n  ]}");
}

std::map<std::string, OutlineNode>
collectProgramOutlineNodes(const Program &program,
                           const SemanticProgram &semanticProgram,
                           const ExpandedSource &source,
                           const ProgramOutlineOptions &options,
                           const std::vector<Definition> *parsedDefinitions,
                           std::vector<std::string> &findingOwners,
                           std::string &error) {
  error.clear();
  findingOwners.clear();
  const ProductFacts facts = collectProductFacts(semanticProgram);
  const SourceLocationMapper mapper(source);
  std::map<std::string, OutlineNode> nodes =
      collectDefinitionNodes(program, facts, mapper, options, error);
  if (!error.empty()) {
    return {};
  }
  if (parsedDefinitions != nullptr) {
    addGenericDefinitions(nodes, *parsedDefinitions, mapper, options);
  }
  dropUnreachedStdlib(nodes, options.includeStdlib);
  addCallers(nodes);
  addNamespaces(nodes);
  if (options.lint != nullptr) {
    findingOwners = applyLevel(nodes, *options.lint);
  }
  if (options.coverage != nullptr) {
    applyCoverage(nodes, *options.coverage);
    applyTrust(nodes);
  }
  applyProofFacts(nodes, parsedDefinitions != nullptr ? *parsedDefinitions : program.definitions);
  aggregateNamespaces(nodes);
  return nodes;
}

} // namespace

bool buildProgramOutline(const Program &program,
                         const SemanticProgram &semanticProgram,
                         const ExpandedSource &source,
                         const ProgramOutlineOptions &options,
                         std::string &json,
                         std::string &error,
                         const std::vector<Definition> *parsedDefinitions) {
  json.clear();
  std::vector<std::string> findingOwners;
  std::map<std::string, OutlineNode> nodes = collectProgramOutlineNodes(
      program, semanticProgram, source, options, parsedDefinitions, findingOwners, error);
  if (!error.empty()) {
    return false;
  }

  JsonWriter writer(json);
  writer.raw("{\n  \"outlineVersion\": " + std::to_string(ProgramOutlineVersion) +
             ",\n  \"entry\": ");
  writer.string(options.entryPath);
  writer.raw(",\n  \"definitions\": [\n");
  bool first = true;
  for (const auto &entry : nodes) {
    writer.raw(first ? "" : ",\n");
    writeNode(writer, entry.second, options.lint != nullptr, options.coverage != nullptr);
    first = false;
  }
  writer.raw(first ? "]" : "\n  ]");
  if (options.lint != nullptr) {
    writeLint(writer, *options.lint, findingOwners, options);
  }
  writer.raw("\n}\n");
  return true;
}

bool buildProgramOutlineData(const Program &program,
                             const SemanticProgram &semanticProgram,
                             const ExpandedSource &source,
                             const ProgramOutlineOptions &options,
                             ProgramOutlineData &outline,
                             std::string &error,
                             const std::vector<Definition> *parsedDefinitions) {
  outline = {};
  std::vector<std::string> findingOwners;
  std::map<std::string, OutlineNode> nodes = collectProgramOutlineNodes(
      program, semanticProgram, source, options, parsedDefinitions, findingOwners, error);
  if (!error.empty()) {
    return false;
  }

  outline.outlineVersion = ProgramOutlineVersion;
  outline.entryPath = options.entryPath;
  outline.definitions.reserve(nodes.size());
  for (const auto &[_, node] : nodes) {
    ProgramOutlineDefinition def;
    def.path = node.path;
    def.kind = node.kind;
    def.visibility = node.visibility;
    def.hasSignature = node.hasSignature;
    def.parameters = node.parameters;
    def.returns = node.returns;
    def.summary = node.summary;
    if (node.source.has_value()) {
      ProgramOutlineSource src;
      src.unit = node.source->unit;
      src.file = node.source->file;
      src.absoluteFile = node.source->absoluteFile;
      src.line = node.source->line;
      src.column = node.source->column;
      src.endLine = node.source->endLine;
      src.endColumn = node.source->endColumn;
      def.source = std::move(src);
    }
    def.declaresEffects = node.declaresEffects;
    def.declaredEffects.assign(node.declaredEffects.begin(), node.declaredEffects.end());
    def.inferredEffects.assign(node.inferredEffects.begin(), node.inferredEffects.end());
    def.callees.assign(node.callees.begin(), node.callees.end());
    def.callers.assign(node.callers.begin(), node.callers.end());
    def.children.assign(node.children.begin(), node.children.end());
    def.purity = semantics::purityLevelName(static_cast<semantics::PurityLevel>(node.purity));
    def.declaredPure = node.declaredPure;
    def.proofStatus = outlineProofStatusText(node.proofStatus, node.proofBound);
    def.vacuityStatus = outlineVacuityStatusName(node.vacuityStatus);
    def.trustDebt = node.trustDebt;
    outline.definitions.push_back(std::move(def));
  }
  return true;
}

std::string outlineDefinitionPath(const std::string &fullPath) {
  return outlinePathOf(fullPath);
}

} // namespace primec
