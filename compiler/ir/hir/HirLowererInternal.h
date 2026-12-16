#pragma once

#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/Hir.h"
#include "primec/support/CallNames.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::hir_detail {

struct BuiltinTypeCache {
  TypeId voidId = InvalidTypeId;
  TypeId neverId = InvalidTypeId;
  TypeId boolId = InvalidTypeId;
  TypeId i32Id = InvalidTypeId;
  TypeId i64Id = InvalidTypeId;
  TypeId u64Id = InvalidTypeId;
  TypeId u8Id = InvalidTypeId;
  TypeId f32Id = InvalidTypeId;
  TypeId f64Id = InvalidTypeId;
  TypeId stringId = InvalidTypeId;
};

struct HirLocalScope {
  std::vector<HirLocalDecl> *locals = nullptr;
  std::vector<std::unordered_map<std::string, LocalId>> frames;

  void begin(std::vector<HirLocalDecl> *targetLocals) {
    locals = targetLocals;
    frames.clear();
    pushFrame();
  }

  void pushFrame() {
    frames.emplace_back();
  }

  void popFrame() {
    if (frames.size() > 1) {
      frames.pop_back();
    }
  }

  LocalId declare(HirLocalDecl decl, std::string_view keyName) {
    if (locals == nullptr) {
      return InvalidLocalId;
    }
    const LocalId id = static_cast<LocalId>(locals->size() + 1);
    decl.localId = id;
    locals->push_back(std::move(decl));
    if (!keyName.empty() && !frames.empty()) {
      frames.back().insert_or_assign(std::string(keyName), id);
    }
    return id;
  }

  LocalId lookup(std::string_view name) const {
    for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
      const auto found = it->find(std::string(name));
      if (found != it->end()) {
        return found->second;
      }
    }
    return InvalidLocalId;
  }

  const HirLocalDecl *findDecl(LocalId id) const {
    if (locals == nullptr || id == InvalidLocalId || static_cast<size_t>(id) > locals->size()) {
      return nullptr;
    }
    return &(*locals)[static_cast<size_t>(id) - 1];
  }
};

struct SemanticFactLookup {
  std::unordered_map<uint64_t, const SemanticProgramBindingFact *> bindingByExprId;
  std::unordered_map<uint64_t, const SemanticProgramLocalAutoFact *> localAutoByExprId;
  std::unordered_map<uint64_t, const SemanticProgramQueryFact *> queryByExprId;
  std::unordered_map<uint64_t, const SemanticProgramTryFact *> tryByExprId;
  std::unordered_map<uint64_t, const SemanticProgramCollectionSpecialization *> collectionByExprId;
  std::unordered_map<uint64_t, const SemanticProgramArrayExtentFact *> arrayExtentByExprId;
  std::unordered_map<uint64_t, const SemanticProgramDirectCallTarget *> directCallByExprId;
  std::unordered_map<uint64_t, const SemanticProgramMethodCallTarget *> methodCallByExprId;
  std::unordered_map<uint64_t, const SemanticProgramBridgePathChoice *> bridgeChoiceByExprId;
  std::unordered_map<std::string, const SemanticProgramCallableSummary *> callableSummaryByPath;
  std::unordered_map<std::string, const SemanticProgramReturnFact *> returnFactByPath;
  std::unordered_map<std::string, const SemanticProgramOnErrorFact *> onErrorByPath;
  std::unordered_map<uint64_t, const SemanticProgramStructFieldMetadata *> structFieldByExprId;
  std::unordered_map<std::string, const SemanticProgramTypeMetadata *> typeMetadataByPath;
};

struct HirLowerContext {
  HirLowerContext(const Program &programIn,
                  const SemanticProgram &semanticProgramIn,
                  HirModule &moduleIn,
                  std::string &errorIn)
      : program(programIn), semanticProgram(semanticProgramIn), module(moduleIn), error(errorIn) {
  }

  const Program &program;
  const SemanticProgram &semanticProgram;
  HirModule &module;
  std::string &error;

  BuiltinTypeCache builtins;
  SemanticFactLookup facts;

  std::unordered_map<std::string, DefId> structDefIdByPath;
  std::unordered_map<std::string, DefId> functionDefIdByPath;
  std::unordered_map<std::string, DefId> executionDefIdByPath;
  std::unordered_map<std::string, const Definition *> astDefByPath;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structPaths;
  std::unordered_set<std::string> sumPaths;
  std::unordered_set<std::string> enumPaths;
  std::unordered_map<std::string, std::vector<std::string>> overloadCandidatesByBase;
  std::unordered_map<DefId, std::vector<TypeId>> functionParamTypeIdsByDefId;
  std::unordered_map<std::string, std::unordered_map<std::string, uint32_t>>
      structFieldIndexByPathAndName;
  std::unordered_map<std::string, std::unordered_map<std::string, uint32_t>>
      enumEntryIndexByPathAndName;
  std::unordered_map<std::string, std::unordered_map<std::string, uint32_t>>
      sumVariantIndexByPathAndName;

  std::string currentScopePath;
  std::string currentNamespacePrefix;
  DefId currentOwnerStructDefId = InvalidDefId;
  bool hasMathImport = false;
  HirLocalScope localScope;

  SymbolId intern(std::string_view text) {
    return module.symbols.intern(text);
  }

  HirResolvedCallTargets resolveCallTargets(uint64_t semanticNodeId);

  HirExprId addExpr(HirExpr expr) {
    expr.callTargets = resolveCallTargets(expr.semanticNodeId);
    module.exprs.push_back(std::move(expr));
    return static_cast<HirExprId>(module.exprs.size());
  }

  HirStmtId addStmt(HirStmt stmt) {
    stmt.callTargets = resolveCallTargets(stmt.semanticNodeId);
    module.stmts.push_back(std::move(stmt));
    return static_cast<HirStmtId>(module.stmts.size());
  }

  const HirExpr *getExpr(HirExprId id) const {
    return module.findExpr(id);
  }
};

// --- Helper declarations across compiler/ir/hir/ translation units ---

bool initializeBuiltinTypeCache(HirLowerContext &ctx);
std::string
resolveSemanticSymbol(const SemanticProgram &sp, const std::string &directText, SymbolId symbolId);
bool isStructLikeAstDefinition(const Definition &def, const SemanticProgram &semanticProgram);
bool hasTransformNamed(const std::vector<Transform> &transforms, std::string_view name);
uint32_t extractBindingAlignmentBytes(const std::vector<Transform> &transforms);
// Whether the binding spells a type (`[i32] x`) rather than deducing it (`[mut] x{...}`, `[auto] x{...}`).
bool bindingSpellsType(const Expr &bindingExpr);
void extractBindingModifiers(const Expr &bindingExpr, HirLocalDecl &declOut);

std::string resolveCanonicalTypeText(HirLowerContext &ctx,
                                     std::string_view rawTypeText,
                                     std::string_view namespacePrefix);
TypeId internResolvedTypeText(HirLowerContext &ctx,
                              std::string_view rawTypeText,
                              std::string_view namespacePrefix);
TypeId lookupSemanticResultTypeId(HirLowerContext &ctx,
                                  const std::string &typeText,
                                  TypeId spTypeId,
                                  std::string_view namespacePrefix);
bool extractExplicitBindingTypeText(const Expr &expr, std::string &typeTextOut);
bool extractExplicitReturnTypeText(const Definition &def, std::string &typeTextOut);
TypeId tryResolveExplicitOrFactBindingTypeId(HirLowerContext &ctx,
                                             const Expr &bindingExpr,
                                             std::string_view namespacePrefix);
TypeId resolveBindingTypeId(HirLowerContext &ctx,
                            const Expr &bindingExpr,
                            std::string_view namespacePrefix,
                            const std::vector<HirExprId> &initArgIds);
TypeId resolveDefinitionReturnTypeId(HirLowerContext &ctx, const Definition &def);
TypeId unwrapTypeForFieldOrDeref(HirLowerContext &ctx, TypeId typeId, bool derefPointer);
std::string extractStructPathFromTypeId(const HirLowerContext &ctx, TypeId typeId);
bool extractResultValueAndErrorTypes(const HirLowerContext &ctx,
                                     TypeId resultTypeId,
                                     TypeId &valueTypeOut,
                                     TypeId &errorTypeOut);
TypeId makeResultTypeId(HirLowerContext &ctx,
                        TypeId valueTypeId,
                        TypeId errorTypeId,
                        bool hasValue);

std::string resolveCallTargetPathFromFacts(const HirLowerContext &ctx,
                                           const Expr &expr,
                                           const std::vector<HirExprId> &argIds);
TypeId findExpectedExprTypeIdFromFacts(HirLowerContext &ctx, const Expr &expr);
std::optional<StdlibSurfaceId> findStdlibSurfaceForExpr(const HirLowerContext &ctx,
                                                        const Expr &expr);
bool lowerExplicitTemplateArgs(HirLowerContext &ctx,
                               const Expr &expr,
                               std::vector<TypeId> &typeArgsOut);
DefId matchFunctionCandidate(const HirLowerContext &ctx,
                             const Expr &expr,
                             const std::string &path,
                             const std::vector<TypeId> &explicitTypeArgs,
                             const std::vector<HirExprId> &argIds,
                             TypeId expectedReturnTypeId);

bool lowerLambdaExpr(HirLowerContext &ctx,
                     const Expr &expr,
                     const std::vector<TypeId> &expectedParamTypes,
                     HirExprId &exprIdOut);
void extractResultLambdaExpectedParamTypes(const HirLowerContext &ctx,
                                           const Expr &callExpr,
                                           const std::vector<HirExprId> &precedingArgIds,
                                           std::vector<TypeId> &paramTypesOut);
const HirStruct *tryResolveSumTargetForExpr(HirLowerContext &ctx, const Expr &expr);
bool lowerSumConstructExpr(HirLowerContext &ctx,
                           const Expr &expr,
                           const HirStruct &sumStruct,
                           HirExprId &exprIdOut);
bool tryLowerSumInitializerForBinding(HirLowerContext &ctx,
                                      TypeId targetTypeId,
                                      const Expr &initExpr,
                                      HirExprId &exprIdOut,
                                      bool &handledOut);

TypeId inferBuiltinCallTypeId(HirLowerContext &ctx,
                              const Expr &astExpr,
                              std::string_view resolvedName,
                              const std::vector<TypeId> &explicitTypeArgs,
                              const std::vector<HirExprId> &argIds);
HirBuiltinCategory classifyBuiltinCategory(const HirLowerContext &ctx,
                                           std::string_view resolvedName);

bool lowerExprToHir(HirLowerContext &ctx, const Expr &expr, HirExprId &exprIdOut);
bool lowerStmtToHir(HirLowerContext &ctx, const Expr &stmt, HirStmtId &stmtIdOut);
bool lowerBlockStmtsToHir(HirLowerContext &ctx,
                          const std::vector<Expr> &stmts,
                          std::vector<HirStmtId> &outStmtIds,
                          bool pushScope = true);
bool lowerBlockBodyStatementsAndValue(HirLowerContext &ctx,
                                      const std::vector<Expr> &items,
                                      std::vector<HirStmtId> &stmtsOut,
                                      HirExprId &valueExprOut,
                                      TypeId &valueTypeOut,
                                      bool pushScope = true);
bool lowerControlFlowBlockExpr(HirLowerContext &ctx,
                               const Expr &blockEnvelope,
                               bool expectValue,
                               HirExprId &blockExprIdOut);

} // namespace primec::hir_detail
