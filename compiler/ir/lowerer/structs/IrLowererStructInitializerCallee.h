#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "primec/ast/Ast.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// True when `path` names a generated specialization of the stdlib collection type `typeName` of
// `collectionName` (the type's own path followed by `__` and the specialization key).
bool matchesGeneratedSpecializedCollectionType(std::string_view path,
                                               std::string_view collectionName,
                                               std::string_view typeName);

// True when `path` is one of the stdlib constructor helpers of the vector collection (the base constructor and its
// fixed-size wrappers), possibly a generated specialization.
bool isCollectionVectorConstructorPath(std::string path);

// True when `callee` is one of those constructor helpers.
bool isCollectionVectorConstructorCallee(HirDefinitionPtr callee);

// The struct type a binding declared as `declaredTypeName` has once its brace initializer constructs
// `calleeFullPath`: the callee's own path when the declared name is that path's last segment written without a
// leading slash (`Tally` for `/zed/Tally`), the declared name otherwise.
std::string structTypeNameAfterInitializer(const std::string &declaredTypeName,
                                           const std::string &calleeFullPath);

// What the struct-surface resolution of a binding's initializer needs: the struct names and definitions of the program
// and the two name resolvers of the statement lowerer.
struct StructInitializerServices {
  const std::unordered_set<std::string> &structNames;
  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  ResolveStructTypeNameFn resolveStructTypeName;
  ExprStringFn resolveExprPath;
};

// Resolves the struct surface of the initializer `init` of a struct-typed binding whose local is `info`:
//  - `initCallee` is the definition the initializer calls (resolved by the caller), and is set to the struct a brace
//    constructor without a resolved callee builds when `initStruct` (the struct path inferred for the initializer)
//    names a struct definition;
//  - `info.structTypeName` becomes the constructed struct's path when the declared name is its short spelling, and the
//    binding's own vector backing type when the initializer constructs a vector;
//  - an initializer whose struct differs from the binding's type is an error (`error` is set, false returned).
bool resolveStructInitializerSurface(const HirExprView &stmt,
                                     const HirExprView &init,
                                     std::string initStruct,
                                     const StructInitializerServices &services,
                                     HirDefinitionPtr &initCallee,
                                     LocalInfo &info,
                                     std::string &error);

// Makes the struct local `ownedInfo` (already placed in `setupStage.function`) owned by the innermost scope when
// destroying a value of its type runs code: gives it a drop flag, sets the flag and adds a drop entry the scope
// runs when it ends. Does nothing outside a scope or for a type that needs no destroy.
void registerOwnedStructLocal(
    LowerSetupStageState &setupStage,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<int32_t()> &allocTempLocal,
    LocalInfo &ownedInfo);

} // namespace primec::ir_lowerer
