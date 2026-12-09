#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "primec/ast/Ast.h"
#include "primec/ir_lowerer/IrLowererLowerSetupStage.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"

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
bool isCollectionVectorConstructorCallee(const Definition *callee);

// The struct type a binding declared as `declaredTypeName` has once its brace initializer constructs
// `calleeFullPath`: the callee's own path when the declared name is that path's last segment written without a
// leading slash (`Tally` for `/zed/Tally`), the declared name otherwise.
std::string structTypeNameAfterInitializer(const std::string &declaredTypeName,
                                           const std::string &calleeFullPath);

// Makes the struct local `ownedInfo` (already placed in `setupStage.function`) owned by the innermost scope when
// destroying a value of its type runs code: gives it a drop flag, sets the flag and adds a drop entry the scope
// runs when it ends. Does nothing outside a scope or for a type that needs no destroy.
void registerOwnedStructLocal(
    LowerSetupStageState &setupStage,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<int32_t()> &allocTempLocal,
    LocalInfo &ownedInfo);

} // namespace primec::ir_lowerer
