#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/ast/AstFieldModifiers.h"
#include "primec/semantics/StructLikeDefinition.h"
#include "primec/support/CallNames.h"
#include "primec/support/TypeText.h"

namespace primec::semantics {

enum class ReturnKind {
  Unknown,
  Int,
  Int64,
  UInt64,
  UInt8,
  Int8,
  Int16,
  UInt16,
  UInt32,
  Float32,
  Float64,
  Integer,
  Decimal,
  Complex,
  Bool,
  String,
  Void,
  Array
};

// The signed integer kinds (`i32`, `i64`), the unsigned ones (`u64`, `u8`) and both: one place that lists them, so a new
// integer width is added here and not at every check.
// ReturnKind of an integer literal from its signedness and width.
inline ReturnKind integerLiteralReturnKind(bool isUnsigned, int intWidth) {
  if (isUnsigned) {
    switch (intWidth) {
    case 8:
      return ReturnKind::UInt8;
    case 16:
      return ReturnKind::UInt16;
    case 32:
      return ReturnKind::UInt32;
    default:
      return ReturnKind::UInt64;
    }
  }
  switch (intWidth) {
  case 8:
    return ReturnKind::Int8;
  case 16:
    return ReturnKind::Int16;
  case 64:
    return ReturnKind::Int64;
  default:
    return ReturnKind::Int;
  }
}

// i8, i16, u16 and u32: the widths that combine only with their own kind.
inline bool isNarrowIntegerReturnKind(ReturnKind kind) {
  return kind == ReturnKind::Int8 || kind == ReturnKind::Int16 || kind == ReturnKind::UInt16 ||
         kind == ReturnKind::UInt32;
}

inline bool isSignedIntegerReturnKind(ReturnKind kind) {
  return kind == ReturnKind::Int || kind == ReturnKind::Int64 || kind == ReturnKind::Int8 ||
         kind == ReturnKind::Int16;
}
inline bool isUnsignedIntegerReturnKind(ReturnKind kind) {
  return kind == ReturnKind::UInt64 || kind == ReturnKind::UInt8 || kind == ReturnKind::UInt16 ||
         kind == ReturnKind::UInt32;
}
inline bool isFixedWidthIntegerReturnKind(ReturnKind kind) {
  return isSignedIntegerReturnKind(kind) || isUnsignedIntegerReturnKind(kind);
}

struct BindingInfo {
  std::string typeName;
  std::string typeTemplateArg;
  // TODO-5249: optional second template argument on Reference<T, Capability>/
  // Pointer<T, Capability> (e.g. "Read"/"Write"/"ReadWrite"). Empty when the
  // binding used the plain single-argument form. Kept as a separate field
  // (rather than folded into typeTemplateArg) so the ~127 existing consumers
  // of typeTemplateArg see no behavior change.
  std::string typeCapabilityArg;
  bool isMutable = false;
  // Parameter modes (docs/spec/value-lifecycle.md, Parameter Passing): `copy` gives the callee its own
  // copy, `move` hands it ownership; neither set means the parameter borrows its argument.
  bool isCopy = false;
  bool isMove = false;
  // A non-`mut` collection binding initialized from an existing place (a binding, field or
  // element): a read-only view sharing that place's storage, borrowed from `referenceRoot` until
  // its last use. It owns nothing, so pushing it copies it.
  bool isContainerView = false;
  // A `Reference` to an element of an array or vector (`location(values[i])`): a change that may move or free
  // the elements of `referenceRoot` (a `push`, `pop`, `clear`, ...) waits until its last use.
  bool isElementReference = false;
  // A struct field marked `ctor_only`: construction supplies it, the struct does not store it.
  bool isConstructionOnly = false;
  bool isEntryArgString = false;
  bool isUnsafeReference = false;
  std::string referenceRoot;
  // TODO-5312: set only when the type (canonical `map<K, V>`) was inferred
  // from a key/value constructor call result. Declared `map<K, V>` bindings
  // leave it false, so method-target resolution can still tell an inferred
  // constructor result (treated as the experimental key/value backing) from
  // a declared legacy-alias receiver without relying on a type spelling.
  bool isInferredKeyValueConstructorResult = false;
};

struct ParameterInfo {
  std::string name;
  BindingInfo binding;
  const Expr *defaultExpr = nullptr;
};

enum class PrintTarget { Out, Err };

struct PrintBuiltin {
  PrintTarget target = PrintTarget::Out;
  bool newline = false;
  std::string name;
};

enum class PathSpaceTarget { Notify, Insert, Take, Bind, Unbind, Schedule };

struct PathSpaceBuiltin {
  PathSpaceTarget target = PathSpaceTarget::Notify;
  std::string name;
  std::string requiredEffect;
  size_t argumentCount = 0;
};

bool validateAlignTransform(const Transform &transform, const std::string &context, std::string &error);
std::string resolveTypePath(const std::string &name, const std::string &namespacePrefix);
std::string resolveStructTypePath(const std::string &name,
                                  const std::string &namespacePrefix,
                                  const std::unordered_set<std::string> &structTypes);

bool isBindingQualifierName(const std::string &name);
bool isBindingAuxTransformName(const std::string &name);
bool hasExplicitBindingTypeTransform(const Expr &expr);
bool isCompileTimeTypeBinding(const Expr &expr);
bool isPrimitiveBindingTypeName(const std::string &name);
bool isSoftwareNumericTypeName(const std::string &name);
std::optional<std::string> findSoftwareNumericType(const std::string &typeName);
std::string normalizeBindingTypeName(const std::string &name);
std::string unwrapReferencePointerTypeText(const std::string &typeText);
bool isBuiltinComparableKeyTypeName(const std::string &name);
bool validateBuiltinComparableKeyType(const std::string &typeName,
                                      const std::vector<std::string> *templateArgs,
                                      std::string &error);
bool validateBuiltinComparableKeyType(const BindingInfo &binding,
                                      const std::vector<std::string> *templateArgs,
                                      std::string &error);
bool isKeyValueCollectionTypeName(const std::string &name);
// TODO-4694: generically-named wrapper unioning today's key-value
// type-name classification helpers (isKeyValueCollectionTypeName plus the
// literal-arg map-and-entry backing-type-name cases of
// isExperimentalCollectionBackingTypeName). Behavior-preserving; existing
// call sites are unchanged and continue to use the original helpers
// directly until a later migration step.
bool isKeyValueSurfaceTypeName(const std::string &name);
bool returnsKeyValueCollectionType(const std::string &typeText);
bool extractKeyValueCollectionTypesFromTypeText(const std::string &typeText,
                                                std::string &keyTypeOut,
                                                std::string &valueTypeOut);
bool extractKeyValueCollectionTypes(const BindingInfo &binding, std::string &keyTypeOut, std::string &valueTypeOut);
// Answers K/V for a binding flagged as an inferred key/value constructor
// result (canonical `map<K, V>` plus isInferredKeyValueConstructorResult).
bool extractInferredKeyValueConstructorResultTypes(const BindingInfo &binding,
                                                   std::string &keyTypeOut,
                                                   std::string &valueTypeOut);
bool getArgsPackElementType(const BindingInfo &binding, std::string &elementTypeOut);
bool isArgsPackBinding(const BindingInfo &binding);
bool resolveArgsPackElementTypeForExpr(const Expr &expr,
                                       const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       std::string &elementTypeOut);
bool findTrailingArgsPackParameter(const std::vector<ParameterInfo> &params,
                                   size_t &indexOut,
                                   std::string *elementTypeOut = nullptr);
std::string joinTemplateArgs(const std::vector<std::string> &args);
// The one template type text parsers (compiler/support/include/primec/support/TypeText.h), under their old names for the
// semantics call sites.
using primec::splitTemplateTypeName;
using primec::splitTopLevelTemplateArgs;
using primec::trimLeadingSlash;
bool isBuiltinTemplateTypeName(const std::string &name);
bool restrictMatchesBinding(const std::string &restrictType,
                            const std::string &typeName,
                            const std::string &typeTemplateArg,
                            bool typeHasTemplate,
                            const std::string &namespacePrefix);
ReturnKind returnKindForTypeName(const std::string &name);
// `sumNames` (optional) lists the `[sum]` types: a name inside a collection return type that is one of them is not
// reported as unknown.
ReturnKind getReturnKind(const Definition &def,
                         const std::unordered_set<std::string> &structNames,
                         const std::unordered_map<std::string, std::string> &importAliases,
                         std::string &error,
                         const std::unordered_set<std::string> *sumNames = nullptr);
bool definitionHasNeverReturn(const Definition &def);

bool getBuiltinOperatorName(const Expr &expr, std::string &out);
bool getBuiltinComparisonName(const Expr &expr, std::string &out);
bool getBuiltinMutationName(const Expr &expr, std::string &out);
bool isRootBuiltinName(const std::string &name);
bool isExplicitRemovedCollectionMethodAlias(const std::string &receiverPath, std::string rawMethodName);
bool isExplicitRemovedCollectionCallAlias(std::string rawPath);
std::string removedRootMapMethodDiagnostic(const Expr &expr);
bool isLifecycleHelperName(const std::string &fullPath);
bool getBuiltinClampName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinMinMaxName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinAbsSignName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinSaturateName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinMathName(const Expr &expr, std::string &out, bool allowBare);
bool isBuiltinMathConstant(const std::string &name, bool allowBare);
bool isMathBuiltinName(const std::string &name);
bool getBuiltinGpuName(const Expr &expr, std::string &out);
bool getBuiltinMemoryName(const Expr &expr, std::string &out);
bool getBuiltinPointerName(const Expr &expr, std::string &out);
bool getBuiltinConvertName(const Expr &expr, std::string &out);
bool getBuiltinCollectionName(const Expr &expr, std::string &out);
bool getBuiltinArrayAccessName(const Expr &expr, std::string &out);
bool getNamespacedCollectionHelperName(const Expr &expr, std::string &collectionOut, std::string &helperOut);
std::string samePathSoaHelperTargetPath(std::string_view helperName);
std::string publicSoaHelperTargetPath(std::string_view helperName);
std::string compatibilitySoaHelperTargetPath(std::string_view helperName);
bool splitSoaSurfaceHelperPath(std::string_view path,
                               std::string *helperNameOut = nullptr,
                               bool *usesPublicSurfaceOut = nullptr);
bool isSoaReadRefHelperName(std::string_view helperName);
bool isExplicitPublicSoaSurfaceHelperName(std::string_view helperName);
bool isSupportedCompatibilitySoaHelperName(std::string_view helperName);
bool isPublicSoaSurfaceNamespace(std::string_view namespacePath);
bool isCompatibilitySoaSurfaceNamespace(std::string_view namespacePath);
bool isSoaConversionSurfaceSpelling(std::string_view normalizedPrefix, std::string_view normalizedName);
bool isSoaCountOrAccessSurfaceSpelling(std::string_view normalizedPrefix, std::string_view normalizedName);
bool usesExplicitPublicSoaHelperPath(std::string_view normalizedPrefix, std::string_view normalizedName);
std::string internalSoaCollectionTypeName();
std::string internalSoaCollectionTypePath(bool leadingSlash = false);
std::string experimentalSoaStorageTypeName();
std::string experimentalSoaStorageTypePath(bool leadingSlash = false);
bool isInternalSoaCollectionTypeName(std::string_view normalizedTypeName);
bool isInternalSoaCollectionTypePath(std::string_view normalizedTypePath);
bool isInternalOrExperimentalSoaStorageTypePath(std::string_view normalizedTypePath);
std::string soaFieldViewHelperPath(std::string_view fieldName);
bool splitSoaFieldViewHelperPath(std::string_view path, std::string *fieldNameOut = nullptr);
bool isSoaFieldViewTypePath(std::string_view typeText);
std::string canonicalizeLegacySoaToAosHelperPath(std::string_view path);
std::string canonicalizeLegacySoaRefHelperPath(std::string_view path);
std::string canonicalizeLegacySoaGetHelperPath(std::string_view path);
bool isLegacyOrCanonicalSoaHelperPath(std::string_view path, std::string_view helperName);
bool isCanonicalStdlibSoaHelperPath(std::string_view path, std::string_view helperName);
bool isCanonicalSoaRefLikeHelperPath(std::string_view path);
bool isExperimentalSoaCountLikeHelperPath(std::string_view path);
bool isExperimentalSoaBorrowedHelperPath(std::string_view path);
bool isExperimentalSoaGetLikeHelperPath(std::string_view path);
bool isExperimentalSoaGrowthHelperPath(std::string_view path);
bool isExperimentalSoaFieldViewHelperPath(std::string_view path);
bool isExperimentalSoaFieldViewReadHelperPath(std::string_view path);
bool isExperimentalSoaFieldViewRefHelperPath(std::string_view path);
bool isExperimentalSoaColumnSlotHelperPath(std::string_view path);
bool isExperimentalSoaColumnFieldSchemaHelperPath(std::string_view path);
bool isExperimentalSoaMethodRefLikeHelperPath(std::string_view path);
bool isExperimentalSoaRefLikeHelperPath(std::string_view path);
bool isExperimentalSoaVectorHelperFamilyPath(std::string_view path);
bool isExperimentalSoaVectorTypePath(std::string_view path);
bool isExperimentalSoaVectorSpecializedTypePath(std::string_view path);
bool isExperimentalSoaVectorConversionFamilyPath(std::string_view path);
std::string soaUnavailableMethodDiagnostic(std::string_view resolvedPath);
bool isSoaVectorStructElementType(const std::string &typeArg,
                                  const std::string &namespacePrefix,
                                  const std::unordered_set<std::string> &structTypes,
                                  const std::unordered_map<std::string, std::string> &importAliases);
bool isAssignCall(const Expr &expr);
const BindingInfo *findParamBinding(const std::vector<ParameterInfo> &params,
                                    const std::string &name);
const BindingInfo *findBinding(const std::vector<ParameterInfo> &params,
                               const std::unordered_map<std::string, BindingInfo> &locals,
                               const std::string &name);
// True when `expr` names a binding of the /std/ffi `RawPointer<T>` struct: an address that safe code never reads through.
bool isRawPointerOperand(const Expr &expr,
                         const std::vector<ParameterInfo> &params,
                         const std::unordered_map<std::string, BindingInfo> &locals);
bool isPointerExpr(const Expr &expr,
                   const std::vector<ParameterInfo> &params,
                   const std::unordered_map<std::string, BindingInfo> &locals);
bool isPointerLikeExpr(const Expr &expr,
                       const std::vector<ParameterInfo> &params,
                       const std::unordered_map<std::string, BindingInfo> &locals);
bool isSimpleCallName(const Expr &expr, const char *nameToMatch);
bool isIfCall(const Expr &expr);
bool isMatchCall(const Expr &expr);
bool isPickCall(const Expr &expr);
bool isReturnCall(const Expr &expr);
bool isLoopCall(const Expr &expr);
bool isWhileCall(const Expr &expr);
bool isForCall(const Expr &expr);
bool isRepeatCall(const Expr &expr);
bool isBlockCall(const Expr &expr);

bool lowerMatchToIf(const Expr &expr, Expr &out, std::string &error);

bool getPrintBuiltin(const Expr &expr, PrintBuiltin &out);
bool getPathSpaceBuiltin(const Expr &expr, PathSpaceBuiltin &out);

bool parseBindingInfo(const Expr &expr,
                      const std::string &namespacePrefix,
                      const std::unordered_set<std::string> &structTypes,
                      const std::unordered_map<std::string, std::string> &importAliases,
                      BindingInfo &info,
                      std::optional<std::string> &restrictTypeOut,
                      std::string &error,
                      const std::unordered_set<std::string> *additionalNominalTypes = nullptr,
                      const std::unordered_map<std::string, std::string> *compileTimeTypeLocals = nullptr,
                      // TODO-5249: the Reference<T, Capability>/Pointer<T, Capability>
                      // second template argument is only verified correct for function
                      // parameter bindings today - the IR lowerer and emitter have many
                      // other Reference/Pointer consumers (locals, struct fields, return
                      // types, method receivers) that were not audited for a 2-argument
                      // form and can silently miscompile it. Default false (reject) so
                      // every existing call site fails closed; only the confirmed
                      // parameter-binding call sites opt in.
                      bool allowCapabilityArg = false);
bool isEffectName(const std::string &text);
bool validateEffectsTransform(const Transform &transform,
                              const std::string &context,
                              std::string &error,
                              bool allowCompileTimePhase = false);
bool validateCapabilitiesTransform(const Transform &transform, const std::string &context, std::string &error);
bool parsePositiveIntArg(const std::string &text, int &value);

bool isStructTransformName(const std::string &name);
bool isReflectionTransformName(const std::string &name);
bool isSupportedReflectionGeneratorName(const std::string &name);
bool isReflectionMetadataQueryName(const std::string &name);
bool isReflectionMetadataQueryPath(const std::string &path);
bool isRuntimeReflectionPath(const std::string &path);
bool validateNamedArguments(const std::vector<Expr> &args,
                            const std::vector<std::optional<std::string>> &argNames,
                            const std::string &context,
                            std::string &error);
bool hasNamedArguments(const std::vector<std::optional<std::string>> &argNames);
bool isDefaultExprAllowed(const Expr &expr);
bool isDefaultExprAllowed(const Expr &expr, const std::function<bool(const Expr &)> &resolvesToDefinition);
std::string inferPrimitiveBindingTypeFromInitializer(const Expr &expr);
bool tryInferBindingTypeFromInitializer(const Expr &initializer,
                                        const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        BindingInfo &bindingOut,
                                        bool allowMathBare);
bool buildOrderedArguments(const std::vector<ParameterInfo> &params,
                           const std::vector<Expr> &args,
                           const std::vector<std::optional<std::string>> &argNames,
                           std::vector<const Expr *> &ordered,
                           std::string &error);
bool buildOrderedArguments(const std::vector<ParameterInfo> &params,
                           const std::vector<Expr> &args,
                           const std::vector<std::optional<std::string>> &argNames,
                           std::vector<const Expr *> &ordered,
                           std::vector<const Expr *> &packedArgs,
                           size_t &packedParamIndex,
                           std::string &error);
bool isParam(const std::vector<ParameterInfo> &params, const std::string &name);
std::string typeNameForReturnKind(ReturnKind kind);
std::string expectedBindingTypeText(const BindingInfo &binding);
bool isSoftwareNumericParamCompatible(ReturnKind expectedKind, ReturnKind actualKind);
ReturnKind combineInferredNumericKinds(ReturnKind left, ReturnKind right);
bool isSyntheticBlockValueBinding(const Expr &expr);
bool isSumDefinition(const Definition &def);
const char *exprKindName(Expr::Kind kind);
bool isIfBlockEnvelope(const Expr &expr);
const Expr *getIfBlockEnvelopeValueExpr(const Expr &expr);
bool validateNamedArgumentsAgainstParams(const std::vector<ParameterInfo> &params,
                                         const std::vector<std::optional<std::string>> &argNames,
                                         std::string &error);

} // namespace primec::semantics
