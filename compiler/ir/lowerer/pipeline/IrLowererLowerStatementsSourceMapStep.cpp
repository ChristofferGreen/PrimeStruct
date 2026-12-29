#include "core/IrLowererFunctionEmitter.h"
#include "pipeline/IrLowererLowerStatementsSourceMapStep.h"

#include "strings/IrLowererStringPushMarks.h"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace primec::ir_lowerer {

bool runLowerStatementsSourceMapStep(const LowerStatementsSourceMapStepInput &input,
                                     std::string &errorOut) {
  if (input.functionSyntaxProvenanceByName == nullptr) {
    errorOut = "native backend missing statements source-map step dependency: functionSyntaxProvenanceByName";
    return false;
  }
  if (input.instructionSourceRangesByFunction == nullptr) {
    errorOut = "native backend missing statements source-map step dependency: instructionSourceRangesByFunction";
    return false;
  }
  if (input.stringTable == nullptr) {
    errorOut = "native backend missing statements source-map step dependency: stringTable";
    return false;
  }
  if (input.outModule == nullptr) {
    errorOut = "native backend missing statements source-map step dependency: outModule";
    return false;
  }

  for (auto &rangeEntry : *input.instructionSourceRangesByFunction) {
    auto &ranges = rangeEntry.second;
    std::sort(ranges.begin(), ranges.end(), [](const InstructionSourceRange &left, const InstructionSourceRange &right) {
      if (left.beginIndex != right.beginIndex) {
        return left.beginIndex < right.beginIndex;
      }
      if (left.endIndex != right.endIndex) {
        return left.endIndex < right.endIndex;
      }
      if (left.line != right.line) {
        return left.line < right.line;
      }
      if (left.column != right.column) {
        return left.column < right.column;
      }
      return left.sourceUnit < right.sourceUnit;
    });
  }

  size_t totalInstructionCount = 0;
  for (const auto &loweredFunction : input.outModule->functions) {
    totalInstructionCount += emittedInstructionCount(loweredFunction);
  }
  input.outModule->instructionSourceMap.clear();
  input.outModule->instructionSourceMap.reserve(totalInstructionCount);

  uint64_t nextInstructionDebugId = 1;
  for (auto &loweredFunction : input.outModule->functions) {
    uint32_t fallbackSourceLine = 0;
    uint32_t fallbackSourceColumn = 0;
    std::string fallbackSourceUnit;
    auto provenanceIt = input.functionSyntaxProvenanceByName->find(loweredFunction.name);
    if (provenanceIt != input.functionSyntaxProvenanceByName->end()) {
      fallbackSourceLine = provenanceIt->second.line;
      fallbackSourceColumn = provenanceIt->second.column;
      fallbackSourceUnit = provenanceIt->second.sourceUnit;
    }
    const auto sourceRangesIt = input.instructionSourceRangesByFunction->find(loweredFunction.name);
    const std::vector<InstructionSourceRange> *sourceRanges =
        sourceRangesIt == input.instructionSourceRangesByFunction->end() ? nullptr : &sourceRangesIt->second;
    // The ranges are sorted by begin index, so a sweep keeps the ranges that cover the current instruction (in the
    // same order a full scan would meet them) instead of scanning every earlier range for every instruction.
    std::vector<const InstructionSourceRange *> activeRanges;
    size_t nextRange = 0;
    IrLowererFunctionEmitter emitter(loweredFunction);
    for (size_t instructionIndex = 0; instructionIndex < emitter.currentPosition();
         ++instructionIndex) {
      if (nextInstructionDebugId > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
        errorOut = "too many IR instructions for debug id metadata";
        return false;
      }
      const uint32_t debugId = static_cast<uint32_t>(nextInstructionDebugId);
      emitter.setDebugId(instructionIndex, debugId);
      uint32_t sourceLine = fallbackSourceLine;
      uint32_t sourceColumn = fallbackSourceColumn;
      std::string sourceUnit = fallbackSourceUnit;
      IrSourceMapProvenance sourceProvenance = IrSourceMapProvenance::SyntheticIr;
      if (sourceRanges != nullptr) {
        while (nextRange < sourceRanges->size() && (*sourceRanges)[nextRange].beginIndex <= instructionIndex) {
          activeRanges.push_back(&(*sourceRanges)[nextRange]);
          ++nextRange;
        }
        activeRanges.erase(std::remove_if(activeRanges.begin(),
                                          activeRanges.end(),
                                          [instructionIndex](const InstructionSourceRange *range) {
                                            return range->endIndex <= instructionIndex;
                                          }),
                           activeRanges.end());
        const InstructionSourceRange *bestRange = nullptr;
        for (const InstructionSourceRange *rangePtr : activeRanges) {
          const InstructionSourceRange &range = *rangePtr;
          if (bestRange == nullptr) {
            bestRange = &range;
          } else {
            const size_t bestWidth = bestRange->endIndex - bestRange->beginIndex;
            const size_t width = range.endIndex - range.beginIndex;
            if (width < bestWidth || (width == bestWidth && range.beginIndex >= bestRange->beginIndex)) {
              bestRange = &range;
            }
          }
        }
        if (bestRange != nullptr) {
          sourceLine = bestRange->line;
          sourceColumn = bestRange->column;
          if (!bestRange->sourceUnit.empty()) {
            sourceUnit = bestRange->sourceUnit;
          }
          sourceProvenance = bestRange->provenance;
        }
      }
      input.outModule->instructionSourceMap.push_back(
          {debugId, sourceLine, sourceColumn, sourceProvenance, std::move(sourceUnit)});
      ++nextInstructionDebugId;
    }
  }

  input.outModule->stringTable = std::move(*input.stringTable);
  return resolveStringLiteralPushMarks(*input.outModule, errorOut);
}

} // namespace primec::ir_lowerer
