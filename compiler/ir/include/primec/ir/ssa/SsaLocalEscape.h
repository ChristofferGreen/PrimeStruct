#pragma once

#include "primec/ir/IrLocalEscape.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Which local slots of `function` can be reached through memory (see primec/ir/IrLocalEscape.h), read off the local
// instructions of the SSA form.
IrLocalEscapeInfo ssaLocalEscape(const SsaFunction &function);

} // namespace primec
