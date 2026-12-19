#pragma once

#include <string>
#include "core/IrLowererHirDefinitionView.h"
#include <unordered_map>
#include <unordered_set>

#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

// Lays out the sums the fields of `structPath` (and of the structs inside it) name before the struct itself, so
// the field layout resolver finds them in `layoutCache`.
bool layoutSumFieldsOf(const std::string &structPath,
                       const StructLayoutFieldIndex &fieldIndex,
                       const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                       const ResolveStructTypeNameFn &resolveStructTypeName,
                       const ValueKindFromTypeNameFn &valueKindFromTypeName,
                       StructSlotLayoutCache &layoutCache,
                       std::unordered_set<std::string> &layoutStack,
                       std::unordered_set<std::string> &visited,
                       std::string &error);

} // namespace primec::ir_lowerer
