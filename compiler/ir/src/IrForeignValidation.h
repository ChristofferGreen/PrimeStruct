#pragma once

#include "primec/ir/Ir.h"
#include "primec/ir/IrValidation.h"

#include <string>

namespace primec {

// The largest number of parameters a foreign import may have.
constexpr size_t MaxForeignParameterCount = 4096;

// Checks the import tables of a module on their own: host imports have unique, non-empty names; foreign imports have a
// symbol, an abi of "c" or "cpp" and no void parameter. Returns false and sets `error` for the first problem.
bool validateImportTables(const IrModule &module, std::string &error);

// What is wrong with a CallForeign instruction for `target`, or an empty string. The backends that do not run it name
// themselves; the index and the parameter count are checked for every target.
std::string foreignCallProblem(const IrModule &module,
                               const IrInstruction &instruction,
                               IrValidationTarget target);

} // namespace primec
