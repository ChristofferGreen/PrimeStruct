#pragma once

#include <cstddef>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructFieldBindingHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using ResolveStructTypeNameFn = std::function<bool(const std::string &, const std::string &, std::string &)>;
using ValueKindFromTypeNameFn = std::function<LocalInfo::ValueKind(const std::string &)>;
using InferStructExprWithLocalsFn =
    std::function<std::string(const HirExprView &, const LocalMap &)>;
using IsKnownStructPathFn = std::function<bool(const std::string &)>;
using InferDefinitionStructReturnPathFn = std::function<std::string(const std::string &)>;

struct StructArrayFieldInfo {
  std::string typeName;
  std::string typeTemplateArg;
  bool isStatic = false;
};

struct StructArrayTypeInfo {
  std::string structPath;
  LocalInfo::ValueKind elementKind = LocalInfo::ValueKind::Unknown;
  int32_t fieldCount = 0;
};

using ResolveStructArrayTypeInfoFn = std::function<bool(const std::string &, StructArrayTypeInfo &)>;
using CollectStructArrayFieldsFn = std::function<bool(const std::string &, std::vector<StructArrayFieldInfo> &)>;

struct StructTypeResolutionAdapters {
  ResolveStructTypeNameFn resolveStructTypeName{};
  ExprLocalInfoVisitorFn applyStructValueInfo{};
};
using SetupCombineNumericKindsFn =
    std::function<LocalInfo::ValueKind(LocalInfo::ValueKind, LocalInfo::ValueKind)>;
struct SetupTypeAndStructTypeAdapters {
  ValueKindFromTypeNameFn valueKindFromTypeName{};
  SetupCombineNumericKindsFn combineNumericKinds{};
  StructTypeResolutionAdapters structTypeResolutionAdapters{};
};

struct StructArrayInfoAdapters {
  ResolveStructArrayTypeInfoFn resolveStructArrayTypeInfoFromPath{};
  ExprLocalInfoVisitorFn applyStructArrayInfo{};
};

struct StructSlotFieldInfo {
  std::string name;
  int32_t slotOffset = -1;
  int32_t slotCount = 0;
  LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
  std::string structPath;
  // A builtin `vector<T>` field whose element type is known: a scalar `T` (empty path) or the
  // struct path of `T`. A copy from a place gives the field its own element buffer.
  bool builtinVectorElementKnown = false;
  std::string builtinVectorElementStructPath{};
  // An `uninitialized<T>` field: raw storage the struct never copies or destroys by itself (the program
  // `init`s, `take`s and `drop`s it), so the struct'"'"'s copy and destroy skip it.
  bool isUninitializedStorage = false;
  // An `array<T>` field: one slot holding a pointer to an owned heap buffer laid out as an array value
  // (count, then the elements inline). A copy of the struct clones the buffer and a destroy frees it.
  // `arrayElementStructPath` is empty for a scalar element; `arrayElementSlotCount` is the slots of one element.
  bool isOwnedArray = false;
  LocalInfo::ValueKind arrayElementKind = LocalInfo::ValueKind::Unknown;
  std::string arrayElementStructPath{};
  int32_t arrayElementSlotCount = 1;
  // A struct element whose copy or destroy runs code (a `String` field, a vector, a helper): a clone of the buffer
  // runs each element's copy helpers and a destroy runs each element's destroy helpers.
  bool arrayElementNeedsLifecycle = false;
};

struct StructLayoutFieldInfo {
  std::string name;
  std::string typeName;
  std::string typeTemplateArg;
  bool isStatic = false;
};

// A variant of a sum whose payload is a struct or a builtin vector: its tag (slot 1 of the sum) and the
// path the payload (from slot 2) is copied and destroyed through.
struct SumPayloadLayoutInfo {
  int32_t tagValue = 0;
  std::string lifecyclePath;
};

struct StructSlotLayoutInfo {
  std::string structPath;
  int32_t totalSlots = 0;
  std::vector<StructSlotFieldInfo> fields;
  // Set for a sum, which has no fields.
  std::vector<SumPayloadLayoutInfo> sumPayloads;
};

using ResolveStructFieldSlotFn =
    std::function<bool(const std::string &, const std::string &, StructSlotFieldInfo &)>;
using ResolveStructSlotLayoutFn = std::function<bool(const std::string &, StructSlotLayoutInfo &)>;
using ResolveStructSlotFieldsFn =
    std::function<bool(const std::string &, std::vector<StructSlotFieldInfo> &)>;
struct StructSlotResolutionAdapters {
  ResolveStructSlotLayoutFn resolveStructSlotLayout{};
  ResolveStructFieldSlotFn resolveStructFieldSlot{};
};
struct StructLayoutResolutionAdapters {
  StructArrayInfoAdapters structArrayInfo{};
  StructSlotResolutionAdapters structSlotResolution{};
};
using CollectStructLayoutFieldsFn =
    std::function<bool(const std::string &, std::vector<StructLayoutFieldInfo> &)>;
using ResolveDefinitionNamespacePrefixByPathFn =
    std::function<bool(const std::string &, std::string &)>;
using StructSlotLayoutCache = std::unordered_map<std::string, StructSlotLayoutInfo>;
using StructLayoutFieldIndex = std::unordered_map<std::string, std::vector<StructLayoutFieldInfo>>;
using AppendStructLayoutFieldFn =
    std::function<void(const std::string &, const StructLayoutFieldInfo &)>;
using EnumerateStructLayoutFieldsFn =
    std::function<void(const AppendStructLayoutFieldFn &)>;

std::string joinTemplateArgsText(const HirExprStrings &args);

// A builtin `vector<T>` stored as the element of another builtin vector is an inline five-slot
// record. Its element struct path is the synthetic "/vector<E>", where E is the element struct
// path of `T` (a struct path or another "/vector<...>") or the scalar type name.
std::string nestedBuiltinVectorElementPath(const std::string &innerElementPath);
// Whether `path` is such a synthetic element path; `innerElementStructPathOut` gets the struct
// path of its own elements (empty for scalars), and `innerPackedBytesOut` is true for `u8`.
bool isNestedBuiltinVectorElementPath(const std::string &path,
                                      std::string *innerElementStructPathOut = nullptr,
                                      bool *innerPackedBytesOut = nullptr);
// A `Pointer<uninitialized<vector<T>>>` slot of a vector of structs (or of vectors) records the struct path of its
// elements in `vectorElementLifecyclePath`, so `init` copies and `drop` destroys them (docs/spec/value-lifecycle.md,
// Uninitialized Storage).
void applyUninitializedVectorSlotElementPath(const HirExprView &binding,
                                             const ResolveStructTypeNameFn &resolveStructTypeName,
                                             LocalInfo &info);
// Resolves the element type text of a builtin `vector<T>`: true with the struct path of `T`, the
// synthetic path of a builtin vector `T`, or an empty path for a scalar; false otherwise.
bool resolveBuiltinVectorElementStructPath(const std::string &elementText,
                                           const std::string &namespacePrefix,
                                           const ResolveStructTypeNameFn &resolveStructTypeName,
                                           std::string &elementStructPathOut);
// The element type text `T` of a definition declared `return<vector<T>>`; empty for any other return type.
std::string declaredBuiltinVectorReturnElementText(const HirDefinitionView &definition);
// The element type text `T` of the builtin `vector<T>` `definition` returns, declared or inferred (`inferred` may be
// null); empty for any other result.
std::string builtinVectorResultElementText(const HirDefinitionView &definition,
                                           const InferredVectorResults *inferred);

StructTypeResolutionAdapters makeStructTypeResolutionAdapters(
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases);
SetupTypeAndStructTypeAdapters makeSetupTypeAndStructTypeAdapters(
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases);
StructArrayInfoAdapters makeStructArrayInfoAdapters(
    const StructLayoutFieldIndex &fieldIndex,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName);
ResolveStructTypeNameFn makeResolveStructTypePathFromScope(
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases);
bool isWildcardImportPath(const std::string &path, std::string &prefixOut);
void buildDefinitionMapAndStructNames(const HirDefinitionViewRange &definitions,
                                      std::unordered_map<std::string, HirDefinitionPtr> &defMapOut,
                                      std::unordered_set<std::string> &structNamesOut);
void appendStructLayoutFieldsFromFieldBindings(
    const std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &structFieldInfoByName,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const AppendStructLayoutFieldFn &appendStructLayoutField);
std::unordered_map<std::string, std::string>
buildImportAliasesFromProgram(const std::vector<std::string> &imports,
                              const HirDefinitionViewRange &definitions,
                              const std::unordered_map<std::string, HirDefinitionPtr> &defMap);
bool resolveStructTypePathFromScope(
    const std::string &typeName,
    const std::string &namespacePrefix,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    std::string &resolvedOut);
std::string resolveStructTypePathCandidateFromScope(
    const std::string &typeName,
    const std::string &namespacePrefix,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases);
std::string resolveStructLayoutExprPathFromScope(
    const HirExprView &expr,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases);
bool resolveDefinitionNamespacePrefixFromMap(
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::string &defPath,
    std::string &namespacePrefixOut);
StructLayoutFieldIndex buildStructLayoutFieldIndex(
    std::size_t structReserveHint,
    const EnumerateStructLayoutFieldsFn &enumerateStructLayoutFields);
bool collectStructLayoutFieldsFromIndex(const StructLayoutFieldIndex &fieldIndex,
                                        const std::string &structPath,
                                        std::vector<StructLayoutFieldInfo> &out);
bool collectStructArrayFieldsFromLayoutIndex(const StructLayoutFieldIndex &fieldIndex,
                                             const std::string &structPath,
                                             std::vector<StructArrayFieldInfo> &out);
bool resolveStructArrayTypeInfoFromLayoutFieldIndex(const std::string &structPath,
                                                    const StructLayoutFieldIndex &fieldIndex,
                                                    const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                                    StructArrayTypeInfo &out);
bool resolveStructArrayTypeInfoFromBindingWithLayoutFieldIndex(
    const HirExprView &expr,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructArrayTypeInfo &out);
ResolveStructArrayTypeInfoFn makeResolveStructArrayTypeInfoFromLayoutFieldIndex(
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName);
bool resolveStructArrayTypeInfoFromPath(const std::string &structPath,
                                        const CollectStructArrayFieldsFn &collectStructArrayFields,
                                        const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                        StructArrayTypeInfo &out);
bool resolveStructArrayTypeInfoFromBinding(
    const HirExprView &expr,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const CollectStructArrayFieldsFn &collectStructArrayFields,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructArrayTypeInfo &out);
void applyStructArrayInfoFromBinding(const HirExprView &expr,
                                     const ResolveStructTypeNameFn &resolveStructTypeName,
                                     const CollectStructArrayFieldsFn &collectStructArrayFields,
                                     const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                     LocalInfo &info);
void applyStructArrayInfoFromBindingWithLayoutFieldIndex(
    const HirExprView &expr,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    LocalInfo &info);
ExprLocalInfoVisitorFn makeApplyStructArrayInfoFromBindingWithLayoutFieldIndex(
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const StructLayoutFieldIndex &fieldIndex,
    const ValueKindFromTypeNameFn &valueKindFromTypeName);
bool resolveStructSlotFieldByName(const std::vector<StructSlotFieldInfo> &fields,
                                  const std::string &fieldName,
                                  StructSlotFieldInfo &out);
bool resolveStructFieldSlotFromLayout(const std::string &structPath,
                                      const std::string &fieldName,
                                      const ResolveStructSlotFieldsFn &resolveStructSlotFields,
                                      StructSlotFieldInfo &out);
bool resolveStructSlotLayoutFromDefinitionFields(
    const std::string &structPath,
    const CollectStructLayoutFieldsFn &collectStructLayoutFields,
    const ResolveDefinitionNamespacePrefixByPathFn &resolveDefinitionNamespacePrefix,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotLayoutInfo &out,
    std::string &error);
// The specialized vector record that stores a `vector<T>` sum payload inline. False for any other type text.
bool resolveVectorPayloadRecordPath(const std::string &typeText, std::string &pathOut);
bool resolveStructSlotLayoutFromDefinitionFieldIndex(
    const std::string &structPath,
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotLayoutInfo &out,
    std::string &error);
bool resolveStructFieldSlotFromDefinitionFields(
    const std::string &structPath,
    const std::string &fieldName,
    const CollectStructLayoutFieldsFn &collectStructLayoutFields,
    const ResolveDefinitionNamespacePrefixByPathFn &resolveDefinitionNamespacePrefix,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotFieldInfo &out,
    std::string &error);
bool resolveStructFieldSlotFromDefinitionFieldIndex(
    const std::string &structPath,
    const std::string &fieldName,
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    StructSlotFieldInfo &out,
    std::string &error);
ResolveStructSlotLayoutFn makeResolveStructSlotLayoutFromDefinitionFieldIndex(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    std::string &error);
ResolveStructFieldSlotFn makeResolveStructFieldSlotFromDefinitionFieldIndex(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    StructSlotLayoutCache &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    std::string &error);
StructSlotResolutionAdapters
makeStructSlotResolutionAdapters(const StructLayoutFieldIndex &fieldIndex,
                                 const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                                 const ResolveStructTypeNameFn &resolveStructTypeName,
                                 const ValueKindFromTypeNameFn &valueKindFromTypeName,
                                 StructSlotLayoutCache &layoutCache,
                                 std::unordered_set<std::string> &layoutStack,
                                 std::string &error);
StructSlotResolutionAdapters makeStructSlotResolutionAdaptersWithOwnedState(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    std::string &error);
StructLayoutResolutionAdapters makeStructLayoutResolutionAdaptersWithOwnedSlotState(
    const StructLayoutFieldIndex &fieldIndex,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    std::string &error);
ExprLocalInfoVisitorFn makeApplyStructValueInfoFromBinding(
    const ResolveStructTypeNameFn &resolveStructTypeName);
void applyStructValueInfoFromBinding(const HirExprView &expr,
                                     const ResolveStructTypeNameFn &resolveStructTypeName,
                                     LocalInfo &info);
std::string
inferStructReturnPathFromDefinition(const HirDefinitionView &def,
                                    const ResolveStructTypeNameFn &resolveStructTypeName,
                                    const ExprStringFn &inferStructExprPath);
std::string inferStructPathFromCallTarget(
    const HirExprView &expr,
    const ExprStringFn &resolveExprPath,
    const IsKnownStructPathFn &isKnownStructPath,
    const InferDefinitionStructReturnPathFn &inferDefinitionStructReturnPath);
std::string inferStructPathFromNameExpr(const HirExprView &expr, const LocalMap &localsIn);
std::string
inferStructPathFromFieldAccessCall(const HirExprView &expr,
                                   const LocalMap &localsIn,
                                   const InferStructExprWithLocalsFn &inferStructExprPath,
                                   const ResolveStructFieldSlotFn &resolveStructFieldSlot);

} // namespace primec::ir_lowerer
