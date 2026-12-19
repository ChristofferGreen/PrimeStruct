#include "SemanticProductValidation.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "SemanticProductCoverage.h"
#include "ValidationHirScope.h"
#include "SemanticProductFacts.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererCallHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

namespace {

bool isStructLikeSemanticProductCategory(const std::string &category) {
  return category == "struct" || category == "pod" || category == "handle" ||
         category == "gpu_lane";
}

std::size_t countSemanticProductLayoutFields(const Definition &def) {
  std::size_t count = 0;
  for (const auto &stmt : def.statements) {
    if (stmt.isBinding && !isStaticField(stmt)) {
      ++count;
    }
  }
  return count;
}

} // namespace

bool validateSemanticProductStructLayoutCoverage(const Program &program,
                                                 const SemanticProgram *semanticProgram,
                                                 std::string &errorOut) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  std::unordered_map<std::string, const Definition *> defMap;
  defMap.reserve(program.definitions.size());
  for (const auto &def : program.definitions) {
    defMap.emplace(def.fullPath, &def);
  }

  std::unordered_set<std::string> semanticStructPaths;
  for (const auto *typeMetadata : hirStructTypeMetadataView()) {
    if (typeMetadata == nullptr || typeMetadata->fullPath.empty() ||
        !isStructLikeSemanticProductCategory(typeMetadata->category)) {
      continue;
    }
    if (!semanticStructPaths.insert(typeMetadata->fullPath).second) {
      errorOut = "duplicate semantic-product type metadata: " + typeMetadata->fullPath;
      return false;
    }

    const auto defIt = defMap.find(typeMetadata->fullPath);
    if (defIt == defMap.end() || defIt->second == nullptr) {
      errorOut = "missing semantic-product struct provenance: " + typeMetadata->fullPath;
      return false;
    }

    const Definition &def = *defIt->second;
    const std::size_t layoutFieldCount = countSemanticProductLayoutFields(def);
    if (typeMetadata->fieldCount != layoutFieldCount) {
      errorOut = "semantic-product struct field count mismatch: " + def.fullPath;
      return false;
    }

    const auto semanticFields =
        semanticProgramStructFieldMetadataView(*semanticProgram, def.fullPath);
    std::size_t fieldIndex = 0;
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding || isStaticField(stmt)) {
        continue;
      }
      const auto semanticFieldIt =
          std::find_if(semanticFields.begin(),
                       semanticFields.end(),
                       [&](const SemanticProgramStructFieldMetadata *fieldMetadata) {
                         return fieldMetadata != nullptr &&
                                fieldMetadata->fieldIndex == fieldIndex &&
                                fieldMetadata->fieldName == stmt.name();
                       });
      if (semanticFieldIt == semanticFields.end()) {
        errorOut =
            "missing semantic-product struct field metadata: " + def.fullPath + "/" + stmt.name();
        return false;
      }
      if ((*semanticFieldIt)->bindingTypeText.empty()) {
        errorOut = "missing semantic-product struct field binding type: " + def.fullPath + "/" +
                   stmt.name();
        return false;
      }
      ++fieldIndex;
    }
    if (semanticFields.size() != layoutFieldCount) {
      errorOut = "semantic-product struct field count mismatch: " + def.fullPath;
      return false;
    }
  }

  for (const auto &def : program.definitions) {
    if (isStructDefinition(def) && semanticStructPaths.count(def.fullPath) == 0) {
      errorOut = "missing semantic-product type metadata: " + def.fullPath;
      return false;
    }
  }

  return true;
}

} // namespace primec::ir_lowerer
