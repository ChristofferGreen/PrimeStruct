#pragma once

#include <cstdint>
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "structs/IrLowererStructFieldBindingHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "primec/ir/Ir.h"

namespace primec {
struct SemanticProgramTypeMetadata;
}

namespace primec::ir_lowerer {

struct BindingTypeLayout {
  uint32_t sizeBytes = 0;
  uint32_t alignmentBytes = 1;
};

uint32_t alignTo(uint32_t value, uint32_t alignment);
bool parsePositiveInt(const std::string &text, int &valueOut);
bool extractAlignment(const HirExprTransforms &transforms,
                      const std::string &context,
                      uint32_t &alignmentOut,
                      bool &hasAlignment,
                      std::string &error);
bool classifyBindingTypeLayout(const LayoutFieldBinding &binding,
                               BindingTypeLayout &layoutOut,
                               std::string &structTypeNameOut,
                               std::string &errorOut);
bool resolveBindingTypeLayout(
    const LayoutFieldBinding &binding,
    const std::string &namespacePrefix,
    const std::function<std::string(const std::string &, const std::string &)>
        &resolveStructTypePath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::function<bool(const HirDefinitionView &, IrStructLayout &, std::string &)>
        &computeStructLayout,
    BindingTypeLayout &layoutOut,
    std::string &errorOut);
bool computeStructLayoutWithCache(
    const std::string &structPath,
    std::unordered_map<std::string, IrStructLayout> &layoutCache,
    std::unordered_set<std::string> &layoutStack,
    const std::function<bool(IrStructLayout &, std::string &)> &computeUncachedLayout,
    IrStructLayout &layoutOut,
    std::string &errorOut);
bool computeStructLayoutUncached(
    const HirDefinitionView &def,
    const std::vector<LayoutFieldBinding> &fieldBindings,
    const std::function<bool(const LayoutFieldBinding &, BindingTypeLayout &, std::string &)>
        &resolveFieldTypeLayout,
    const SemanticProgramTypeMetadata *typeMetadata,
    IrStructLayout &layoutOut,
    std::string &errorOut);
bool computeStructLayoutFromFieldInfo(
    const HirDefinitionView &def,
    const std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &structFieldInfoByName,
    const std::function<std::string(const std::string &, const std::string &)>
        &resolveStructTypePath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::function<bool(const HirDefinitionView &, IrStructLayout &)> &computeStructLayout,
    IrStructLayout &layoutOut,
    std::string &errorOut);
bool appendProgramStructLayouts(
    const HirProgramView &program,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::function<bool(const HirDefinitionView &, IrStructLayout &)> &computeStructLayout,
    std::vector<IrStructLayout> &layoutsOut,
    std::string &errorOut);
bool appendStructLayoutField(
    const std::string &structPath,
    const HirExprView &fieldExpr,
    const LayoutFieldBinding &binding,
    const std::function<bool(const LayoutFieldBinding &, BindingTypeLayout &, std::string &)>
        &resolveTypeLayout,
    uint32_t &offsetInOut,
    uint32_t &structAlignmentInOut,
    IrStructLayout &layoutOut,
    std::string &errorOut);
bool isLayoutQualifierName(const std::string &name);
IrStructFieldCategory fieldCategory(const HirExprView &expr);
IrStructVisibility fieldVisibility(const HirExprView &expr);
bool isStaticField(const HirExprView &expr);

} // namespace primec::ir_lowerer
