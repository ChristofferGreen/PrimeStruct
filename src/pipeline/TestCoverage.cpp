#include "TestCoverage.h"

#include "primec/support/Json.h"

#include <algorithm>
#include <unordered_map>

namespace primec {
namespace {

std::string stringList(const std::vector<std::string> &values) {
  std::string text = "[";
  for (size_t index = 0; index < values.size(); ++index) {
    text += (index == 0 ? "" : ", ") + std::string("\"") + jsonEscape(values[index]) + "\"";
  }
  return text + "]";
}

bool positionBefore(int line, int column, int otherLine, int otherColumn) {
  return line != otherLine ? line < otherLine : column < otherColumn;
}

} // namespace

TestCoverage::TestCoverage(std::vector<CoverageDefinition> definitions)
    : definitions_(std::move(definitions)) {
  std::sort(definitions_.begin(),
            definitions_.end(),
            [](const CoverageDefinition &left, const CoverageDefinition &right) {
              return left.path < right.path;
            });
  hits_.resize(definitions_.size());
}

int TestCoverage::definitionAt(const std::string &file, uint32_t line, uint32_t column) const {
  int best = -1;
  for (size_t index = 0; index < definitions_.size(); ++index) {
    const CoverageDefinition &definition = definitions_[index];
    if (definition.file != file ||
        positionBefore(
            static_cast<int>(line), static_cast<int>(column), definition.line, definition.column) ||
        positionBefore(definition.endLine,
                       definition.endColumn,
                       static_cast<int>(line),
                       static_cast<int>(column))) {
      continue;
    }
    // The innermost span starts last.
    if (best < 0 || positionBefore(definitions_[static_cast<size_t>(best)].line,
                                   definitions_[static_cast<size_t>(best)].column,
                                   definition.line,
                                   definition.column)) {
      best = static_cast<int>(index);
    }
  }
  return best;
}

template <typename Visit>
void TestCoverage::forEachInstruction(const IrModule &module, Visit visit) {
  std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *> byDebugId;
  byDebugId.reserve(module.instructionSourceMap.size());
  for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
    byDebugId.emplace(entry.debugId, &entry);
  }
  std::map<InstructionKey, size_t> ordinals;
  for (size_t function = 0; function < module.functions.size(); ++function) {
    const std::vector<IrInstruction> &instructions = module.functions[function].instructions;
    for (size_t index = 0; index < instructions.size(); ++index) {
      const auto entry = byDebugId.find(instructions[index].debugId);
      if (entry == byDebugId.end() || entry->second->line == 0) {
        continue;
      }
      const int definition =
          definitionAt(entry->second->sourceUnit, entry->second->line, entry->second->column);
      if (definition < 0) {
        continue;
      }
      InstructionKey key{entry->second->sourceUnit, entry->second->line, entry->second->column, 0};
      std::get<3>(key) = ordinals[key]++;
      visit(static_cast<size_t>(definition), key, index, function);
    }
  }
}

void TestCoverage::addRun(const std::string &test,
                          const IrModule &module,
                          const VmTestRunResult &run) {
  forEachInstruction(
      module, [&](size_t definition, const InstructionKey &key, size_t index, size_t function) {
        DefinitionHits &state = hits_[definition];
        uint64_t &count = state.instructions[key];
        const uint64_t executed = function < run.hits.size() && index < run.hits[function].size()
                                      ? run.hits[function][index]
                                      : 0;
        count += executed;
        if (executed != 0) {
          state.tests.insert(test);
        }
      });
}

std::vector<std::string> TestCoverage::unsizedPaths() const {
  std::vector<std::string> paths;
  for (size_t index = 0; index < definitions_.size(); ++index) {
    if (hits_[index].instructions.empty()) {
      paths.push_back(definitions_[index].path);
    }
  }
  return paths;
}

void TestCoverage::addUnrunInstructions(const IrModule &module) {
  std::vector<bool> unsized(hits_.size());
  for (size_t index = 0; index < hits_.size(); ++index) {
    unsized[index] = hits_[index].instructions.empty();
  }
  forEachInstruction(module, [&](size_t definition, const InstructionKey &key, size_t, size_t) {
    if (unsized[definition]) {
      hits_[definition].instructions.emplace(key, 0);
    }
  });
}

std::string TestCoverage::toJson(const std::vector<std::string> &tests) const {
  std::vector<std::string> sortedTests = tests;
  std::sort(sortedTests.begin(), sortedTests.end());
  std::string json = "{\n  \"coverageVersion\": 1,\n  \"tests\": " + stringList(sortedTests) +
                     ",\n  \"definitions\": [";
  for (size_t index = 0; index < definitions_.size(); ++index) {
    const DefinitionHits &state = hits_[index];
    uint64_t reached = 0;
    uint64_t hits = 0;
    for (const auto &[key, count] : state.instructions) {
      reached += count != 0 ? 1 : 0;
      hits += count;
    }
    json += std::string(index == 0 ? "\n" : ",\n") + "    {\"path\": \"" +
            jsonEscape(definitions_[index].path) + "\", \"reached\": " + std::to_string(reached) +
            ", \"total\": " +
            (state.instructions.empty() ? std::string("null")
                                        : std::to_string(state.instructions.size())) +
            ", \"hits\": " + std::to_string(hits) + ", \"tests\": " +
            stringList(std::vector<std::string>(state.tests.begin(), state.tests.end())) + "}";
  }
  json += definitions_.empty() ? "]\n}\n" : "\n  ]\n}\n";
  return json;
}

} // namespace primec
