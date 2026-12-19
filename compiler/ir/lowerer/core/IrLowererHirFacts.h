#pragma once

#include <algorithm>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <type_traits>
#include <utility>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/IrLowererHirScope.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// Facts the semantic product published, read from the copies the HIR in scope holds (`HirModule::publishedFacts`). Every
// lookup answers null (or empty) when no HIR is in scope or the product published no such fact. The facts keep the
// product's spelling and string-table ids.
// How many `withoutHirProduct` scopes are open on this thread (see below).
inline int &hirProductSuppressionDepth() {
  thread_local int depth = 0;
  return depth;
}

inline const HirPublishedFacts *currentHirPublishedFacts() {
  if (hirProductSuppressionDepth() > 0) {
    return nullptr;
  }
  const HirIndex *index = currentHirIndex();
  return index == nullptr ? nullptr : &index->module().publishedFacts;
}

// Runs `body` as the lowerer ran a helper it called without the semantic product: the published facts answer as if
// absent, whatever HIR is in scope. The call paths that never took the product (the native tail dispatch, the count
// classifiers of the setup, a few binding helpers) keep exactly that behavior through it.
// RAII form of withoutHirProduct: the published facts answer as absent while the object lives.
class HirProductSuppression {
public:
  HirProductSuppression() {
    ++hirProductSuppressionDepth();
  }
  ~HirProductSuppression() {
    --hirProductSuppressionDepth();
  }
  HirProductSuppression(const HirProductSuppression &) = delete;
  HirProductSuppression &operator=(const HirProductSuppression &) = delete;
};

// The published facts answer again while the object lives, inside a withoutHirProduct region: a callback a helper calls
// was built by code that has the product, and keeps it.
class HirProductRestore {
public:
  HirProductRestore() : saved_(hirProductSuppressionDepth()) {
    hirProductSuppressionDepth() = 0;
  }
  ~HirProductRestore() {
    hirProductSuppressionDepth() = saved_;
  }
  HirProductRestore(const HirProductRestore &) = delete;
  HirProductRestore &operator=(const HirProductRestore &) = delete;

private:
  int saved_;
};

// `fn` as a callback that runs with the product, whatever region calls it. An empty function stays empty.
template <typename R, typename... Args>
std::function<R(Args...)> restoringHirProduct(const std::function<R(Args...)> &fn) {
  if (!fn) {
    return fn;
  }
  return [fn](Args... args) -> R {
    const HirProductRestore restore;
    return fn(std::forward<Args>(args)...);
  };
}

// The same for a plain callable (a lambda; never empty).
template <typename Fn,
          typename = std::enable_if_t<!std::is_base_of_v<std::function<void()>, Fn> &&
                                      std::is_class_v<Fn>>>
auto restoringHirProduct(Fn fn) {
  return [fn](auto &&...args) -> decltype(auto) {
    const HirProductRestore restore;
    return fn(std::forward<decltype(args)>(args)...);
  };
}

template <typename Body> auto withoutHirProduct(Body &&body) -> decltype(body()) {
  const HirProductSuppression guard;
  return body();
}

template <typename Fact>
const Fact *findHirFactByKey(const std::unordered_map<uint64_t, Fact> &facts, uint64_t key) {
  if (key == 0) {
    return nullptr;
  }
  const auto it = facts.find(key);
  return it == facts.end() ? nullptr : &it->second;
}

inline const SemanticProgramQueryFact *findHirQueryFact(const HirExprView &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr
                          : findHirFactByKey(facts->queryFactsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramTryFact *findHirTryFact(const HirExprView &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr : findHirFactByKey(facts->tryFactsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramCollectionSpecialization *
findHirCollectionSpecialization(const HirExprView &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->collectionSpecializationsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramArrayExtentFact *findHirArrayExtentFact(const HirExprView &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr
                          : findHirFactByKey(facts->arrayExtentFactsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramOnErrorFact *findHirOnErrorFact(const HirDefinitionView &definition) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->onErrorFactsByDefinitionId, definition.semanticNodeId);
}

inline const SemanticProgramOnErrorFact *findHirOnErrorFactById(uint64_t definitionSemanticNodeId) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->onErrorFactsByDefinitionId, definitionSemanticNodeId);
}

inline const SemanticProgramReturnFact *findHirReturnFact(const HirDefinitionView &definition) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->returnFactsByDefinitionId, definition.semanticNodeId);
}

inline const SemanticProgramReturnFact *findHirReturnFactByPath(std::string_view definitionPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || definitionPath.empty()) {
    return nullptr;
  }
  const auto it = facts->returnFactsByPath.find(std::string(definitionPath));
  return it == facts->returnFactsByPath.end() ? nullptr : &it->second;
}

inline const SemanticProgramCallableSummary *findHirCallableSummary(const std::string &fullPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || fullPath.empty()) {
    return nullptr;
  }
  const auto it = facts->callableSummariesByPath.find(fullPath);
  return it == facts->callableSummariesByPath.end() ? nullptr : &it->second;
}

// The callable summaries in the product's module order.
inline std::vector<const SemanticProgramCallableSummary *> hirCallableSummaryView() {
  std::vector<const SemanticProgramCallableSummary *> view;
  if (const HirPublishedFacts *facts = currentHirPublishedFacts(); facts != nullptr) {
    view.reserve(facts->callableSummaryView.size());
    for (const SemanticProgramCallableSummary &summary : facts->callableSummaryView) {
      view.push_back(&summary);
    }
  }
  return view;
}

inline const SemanticProgramTypeMetadata *findHirTypeMetadata(std::string_view fullPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || fullPath.empty()) {
    return nullptr;
  }
  const auto it = facts->typeMetadataIndexByPath.find(std::string(fullPath));
  return it == facts->typeMetadataIndexByPath.end() ? nullptr : &facts->typeMetadata[it->second];
}

// The struct, pod, handle and gpu_lane type metadata in publication order.
inline std::vector<const SemanticProgramTypeMetadata *> hirStructTypeMetadataView() {
  std::vector<const SemanticProgramTypeMetadata *> view;
  if (const HirPublishedFacts *facts = currentHirPublishedFacts(); facts != nullptr) {
    view.reserve(facts->structTypeMetadataIndices.size());
    for (const std::size_t index : facts->structTypeMetadataIndices) {
      view.push_back(&facts->typeMetadata[index]);
    }
  }
  return view;
}

// Whether a HIR is in scope for this lowering (null for a lowering of a hand-built program, which then has no published facts).
inline bool hasHirPublishedFacts() {
  return currentHirPublishedFacts() != nullptr;
}

// The text of a call-target string id of the product (empty for an unknown id or no HIR in scope).
inline std::string_view hirString(SymbolId id) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || id == InvalidSymbolId || id > facts->strings.size()) {
    return {};
  }
  return facts->strings[id - 1];
}

// The published spelling of a type text: the string the id names, else `text`, trimmed.
std::string resolveHirTypeText(const std::string &text, SymbolId textId);

inline const CanonicalType *hirResolveType(TypeId id) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr : facts->typeTable.resolve(id);
}

inline const SemanticProgramDefinition *findHirDefinition(std::string_view fullPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || fullPath.empty()) {
    return nullptr;
  }
  const auto it = facts->definitionIndexByPath.find(std::string(fullPath));
  return it == facts->definitionIndexByPath.end() ? nullptr : &facts->definitions[it->second];
}

inline const std::vector<SemanticProgramDefinition> &hirDefinitions() {
  static const std::vector<SemanticProgramDefinition> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->definitions;
}

inline const SemanticProgramSumTypeMetadata *findHirSumTypeMetadata(std::string_view fullPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || fullPath.empty()) {
    return nullptr;
  }
  const auto it = facts->sumTypeMetadataIndexByPath.find(std::string(fullPath));
  return it == facts->sumTypeMetadataIndexByPath.end() ? nullptr
                                                       : &facts->sumTypeMetadata[it->second];
}

inline const SemanticProgramSumVariantMetadata *
findHirSumVariantMetadata(std::string_view sumPath, std::string_view variantName) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || sumPath.empty() || variantName.empty()) {
    return nullptr;
  }
  const auto it = facts->sumVariantMetadataIndexByKey.find(std::string(sumPath) + "\n" +
                                                           std::string(variantName));
  return it == facts->sumVariantMetadataIndexByKey.end() ? nullptr
                                                         : &facts->sumVariantMetadata[it->second];
}

inline const std::vector<SemanticProgramSumTypeMetadata> &hirSumTypeMetadata() {
  static const std::vector<SemanticProgramSumTypeMetadata> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->sumTypeMetadata;
}

inline const std::vector<SemanticProgramSumVariantMetadata> &hirSumVariantMetadata() {
  static const std::vector<SemanticProgramSumVariantMetadata> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->sumVariantMetadata;
}

inline const std::vector<SemanticProgramCollectionSpecialization> &hirCollectionSpecializations() {
  static const std::vector<SemanticProgramCollectionSpecialization> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->collectionSpecializationList;
}

inline const std::vector<SemanticProgramTryFact> &hirTryFacts() {
  static const std::vector<SemanticProgramTryFact> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->tryFactList;
}

inline const std::vector<SemanticProgramQueryFact> &hirQueryFacts() {
  static const std::vector<SemanticProgramQueryFact> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->queryFactList;
}

inline const std::unordered_map<uint64_t, std::vector<std::size_t>> &
hirQueryFactIndicesBySourcePosition() {
  static const std::unordered_map<uint64_t, std::vector<std::size_t>> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->queryFactIndicesBySourcePosition;
}

inline const std::vector<SemanticProgramBindingFact> &hirBindingFacts() {
  static const std::vector<SemanticProgramBindingFact> empty;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? empty : facts->bindingFactList;
}

inline const SemanticProgramBindingFact *findHirBindingFact(const HirExprView &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || expr.semanticNodeId == 0) {
    return nullptr;
  }
  const auto it = facts->bindingFactIndexByExpr.find(expr.semanticNodeId);
  return it == facts->bindingFactIndexByExpr.end() || it->second >= facts->bindingFactList.size()
             ? nullptr
             : &facts->bindingFactList[it->second];
}

inline const SemanticProgramLocalAutoFact *findHirLocalAutoFact(const HirExprView &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr
                          : findHirFactByKey(facts->localAutoFactsByExpr, expr.semanticNodeId);
}

// The struct field metadata of `structPath` ordered by field index.
inline std::vector<const SemanticProgramStructFieldMetadata *>
hirStructFieldMetadataView(std::string_view structPath) {
  std::vector<const SemanticProgramStructFieldMetadata *> view;
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || structPath.empty()) {
    return view;
  }
  for (const auto &entry : facts->structFieldMetadata) {
    if (entry.structPath == structPath) {
      view.push_back(&entry);
    }
  }
  std::stable_sort(view.begin(),
                   view.end(),
                   [](const SemanticProgramStructFieldMetadata *left,
                      const SemanticProgramStructFieldMetadata *right) {
                     if (left->fieldIndex != right->fieldIndex) {
                       return left->fieldIndex < right->fieldIndex;
                     }
                     return left->fieldName < right->fieldName;
                   });
  return view;
}

// The imports of the program as written (`sourceImports`) and as resolved (`imports`).
inline std::vector<std::string> hirImportTexts(bool sourceImports) {
  std::vector<std::string> texts;
  const HirIndex *index = currentHirIndex();
  if (index == nullptr) {
    return texts;
  }
  const HirModule &module = index->module();
  for (const SymbolId id : sourceImports ? module.sourceImports : module.imports) {
    texts.emplace_back(module.resolveSymbol(id));
  }
  return texts;
}

// The target path of the import alias `aliasName`, empty when the product published none.
inline std::string findHirImportAliasTargetPath(std::string_view aliasName) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || aliasName.empty()) {
    return {};
  }
  const HirModule &module = index->module();
  const std::optional<SymbolId> aliasId = module.symbols.lookup(aliasName);
  if (!aliasId.has_value()) {
    return {};
  }
  const auto it = module.importAliasTargets.find(*aliasId);
  return it == module.importAliasTargets.end() ? std::string{}
                                               : std::string(module.resolveSymbol(it->second));
}

// The preflight facts of the HIR in scope: the first software numeric type and the first runtime reflection query path.
// Both return false with a diagnostic when the published fact is inconsistent, and leave `found` empty when there is none.
bool resolveHirPreflightSoftwareNumericType(std::string_view &found, std::string &error);
bool resolveHirPreflightRuntimeReflectionPath(std::string_view &found, std::string &error);
bool hirRuntimeReflectionUsesObjectTable();

// The call-target and surface facts of a call node, read from the HIR in scope.
std::string findHirDirectCallTarget(const HirExprView &expr);
std::string findHirMethodCallTarget(const HirExprView &expr);
std::string findHirBridgePathChoice(const HirExprView &expr);
std::optional<StdlibSurfaceId> findHirDirectCallStdlibSurfaceId(const HirExprView &expr);
std::optional<StdlibSurfaceId> findHirMethodCallStdlibSurfaceId(const HirExprView &expr);
std::optional<StdlibSurfaceId> findHirBridgePathChoiceStdlibSurfaceId(const HirExprView &expr);

// The entry path the HIR was built for (empty when none is recorded).
std::string hirModuleEntryPath();

enum class HirCallTargetKind {
  DirectCall,
  MethodCall,
  BridgePathChoice,
};

struct HirCallTarget {
  std::string resolvedPath;
  std::optional<StdlibSurfaceId> stdlibSurfaceId;
};

// Reads the published call target of `kind` for `expr`; false (and `targetOut` empty) when the HIR holds none.
bool lookupHirCallTarget(const HirExprView &expr, HirCallTargetKind kind, HirCallTarget &targetOut);

// True when the published return fact of `helperPath` keeps a key-value access helper on its builtin return.
bool hirKeyValueAccessHelperKeepsBuiltinReturn(std::string_view helperPath);

} // namespace primec::ir_lowerer
