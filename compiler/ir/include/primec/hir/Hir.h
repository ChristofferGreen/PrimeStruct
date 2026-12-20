#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include "primec/frontend/SemanticProduct.h"
#include "primec/frontend/SymbolInterner.h"
#include "primec/frontend/TypeTable.h"
#include "primec/support/StdlibSurfaceRegistry.h"

namespace primec {

using DefId = uint32_t;
inline constexpr DefId InvalidDefId = 0;

using LocalId = uint32_t;
inline constexpr LocalId InvalidLocalId = 0;

using HirExprId = uint32_t;
inline constexpr HirExprId InvalidHirExprId = 0;

using HirStmtId = uint32_t;
inline constexpr HirStmtId InvalidHirStmtId = 0;

struct HirSourceSpan {
  int32_t line = 0;
  int32_t column = 0;
};

enum class HirStructCategory : uint8_t {
  Struct,
  Pod,
  Handle,
  GpuLane,
  Enum,
  Sum,
};

enum class HirStructFieldCategory : uint8_t {
  Default,
  Pod,
  Handle,
  GpuLane,
};

struct HirStructField {
  SymbolId nameId = InvalidSymbolId;
  uint32_t fieldIndex = 0;
  TypeId typeId = InvalidTypeId;
  HirStructFieldCategory category = HirStructFieldCategory::Default;
  std::vector<HirExprId> defaultInitArgs;
  std::vector<SymbolId> defaultInitArgNames;
  std::vector<HirStmtId> defaultInitBodyStmts;
  bool hasDefaultBodyArguments = false;
  bool isMutable = false;
  bool isStatic = false;
  bool isPublic = false;
  bool isPrivate = false;
  bool isCtorOnly = false;
  uint32_t alignBytes = 0;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;
};

struct HirEnumEntry {
  SymbolId nameId = InvalidSymbolId;
  int64_t signedValue = 0;
  uint64_t unsignedValue = 0;
  uint8_t width = 32;
  bool isUnsigned = false;
  uint32_t index = 0;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;
};

struct HirSumVariant {
  SymbolId nameId = InvalidSymbolId;
  uint32_t variantIndex = 0;
  uint32_t tagValue = 0;
  bool hasPayload = false;
  TypeId payloadTypeId = InvalidTypeId;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;
};

// The type text the semantic product published for a binding node, in the product's own spelling (`String`, `i32`), as
// opposed to `HirModule::typeText`, which spells a TypeId canonically (`/std/text/String`). The facts of the two kinds are
// independent: a node may carry a binding fact, a local-auto fact or both. A present fact with an empty text has an
// invalid id.
struct HirPublishedBindingType {
  bool hasBindingFact = false;
  SymbolId bindingTypeTextId = InvalidSymbolId;
  // The binding fact's name and site kind (`local`, `parameter`, `parameter-reference`).
  SymbolId bindingNameId = InvalidSymbolId;
  SymbolId bindingSiteKindId = InvalidSymbolId;
  SymbolId bindingResolvedPathId = InvalidSymbolId;
  bool hasLocalAutoFact = false;
  SymbolId localAutoTypeTextId = InvalidSymbolId;
};

// Copies of the semantic-product facts the lowerer reads through the HIR, keyed the way the product publishes them (by the
// AST node's semanticNodeId, by the definition's semanticNodeId, or by definition path text). The copies keep the product's
// own spelling and string-table ids, which resolve against the program's string table until the lowerer stops taking one.
struct HirPublishedFacts {
  std::unordered_map<uint64_t, SemanticProgramQueryFact> queryFactsByExpr;
  // Every query fact in publication order, for the lookup by call name and source position.
  std::vector<SemanticProgramQueryFact> queryFactList;
  std::unordered_map<uint64_t, SemanticProgramTryFact> tryFactsByExpr;
  std::unordered_map<uint64_t, SemanticProgramCollectionSpecialization>
      collectionSpecializationsByExpr;
  std::unordered_map<uint64_t, SemanticProgramArrayExtentFact> arrayExtentFactsByExpr;
  std::unordered_map<uint64_t, SemanticProgramOnErrorFact> onErrorFactsByDefinitionId;
  std::unordered_map<uint64_t, SemanticProgramReturnFact> returnFactsByDefinitionId;
  std::unordered_map<std::string, SemanticProgramReturnFact> returnFactsByPath;
  // The callable summaries in the product's module order, and by full path text.
  std::vector<SemanticProgramCallableSummary> callableSummaryView;
  std::unordered_map<std::string, SemanticProgramCallableSummary> callableSummariesByPath;
  // Every type metadata entry of the product in publication order, the first index per full path, and the indices of the
  // struct-like entries (struct, pod, handle, gpu_lane).
  std::vector<SemanticProgramTypeMetadata> typeMetadata;
  std::unordered_map<std::string, std::size_t> typeMetadataIndexByPath;
  std::vector<std::size_t> structTypeMetadataIndices;

  // The product's call-target string table (id n is `strings[n - 1]`) and type table. The string and type ids inside the
  // fact copies of this struct index them, so the lowerer resolves them without the semantic product.
  std::vector<std::string> strings;
  TypeTable typeTable;
  // The product's definitions in publication order and the first index per full path.
  std::vector<SemanticProgramDefinition> definitions;
  std::unordered_map<std::string, std::size_t> definitionIndexByPath;
  // The sum type and sum variant metadata in publication order; the variants are keyed by `sumPath\nvariantName`.
  std::vector<SemanticProgramSumTypeMetadata> sumTypeMetadata;
  std::unordered_map<std::string, std::size_t> sumTypeMetadataIndexByPath;
  std::vector<SemanticProgramSumVariantMetadata> sumVariantMetadata;
  std::unordered_map<std::string, std::size_t> sumVariantMetadataIndexByKey;
  // The collection specializations, try facts and binding facts in publication order, the binding facts by node id,
  // the local-auto facts by node id and the struct field metadata.
  std::vector<SemanticProgramCollectionSpecialization> collectionSpecializationList;
  std::vector<SemanticProgramTryFact> tryFactList;
  std::vector<SemanticProgramBindingFact> bindingFactList;
  std::unordered_map<uint64_t, std::size_t> bindingFactIndexByExpr;
  std::unordered_map<uint64_t, SemanticProgramLocalAutoFact> localAutoFactsByExpr;
  std::vector<SemanticProgramStructFieldMetadata> structFieldMetadata;
  // Indices into `queryFactList` by `makeQueryFactSourcePositionKey(line, column)`; each bucket keeps publication order.
  std::unordered_map<uint64_t, std::vector<std::size_t>> queryFactIndicesBySourcePosition;
};

struct HirLocalDecl {
  LocalId localId = InvalidLocalId;
  SymbolId nameId = InvalidSymbolId;
  TypeId typeId = InvalidTypeId;
  SymbolId scopePathId = InvalidSymbolId;
  std::vector<HirExprId> defaultInitArgs;
  std::vector<SymbolId> defaultInitArgNames;
  std::vector<HirStmtId> defaultInitBodyStmts;
  bool hasDefaultBodyArguments = false;
  // The binding spells a type (`[i32] x`, `[Pointer<T>] p`), as opposed to deducing it (`[mut] x{...}`, `[auto] x{...}`).
  bool hasExplicitType = false;
  bool isParam = false;
  bool isImplicitThis = false;
  bool isMutable = false;
  bool isCopy = false;
  bool isMove = false;
  bool isRestrict = false;
  bool isPublic = false;
  bool isPrivate = false;
  bool isEntryArgString = false;
  bool isUnsafeReference = false;
  SymbolId referenceRootId = InvalidSymbolId;
  uint32_t alignBytes = 0;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;
};

struct HirStruct {
  DefId id = InvalidDefId;
  SymbolId nameId = InvalidSymbolId;
  SymbolId fullPathId = InvalidSymbolId;
  SymbolId namespacePrefixId = InvalidSymbolId;
  TypeId selfTypeId = InvalidTypeId;
  HirStructCategory category = HirStructCategory::Struct;
  bool isPublic = false;
  bool hasNoPadding = false;
  bool hasPlatformIndependentPadding = false;
  bool hasExplicitAlignment = false;
  uint32_t explicitAlignmentBytes = 0;
  TypeId sumActiveTagTypeId = InvalidTypeId;
  SymbolId sumPayloadStorageId = InvalidSymbolId;
  std::vector<HirStructField> fields;
  std::vector<HirLocalDecl> fieldInitLocals;
  std::vector<HirEnumEntry> enumEntries;
  std::vector<HirSumVariant> sumVariants;
  SymbolId templateOriginPathId = InvalidSymbolId;
  std::vector<TypeId> specializationTypeArgs;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;
};

struct HirOnErrorInfo {
  bool present = false;
  DefId handlerDefId = InvalidDefId;
  SymbolId handlerPathId = InvalidSymbolId;
  TypeId errorTypeId = InvalidTypeId;
  std::vector<SymbolId> boundArgSymbolIds;
};

struct HirFunction {
  DefId id = InvalidDefId;
  SymbolId nameId = InvalidSymbolId;
  SymbolId fullPathId = InvalidSymbolId;
  SymbolId namespacePrefixId = InvalidSymbolId;
  TypeId returnTypeId = InvalidTypeId;
  DefId ownerStructDefId = InvalidDefId;
  bool isPublic = false;
  bool isCompute = false;
  bool isUnsafe = false;
  bool isImported = false;
  SymbolId importedLibraryId = InvalidSymbolId;
  bool isGeneratedLambdaClosure = false;
  bool isGeneratedFunctionCall = false;
  bool isGeneratedFunctionForwarder = false;
  bool isGeneratedFunctionBox = false;
  bool hasReturnStatement = false;
  bool hasExplicitReturnTransform = false;
  // The `return` transform spells a builtin `map<K, V>` (not a stdlib record that a stdlib body returns): the lowerer
  // gives a call to such a function the lifecycle of a map value.
  bool returnsBuiltinMap = false;
  bool hasResolvedEffects = false;
  bool hasResultType = false;
  bool resultTypeHasValue = false;
  TypeId resultValueTypeId = InvalidTypeId;
  TypeId resultErrorTypeId = InvalidTypeId;
  HirOnErrorInfo onError;
  std::vector<SymbolId> activeEffectIds;
  std::vector<SymbolId> activeCapabilityIds;
  std::vector<LocalId> paramLocalIds;
  std::vector<HirLocalDecl> locals;
  std::vector<HirStmtId> bodyStmts;
  HirExprId returnExpr = InvalidHirExprId;
  SymbolId templateOriginPathId = InvalidSymbolId;
  std::vector<TypeId> specializationTypeArgs;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;

  const HirLocalDecl *findLocal(LocalId id) const noexcept {
    if (id == InvalidLocalId || static_cast<size_t>(id) > locals.size()) {
      return nullptr;
    }
    return &locals[static_cast<size_t>(id) - 1];
  }
};

struct HirExecution {
  DefId id = InvalidDefId;
  SymbolId nameId = InvalidSymbolId;
  SymbolId fullPathId = InvalidSymbolId;
  SymbolId namespacePrefixId = InvalidSymbolId;
  DefId targetDefId = InvalidDefId;
  SymbolId targetPathId = InvalidSymbolId;
  std::vector<HirExprId> arguments;
  std::vector<SymbolId> argumentNames;
  std::vector<HirLocalDecl> locals;
  std::vector<HirStmtId> bodyStmts;
  bool hasBodyArguments = false;
  bool hasResolvedEffects = false;
  std::vector<TypeId> specializationTypeArgs;
  std::vector<SymbolId> activeEffectIds;
  std::vector<SymbolId> activeCapabilityIds;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;

  const HirLocalDecl *findLocal(LocalId id) const noexcept {
    if (id == InvalidLocalId || static_cast<size_t>(id) > locals.size()) {
      return nullptr;
    }
    return &locals[static_cast<size_t>(id) - 1];
  }
};

enum class HirBuiltinCategory : uint8_t {
  Arithmetic,
  Comparison,
  Logical,
  Conversion,
  Memory,
  Collection,
  ControlSupport,
  FileIo,
  Result,
  Concurrency,
  Math,
  Gpu,
  Reflection,
  Intrinsic,
};

struct HirIntLiteralExpr {
  uint64_t value = 0;
  uint8_t width = 32;
  bool isUnsigned = false;
  bool hasImplicitSuffix = false;
};

struct HirBoolLiteralExpr {
  bool value = false;
};

struct HirFloatLiteralExpr {
  SymbolId textId = InvalidSymbolId;
  uint8_t width = 32;
};

struct HirStringLiteralExpr {
  SymbolId textId = InvalidSymbolId;
};

struct HirLocalRefExpr {
  LocalId localId = InvalidLocalId;
  SymbolId nameId = InvalidSymbolId;
};

struct HirDefRefExpr {
  DefId defId = InvalidDefId;
  SymbolId pathId = InvalidSymbolId;
};

struct HirTypeRefExpr {
  TypeId referencedTypeId = InvalidTypeId;
  DefId structDefId = InvalidDefId;
  SymbolId pathId = InvalidSymbolId;
};

struct HirFieldAccessExpr {
  HirExprId receiver = InvalidHirExprId;
  DefId ownerStructDefId = InvalidDefId;
  uint32_t fieldIndex = 0;
  SymbolId fieldNameId = InvalidSymbolId;
  bool isStatic = false;
};

struct HirConstructExpr {
  DefId structDefId = InvalidDefId;
  SymbolId structPathId = InvalidSymbolId;
  std::optional<uint32_t> sumVariantIndex = std::nullopt;
  std::vector<HirExprId> args;
  std::vector<SymbolId> argNames;
  std::vector<HirStmtId> bodyStmts;
  bool hasBodyArguments = false;
};

struct HirLambdaExpr {
  std::vector<LocalId> paramLocalIds;
  std::vector<SymbolId> captureNames;
  std::vector<HirStmtId> initCaptureStmts;
  std::vector<HirStmtId> bodyStmts;
  HirExprId valueExpr = InvalidHirExprId;
  TypeId resultTypeId = InvalidTypeId;
  bool hasBodyArguments = false;
};

// Call targets the semantic product published for one AST node, keyed by the
// node's semanticNodeId and copied onto every HIR expression and statement
// that carries that id. The three lookups are independent: a node can have a
// direct target, a method target and a bridge path choice. A path id is
// InvalidSymbolId when the product published no (non-empty) path; a surface id
// is set whenever the product published one. For a call to a template
// specialization the path is the template origin path, not the specialized
// function's own path.
struct HirResolvedCallTargets {
  SymbolId directPathId = InvalidSymbolId;
  std::optional<StdlibSurfaceId> directSurfaceId = std::nullopt;
  SymbolId methodPathId = InvalidSymbolId;
  std::optional<StdlibSurfaceId> methodSurfaceId = std::nullopt;
  SymbolId bridgeChoicePathId = InvalidSymbolId;
  std::optional<StdlibSurfaceId> bridgeChoiceSurfaceId = std::nullopt;
  // The receiver type text the product published with the method target.
  SymbolId methodReceiverTypeTextId = InvalidSymbolId;

  bool empty() const noexcept {
    return directPathId == InvalidSymbolId && !directSurfaceId.has_value() &&
           methodPathId == InvalidSymbolId && !methodSurfaceId.has_value() &&
           bridgeChoicePathId == InvalidSymbolId && !bridgeChoiceSurfaceId.has_value() &&
           methodReceiverTypeTextId == InvalidSymbolId;
  }
};

struct HirCallExpr {
  DefId calleeDefId = InvalidDefId;
  SymbolId calleePathId = InvalidSymbolId;
  std::vector<TypeId> explicitTypeArgs;
  std::vector<HirExprId> args;
  std::vector<SymbolId> argNames;
  std::vector<HirStmtId> bodyStmts;
  bool hasBodyArguments = false;
  bool isMethodCall = false;
  bool isSpread = false;
  std::optional<StdlibSurfaceId> stdlibSurfaceId = std::nullopt;
};

struct HirBuiltinCallExpr {
  HirBuiltinCategory category = HirBuiltinCategory::Intrinsic;
  SymbolId builtinNameId = InvalidSymbolId;
  std::vector<TypeId> explicitTypeArgs;
  std::vector<HirExprId> args;
  std::vector<SymbolId> argNames;
  std::vector<HirStmtId> bodyStmts;
  bool hasBodyArguments = false;
  bool isMethodCall = false;
  bool isSpread = false;
  std::optional<StdlibSurfaceId> stdlibSurfaceId = std::nullopt;
};

struct HirBlockExpr {
  std::vector<HirStmtId> stmts;
  HirExprId valueExpr = InvalidHirExprId;
};

struct HirIfExpr {
  HirExprId condition = InvalidHirExprId;
  HirExprId thenExpr = InvalidHirExprId;
  HirExprId elseExpr = InvalidHirExprId;
};

struct HirMatchCase {
  HirExprId pattern = InvalidHirExprId;
  HirExprId body = InvalidHirExprId;
  bool isElse = false;
};

struct HirMatchExpr {
  HirExprId scrutinee = InvalidHirExprId;
  std::vector<HirMatchCase> cases;
};

struct HirPickArm {
  uint32_t variantIndex = 0;
  SymbolId variantNameId = InvalidSymbolId;
  LocalId payloadLocalId = InvalidLocalId;
  HirExprId body = InvalidHirExprId;
};

struct HirPickExpr {
  HirExprId scrutinee = InvalidHirExprId;
  DefId sumDefId = InvalidDefId;
  std::vector<HirPickArm> arms;
};

struct HirExpr {
  using Payload = std::variant<HirIntLiteralExpr,
                               HirBoolLiteralExpr,
                               HirFloatLiteralExpr,
                               HirStringLiteralExpr,
                               HirLocalRefExpr,
                               HirDefRefExpr,
                               HirTypeRefExpr,
                               HirFieldAccessExpr,
                               HirConstructExpr,
                               HirCallExpr,
                               HirBuiltinCallExpr,
                               HirBlockExpr,
                               HirIfExpr,
                               HirMatchExpr,
                               HirPickExpr,
                               HirLambdaExpr>;

  TypeId typeId = InvalidTypeId;
  HirSourceSpan span;
  uint64_t semanticNodeId = 0;
  HirResolvedCallTargets callTargets;
  Payload payload = HirIntLiteralExpr{};
};

struct HirBindingStmt {
  LocalId localId = InvalidLocalId;
  std::vector<HirExprId> initArgs;
  std::vector<SymbolId> initArgNames;
  std::vector<HirStmtId> initBodyStmts;
  bool hasInitBodyArguments = false;
};

struct HirExprStmt {
  HirExprId expr = InvalidHirExprId;
};

struct HirReturnStmt {
  HirExprId value = InvalidHirExprId;
};

struct HirBlockStmt {
  std::vector<HirStmtId> stmts;
};

struct HirIfStmt {
  HirExprId condition = InvalidHirExprId;
  std::vector<HirStmtId> thenStmts;
  std::vector<HirStmtId> elseStmts;
};

enum class HirLoopKind : uint8_t {
  Loop,
  While,
  For,
  Repeat,
};

struct HirLoopStmt {
  HirLoopKind kind = HirLoopKind::Loop;
  HirStmtId initStmt = InvalidHirStmtId;
  HirStmtId conditionBindingStmt = InvalidHirStmtId;
  HirExprId conditionOrCount = InvalidHirExprId;
  HirStmtId stepStmt = InvalidHirStmtId;
  std::vector<HirStmtId> bodyStmts;
};

struct HirMatchStmt {
  HirExprId scrutinee = InvalidHirExprId;
  std::vector<HirMatchCase> cases;
};

struct HirPickStmt {
  HirExprId scrutinee = InvalidHirExprId;
  DefId sumDefId = InvalidDefId;
  std::vector<HirPickArm> arms;
};

struct HirStmt {
  using Payload = std::variant<HirBindingStmt,
                               HirExprStmt,
                               HirReturnStmt,
                               HirBlockStmt,
                               HirIfStmt,
                               HirLoopStmt,
                               HirMatchStmt,
                               HirPickStmt>;

  HirSourceSpan span;
  uint64_t semanticNodeId = 0;
  HirResolvedCallTargets callTargets;
  Payload payload = HirBlockStmt{};
};

enum class HirDefKind : uint8_t {
  Struct,
  Function,
  Execution,
};

struct HirDefRef {
  HirDefKind kind = HirDefKind::Function;
  uint32_t index = 0;
};

// What the lowerer reads from an AST `Expr`, `Definition` or `Execution` that the typed HIR nodes do not keep: the
// spelling of a name, the transforms written on a node (`effects(...)`, `mut`, `align_bytes(...)`), the template
// arguments as text, argument labels and which children are arguments and which are body arguments. They are keyed by
// the AST node's `semanticNodeId` (an `Expr`/`HirExpr`/`HirStmt` pair share it), and children are named by the
// `semanticNodeId` of the child, so a reader walks the tree through `HirModule::astNode`. A node without an id
// (`semanticNodeId == 0`: a node the lowerer itself builds) has no entry. Built by `publishAstNodeFacts`.
enum class HirAstNodeKind : uint8_t {
  Literal,
  BoolLiteral,
  FloatLiteral,
  StringLiteral,
  Name,
  Call,
};

struct HirAstTransform {
  SymbolId nameId = InvalidSymbolId;
  std::vector<SymbolId> templateArgIds;
  std::vector<SymbolId> argumentIds;
  bool operator==(const HirAstTransform &) const = default;
};

struct HirAstNode {
  HirAstNodeKind kind = HirAstNodeKind::Call;
  SymbolId nameId = InvalidSymbolId;
  SymbolId namespacePrefixId = InvalidSymbolId;
  // The text of a string or float literal; the value of an integer or bool literal is in `literalValue`.
  // The path a call resolved to (`Expr::resolvedCallPath()`), empty for anything else.
  SymbolId resolvedCallPathId = InvalidSymbolId;
  SymbolId literalTextId = InvalidSymbolId;
  // The name the call was written with before a rewrite changed `nameId` (`Expr::sourceName()`), invalid when none.
  SymbolId sourceNameId = InvalidSymbolId;
  uint64_t literalValue = 0;
  int32_t intWidth = 32;
  int32_t floatWidth = 32;
  bool isUnsigned = false;
  bool isBinding = false;
  bool isBraceConstructor = false;
  bool isMethodCall = false;
  // The call was written in dot-call syntax (`Expr::sourceIsMethodCall`), whatever a rewrite made of it.
  bool sourceIsMethodCall = false;
  bool isFieldAccess = false;
  bool isLambda = false;
  bool isSpread = false;
  bool hasBodyArguments = false;
  int32_t sourceLine = 0;
  int32_t sourceColumn = 0;
  std::vector<HirAstTransform> transforms;
  std::vector<SymbolId> templateArgIds;
  // One entry per argument: the label (`InvalidSymbolId` for none).
  std::vector<SymbolId> argNameIds;
  std::vector<uint64_t> argNodeIds;
  std::vector<uint64_t> bodyArgumentNodeIds;
  bool operator==(const HirAstNode &) const = default;
};

// A definition or an execution as written: the same facts, and what the whole-program analyses of the lowerer read of
// its body, found while the facts were published.
// A sum variant of a definition as written (`SumVariant`), the texts as symbols.
struct HirAstSumVariant {
  SymbolId nameId = InvalidSymbolId;
  bool hasPayload = true;
  SymbolId payloadTypeId = InvalidSymbolId;
  std::vector<SymbolId> payloadTemplateArgIds;
  SymbolId payloadTypeTextId = InvalidSymbolId;
  uint64_t variantIndex = 0;
  int32_t sourceLine = 0;
  int32_t sourceColumn = 0;
  uint64_t semanticNodeId = 0;
  bool operator==(const HirAstSumVariant &) const = default;
};

// A `require` or `ensure` clause of a definition as written (`ContractClause`).
struct HirAstContractClause {
  bool postcondition = false;
  SymbolId textId = InvalidSymbolId;
  SymbolId checkPathId = InvalidSymbolId;
  std::vector<SymbolId> argumentNameIds;
  int32_t sourceLine = 0;
  int32_t sourceColumn = 0;
  bool operator==(const HirAstContractClause &) const = default;
};

// A parameter pack bound to its template arguments (`TemplatePackBinding`).
struct HirAstPackBinding {
  SymbolId parameterNameId = InvalidSymbolId;
  std::vector<SymbolId> argumentIds;
  bool operator==(const HirAstPackBinding &) const = default;
};

struct HirAstCallable {
  bool isExecution = false;
  bool isNested = false;
  // The node id of the definition or execution (0 for one that carries none).
  uint64_t semanticNodeId = 0;
  SymbolId nameId = InvalidSymbolId;
  SymbolId fullPathId = InvalidSymbolId;
  SymbolId namespacePrefixId = InvalidSymbolId;
  // A template instance: the template it instantiates and its resolved template arguments (empty otherwise).
  SymbolId instanceOfTemplateId = InvalidSymbolId;
  std::vector<SymbolId> instanceTemplateArgIds;
  std::vector<HirAstTransform> transforms;
  std::vector<SymbolId> templateArgIds;
  // A definition: its parameters and body statements. An execution: its arguments (`parameterNodeIds`) and body
  // arguments (`statementNodeIds`).
  std::vector<uint64_t> parameterNodeIds;
  std::vector<uint64_t> statementNodeIds;
  std::vector<SymbolId> argNameIds;
  uint64_t returnNodeId = 0;
  bool hasBodyArguments = false;
  // The resolved call paths of the calls in the body statements, in source order, and of those in the return
  // expression (a `return(...)` statement is also copied into the return expression, so the two overlap).
  std::vector<SymbolId> statementCallPathIds;
  std::vector<SymbolId> returnCallPathIds;
  // A `try(...)` appears in the body.
  bool usesTry = false;
  // The arguments of every `effects(...)` transform written on the parameters, statements and return expression of the
  // body (and on the arguments of an execution), in the order a walk of them meets them: a node's own transforms, then
  // its arguments, then its body arguments.
  std::vector<std::vector<SymbolId>> effectsTransformArguments;
  int32_t sourceLine = 0;
  int32_t sourceColumn = 0;
  // The rest of what a definition says about itself (an execution leaves these empty).
  SymbolId instanceRequestedById = InvalidSymbolId;
  std::vector<HirAstContractClause> contractClauses;
  std::vector<bool> templateArgIsPack;
  std::vector<HirAstPackBinding> templatePackBindings;
  std::vector<HirAstSumVariant> sumVariants;
  std::vector<SymbolId> functionStatedEffectIds;
  bool hasReturnStatement = false;
  bool isGeneratedLambdaClosure = false;
  bool lambdaDeclaresEffects = false;
  bool isGeneratedFunctionCall = false;
  bool isGeneratedFunctionForwarder = false;
  bool isGeneratedFunctionBox = false;
  int32_t sourceEndLine = 0;
  int32_t sourceEndColumn = 0;
  bool operator==(const HirAstCallable &) const = default;
};

// One strongly connected group of definitions in the order their return types resolve (a callee before its callers):
// `semantics::buildReturnDependencyOrder` of the program, published with the AST facts.
struct HirReturnDependencyComponent {
  bool hasCycle = false;
  std::vector<SymbolId> definitionPathIds;
  bool operator==(const HirReturnDependencyComponent &) const = default;
};

struct HirModule {
  SymbolInterner symbols;
  TypeTable types;

  SymbolId entryPathId = InvalidSymbolId;
  DefId entryDefId = InvalidDefId;

  bool hasSoftwareNumericType = false;
  SymbolId firstSoftwareNumericTypeId = InvalidSymbolId;
  bool hasRuntimeReflectionPath = false;
  SymbolId firstRuntimeReflectionPathId = InvalidSymbolId;
  bool runtimeReflectionUsesObjectTable = false;

  std::vector<SymbolId> sourceImports;
  std::vector<SymbolId> imports;
  std::vector<SymbolId> operatorRewriteDemand;
  std::unordered_map<SymbolId, SymbolId> importAliasTargets;

  std::vector<HirStruct> structs;
  std::vector<HirFunction> functions;
  std::vector<HirExecution> executions;

  std::vector<HirStmt> stmts;
  std::vector<HirExpr> exprs;

  // Call targets of AST nodes that have published targets but no HIR expression or statement of their own (the
  // `then`, `else`, `value` and `do` envelopes of a branch, a loop or a block and similar wrappers the lowering
  // folds into their parent). Keyed by the AST node's semanticNodeId.
  std::unordered_map<uint64_t, HirResolvedCallTargets> unplacedCallTargets;

  // The product spelling of the binding and local-auto type texts, keyed by the AST node's semanticNodeId, and the
  // binding facts again keyed by `name:line:column` for a node that carries no id (first fact wins).
  std::unordered_map<uint64_t, HirPublishedBindingType> publishedBindingTypes;
  std::unordered_map<std::string, SymbolId> publishedBindingTypesByPosition;

  HirPublishedFacts publishedFacts;

  // What the AST says about each node, by `semanticNodeId` (see `HirAstNode`).
  std::unordered_map<uint64_t, HirAstNode> astNodes;
  // Every definition and then every execution of the program, in program order, and the index of the ones that carry a
  // node id.
  std::vector<HirAstCallable> astCallables;
  // The order the return types of the definitions resolve in (see `HirReturnDependencyComponent`).
  std::vector<HirReturnDependencyComponent> returnDependencyOrder;
  std::unordered_map<uint64_t, size_t> astCallableIndexByNodeId;
  // Node ids that two different AST nodes carried when the facts were published (a copy that is the same node is not
  // one). The verifier rejects a module that has any: an id must name one node.
  std::vector<uint64_t> astNodeIdConflicts;

  const HirAstNode *astNode(uint64_t semanticNodeId) const noexcept {
    const auto it = astNodes.find(semanticNodeId);
    return it == astNodes.end() ? nullptr : &it->second;
  }
  const HirAstCallable *astCallable(uint64_t semanticNodeId) const noexcept {
    const auto it = astCallableIndexByNodeId.find(semanticNodeId);
    return it == astCallableIndexByNodeId.end() ? nullptr : &astCallables[it->second];
  }

  std::vector<HirDefRef> defTable;
  std::unordered_map<SymbolId, DefId> defByPath;

  const HirExpr *findExpr(HirExprId id) const noexcept {
    if (id == InvalidHirExprId || static_cast<size_t>(id) > exprs.size()) {
      return nullptr;
    }
    return &exprs[static_cast<size_t>(id) - 1];
  }

  const HirStmt *findStmt(HirStmtId id) const noexcept {
    if (id == InvalidHirStmtId || static_cast<size_t>(id) > stmts.size()) {
      return nullptr;
    }
    return &stmts[static_cast<size_t>(id) - 1];
  }

  const HirDefRef *findDefRef(DefId id) const noexcept {
    if (id == InvalidDefId || static_cast<size_t>(id) > defTable.size()) {
      return nullptr;
    }
    return &defTable[static_cast<size_t>(id) - 1];
  }

  const HirStruct *findStruct(DefId id) const noexcept {
    const HirDefRef *ref = findDefRef(id);
    if (ref == nullptr || ref->kind != HirDefKind::Struct ||
        static_cast<size_t>(ref->index) >= structs.size()) {
      return nullptr;
    }
    return &structs[ref->index];
  }

  const HirFunction *findFunction(DefId id) const noexcept {
    const HirDefRef *ref = findDefRef(id);
    if (ref == nullptr || ref->kind != HirDefKind::Function ||
        static_cast<size_t>(ref->index) >= functions.size()) {
      return nullptr;
    }
    return &functions[ref->index];
  }

  const HirExecution *findExecution(DefId id) const noexcept {
    const HirDefRef *ref = findDefRef(id);
    if (ref == nullptr || ref->kind != HirDefKind::Execution ||
        static_cast<size_t>(ref->index) >= executions.size()) {
      return nullptr;
    }
    return &executions[ref->index];
  }

  DefId lookupDef(std::string_view fullPath) const noexcept {
    const auto sym = symbols.lookup(fullPath);
    if (!sym.has_value()) {
      return InvalidDefId;
    }
    const auto it = defByPath.find(*sym);
    return it == defByPath.end() ? InvalidDefId : it->second;
  }

  std::string_view resolveSymbol(SymbolId id) const noexcept {
    return symbols.resolve(id);
  }
  const std::string &symbolText(SymbolId id) const {
    return symbols.text(id);
  }

  const CanonicalType *resolveType(TypeId id) const noexcept {
    return types.resolve(id);
  }

  std::string_view typeText(TypeId id) const noexcept {
    return types.canonicalText(id);
  }
};

} // namespace primec
