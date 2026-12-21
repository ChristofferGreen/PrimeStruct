#include "PropertyTest.h"

#include "PropertyValue.h"
#include "PropertyWrapper.h"
#include "TestModule.h"

#include "primec/frontend/SourceOverrides.h"

#include "primec/runtime/VmTestRunner.h"

#include <algorithm>
#include <map>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <vector>

namespace primec {
namespace {

using property::PropertyParameter;
using property::Value;

constexpr int MaxShrinkRuns = 4000;

// Where a slot's value is pushed in the compiled module.
struct SlotSite {
  size_t function = 0;
  size_t instruction = 0;
};

enum class TrialResult { Passed, Discarded, Failed };

struct Trial {
  TrialResult result = TrialResult::Passed;
  std::string reason;
};

class PropertyRun {
public:
  PropertyRun(const IrModule &module,
              std::vector<SlotSite> sites,
              const TestExecutor &execute,
              std::string testPath)
      : module_(module), sites_(std::move(sites)), execute_(execute),
        testPath_(std::move(testPath)) {
  }

  Trial run(const std::vector<PropertyParameter> &parameters, const std::vector<Value> &values) {
    std::vector<int64_t> slots;
    for (size_t i = 0; i < parameters.size(); ++i) {
      property::collectSlots(parameters[i].type, values[i], slots);
    }
    for (size_t i = 0; i < slots.size() && i < sites_.size(); ++i) {
      module_.functions[sites_[i].function].instructions[sites_[i].instruction].imm =
          static_cast<uint64_t>(slots[i]);
    }
    Trial trial;
    StderrCapture capture;
    const VmTestRunResult result = execute_(module_, false);
    const std::string faultText = capture.finish();
    if (!result.completed) {
      trial.result = TrialResult::Failed;
      trial.reason = result.error.empty() ? "the test stopped" : result.error;
    } else if (result.exitCode != 0) {
      // A failed `require(...)` of the test itself is a precondition: the inputs are outside what the test takes.
      const std::string precondition = "requirement contract failed on " + testPath_ + ": ";
      const std::string clause =
          "requirement contract failed on " + testPath_ + "__require_clause_";
      if (faultText.rfind(precondition, 0) == 0 || faultText.rfind(clause, 0) == 0) {
        trial.result = TrialResult::Discarded;
      } else {
        trial.result = TrialResult::Failed;
        trial.reason =
            faultText.empty() ? "returned " + std::to_string(result.exitCode) : faultText;
        if (faultText.rfind("requirement contract failed on /std/test/check", 0) == 0) {
          trial.reason = "a check(...) did not hold";
        }
      }
    }
    return trial;
  }

private:
  IrModule module_;
  std::vector<SlotSite> sites_;
  const TestExecutor &execute_;
  std::string testPath_;
};

std::string describeInputs(const std::vector<PropertyParameter> &parameters,
                           const std::vector<Value> &values) {
  std::string text;
  for (size_t i = 0; i < parameters.size(); ++i) {
    text += (i == 0 ? "" : ", ") + parameters[i].name + " = " +
            property::renderValue(parameters[i].type, values[i]);
  }
  return text;
}

bool readProgramText(const Options &options, std::string &text) {
  if (options.inMemorySource.has_value()) {
    text = *options.inMemorySource;
    return true;
  }
  std::string overrideText;
  if (lookupSourceOverride(options.inputPath, overrideText)) {
    text = std::move(overrideText);
    return true;
  }
  std::ifstream file(options.inputPath, std::ios::binary);
  if (!file) {
    return false;
  }
  text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  return true;
}

// The pushes of the sentinel literals in the compiled module, one per slot.
bool locateSlots(const IrModule &module, size_t slotCount, std::vector<SlotSite> &sites) {
  sites.assign(slotCount, SlotSite{});
  std::vector<bool> found(slotCount, false);
  for (size_t f = 0; f < module.functions.size(); ++f) {
    const std::vector<IrInstruction> &instructions = module.functions[f].instructions;
    for (size_t i = 0; i < instructions.size(); ++i) {
      if (instructions[i].op != IrOpcode::PushI64 || instructions[i].isStringLiteral) {
        continue;
      }
      const int64_t value = static_cast<int64_t>(instructions[i].imm);
      for (size_t slot = 0; slot < slotCount; ++slot) {
        if (!found[slot] && value == property::sentinelValue(slot)) {
          sites[slot] = SlotSite{f, i};
          found[slot] = true;
          break;
        }
      }
    }
  }
  return std::all_of(found.begin(), found.end(), [](bool seen) { return seen; });
}

} // namespace

PropertyReport runPropertyTest(const Options &options,
                               const IrBackend &vmBackend,
                               const TestExecutor &execute,
                               const Program &program,
                               const Definition &test) {
  PropertyReport report;
  report.seed = options.testSeed;
  std::vector<PropertyParameter> parameters;
  bool returnsVoid = true;
  if (!property::resolveProperty(program, test, parameters, returnsVoid, report.reason)) {
    return report;
  }
  property::narrowByRequirements(test, parameters);
  std::string source;
  if (!readProgramText(options, source)) {
    report.reason = "cannot read " + options.inputPath;
    return report;
  }
  source += property::generateEntrySource(test, parameters, returnsVoid);
  IrModule module;
  if (!compileTestModule(
          options, vmBackend, property::entryPathFor(test), true, source, module, report.reason)) {
    return report;
  }
  std::vector<SlotSite> sites;
  if (!locateSlots(module, property::totalSlots(parameters), sites)) {
    report.reason = "the generated entry of " + test.fullPath + " lost an input slot in lowering";
    return report;
  }
  PropertyRun runner(module, std::move(sites), execute, test.fullPath);

  const int wantedTrials = std::max(options.testTrials, 1);
  const int maxDraws = wantedTrials * 10;
  for (int draw = 0; draw < maxDraws && report.trials < wantedTrials; ++draw) {
    property::Generator generator(
        property::trialSeed(options.testSeed, test.fullPath, static_cast<uint64_t>(draw)));
    std::vector<Value> values;
    for (const PropertyParameter &parameter : parameters) {
      values.push_back(property::generateValue(parameter.type, generator));
    }
    const Trial trial = runner.run(parameters, values);
    if (trial.result == TrialResult::Discarded) {
      ++report.discarded;
      continue;
    }
    ++report.trials;
    if (trial.result == TrialResult::Passed) {
      continue;
    }
    // A counterexample: shrink it while it keeps failing.
    report.failingTrial = report.trials;
    report.reason = trial.reason;
    int runs = 0;
    bool improved = true;
    while (improved && runs < MaxShrinkRuns) {
      improved = false;
      for (size_t p = 0; p < parameters.size() && !improved; ++p) {
        for (Value &candidate : property::shrinkCandidates(parameters[p].type, values[p])) {
          if (++runs > MaxShrinkRuns) {
            break;
          }
          std::vector<Value> attempt = values;
          attempt[p] = std::move(candidate);
          const Trial shrunk = runner.run(parameters, attempt);
          if (shrunk.result == TrialResult::Failed) {
            values = std::move(attempt);
            report.reason = shrunk.reason;
            ++report.shrinkSteps;
            improved = true;
            break;
          }
        }
      }
    }
    report.counterexample = describeInputs(parameters, values);
    return report;
  }
  if (report.trials == 0) {
    report.reason = "no input satisfied the require(...) of " + test.fullPath + " in " +
                    std::to_string(maxDraws) + " draws";
    return report;
  }
  report.passed = true;
  return report;
}

ReplayReport replayOnVm(const Options &options,
                        const IrBackend &vmBackend,
                        const Program &program,
                        const Definition &definition,
                        const ReplayFill &fill,
                        size_t traceWindow) {
  ReplayReport report;
  bool returnsVoid = true;
  if (!property::resolveProperty(program, definition, report.parameters, returnsVoid, report.reason, true)) {
    return report;
  }
  report.values.clear();
  if (!fill(report.parameters, report.values, report.reason) || report.values.size() != report.parameters.size()) {
    if (report.reason.empty()) {
      report.reason = "the inputs do not fit the parameters of " + definition.fullPath;
    }
    return report;
  }
  std::string source;
  if (!readProgramText(options, source)) {
    report.reason = "cannot read " + options.inputPath;
    return report;
  }
  const int originalLines = static_cast<int>(std::count(source.begin(), source.end(), '\n')) + 1;
  source += property::generateEntrySource(definition, report.parameters, true);
  IrModule module;
  const std::string entryPath = property::entryPathFor(definition);
  if (!compileTestModule(options, vmBackend, entryPath, true, source, module, report.reason)) {
    return report;
  }
  std::vector<SlotSite> sites;
  if (!locateSlots(module, property::totalSlots(report.parameters), sites)) {
    report.reason = "the generated entry of " + definition.fullPath + " lost an input slot in lowering";
    return report;
  }
  std::vector<int64_t> slots;
  for (size_t i = 0; i < report.parameters.size(); ++i) {
    property::collectSlots(report.parameters[i].type, report.values[i], slots);
  }
  for (size_t i = 0; i < slots.size() && i < sites.size(); ++i) {
    module.functions[sites[i].function].instructions[sites[i].instruction].imm = static_cast<uint64_t>(slots[i]);
  }
  VmTestRunResult run;
  std::string faultText;
  {
    StderrCapture capture;
    run = runVmTrace(module, traceWindow, options.linkArgs);
    faultText = capture.finish();
  }
  report.instructions = run.steps;
  std::map<uint32_t, const IrInstructionSourceMapEntry *> positions;
  for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
    positions.emplace(entry.debugId, &entry);
  }
  for (const VmTraceStep &step : run.trace) {
    if (step.function >= module.functions.size() || step.instruction >= module.functions[step.function].instructions.size()) {
      continue;
    }
    const IrFunction &function = module.functions[step.function];
    const auto found = positions.find(function.instructions[step.instruction].debugId);
    ReplayStep place;
    if (found == positions.end()) {
      continue;
    }
    place.line = static_cast<int>(found->second->line);
    place.column = static_cast<int>(found->second->column);
    // The generated entry (appended to the program) is not part of the run the reader cares about.
    const std::string &unit = found->second->sourceUnit;
    std::error_code sameFile;
    if ((unit.empty() || std::filesystem::equivalent(unit, options.inputPath, sameFile)) && place.line > originalLines) {
      continue;
    }
    // Lowering inlines small functions into the entry: a step of the entry has no function of its own.
    place.function = function.name == entryPath ? std::string() : function.name;
    if (!report.trace.empty() && report.trace.back().function == place.function && report.trace.back().line == place.line &&
        report.trace.back().column == place.column) {
      continue;
    }
    report.trace.push_back(place);
  }
  if (!run.completed) {
    report.status = ReplayStatus::Failed;
    report.reason = run.error.empty() ? (faultText.empty() ? "the run stopped" : faultText) : run.error;
  } else if (run.exitCode != 0) {
    const std::string precondition = "requirement contract failed on " + definition.fullPath + ": ";
    const std::string clause = "requirement contract failed on " + definition.fullPath + "__require_clause_";
    if (faultText.rfind(precondition, 0) == 0 || faultText.rfind(clause, 0) == 0) {
      report.status = ReplayStatus::Discarded;
      report.reason = faultText;
    } else {
      report.status = ReplayStatus::Failed;
      report.reason = faultText.empty() ? "returned " + std::to_string(run.exitCode) : faultText;
    }
  } else {
    report.status = ReplayStatus::Passed;
  }
  return report;
}

} // namespace primec
