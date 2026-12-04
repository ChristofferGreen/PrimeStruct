#pragma once

#include <functional>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir_lowerer/IrLowererLowerSetupStage.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// A mutable `array<T>` local (`T` a scalar) owns its elements: bound from an array place (a local array, a parameter,
// a field or an element; `isTemporarySource` says the place is a temporary) it holds a heap copy, bound from a
// temporary it takes the temporary over and owns nothing until `assign` gives it a buffer; a read-only binding views
// the place (docs/spec/value-lifecycle.md, Copies). Called after the binding's slot received the pointer to the array
// it was bound from; does nothing for another kind of binding. Gives the local a drop flag and registers the
// scope-end free in the innermost file scope.
void bindOwnedArrayLocal(LocalInfo &info,
                         const Expr &init,
                         const LocalMap &locals,
                         bool isTemporarySource,
                         std::vector<IrInstruction> &instructions,
                         const Int32ProviderFn &allocTempLocal,
                         LowerSetupStageState &setupStage);

// A struct whose fields are all one scalar kind lives as an array local. Whether `init` is a place such a binding of
// `structTypeName` copies the slots of: another such local, or an element access that is not a temporary.
bool isScalarStructPlaceSource(const Expr &init,
                               const LocalMap &locals,
                               const std::string &structTypeName,
                               bool isTemporarySource);

} // namespace primec::ir_lowerer
