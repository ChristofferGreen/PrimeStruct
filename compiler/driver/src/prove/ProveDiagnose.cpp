#include "ProveDiagnose.h"

#include "ProveModel.h"
#include "../PropertyTest.h"
#include "../PropertyValue.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <sstream>

namespace primec::prove {

namespace {

using property::PropertyParameter;
using property::PropertyType;
using property::TypeKind;
using property::Value;

// The last steps of the VM run a diagnostic lists, and the instructions its trace window keeps (several instructions
// make one source position, so the window is wider than the list).
constexpr size_t TraceListLimit = 24;
constexpr size_t TraceWindow = 512;
constexpr size_t HotspotLimit = 5;
// The elements of a sequence a diagnostic writes out.
constexpr size_t SequenceListLimit = 16;

std::string quote(const std::string &text) {
  std::string out = "\"";
  for (const char c : text) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (static_cast<unsigned char>(c) < 0x20) {
        out += "?";
      } else {
        out += c;
      }
    }
  }
  return out + "\"";
}

std::string hex(uint64_t bits, int width) {
  static const char *Digits = "0123456789abcdef";
  const int nibbles = width <= 0 ? 16 : (width + 3) / 4;
  std::string text;
  for (int i = nibbles - 1; i >= 0; --i) {
    text += Digits[(bits >> (4 * i)) & 0xf];
  }
  return "0x" + text;
}

void collectTermSymbols(const ProveTerm &term, std::set<std::string> &out) {
  if (!term.parts.empty()) {
    for (const ProveTerm &part : term.parts) {
      collectTermSymbols(part, out);
    }
    return;
  }
  if (!term.len.empty()) {
    out.insert(term.len);
  }
  if (!term.term.empty()) {
    out.insert(term.term);
  }
}

std::string relevantModelProblem(const Model &model,
                                 const ProveScript &script,
                                 const std::vector<const ProveSymbol *> &loopSymbols) {
  if (model.problems.empty()) {
    return std::string();
  }
  std::set<std::string> needed;
  for (const ProveParameter &param : script.parameters) {
    collectTermSymbols(param.term, needed);
  }
  for (const ProveSymbol *symbol : loopSymbols) {
    needed.insert(symbol->name);
  }
  for (const std::string &name : needed) {
    const auto found = model.problems.find(name);
    if (found != model.problems.end()) {
      return found->second;
    }
  }
  return std::string();
}

const ModelValue *lookup(const Model &model, const std::string &name) {
  const auto found = model.values.find(name);
  return found == model.values.end() ? nullptr : &found->second;
}

// ---- the model as the values of the replay --------------------------------------------------------------------

bool scalarValue(const PropertyType &type, uint64_t bits, int width, Value &out, std::string &error) {
  out = Value{};
  switch (type.kind) {
  case TypeKind::Bool:
    out.number = bits != 0 ? 1 : 0;
    return true;
  case TypeKind::Enum:
    if (bits >= type.entries.size()) {
      error = "the model gives " + std::to_string(bits) + " for an enum of " + std::to_string(type.entries.size()) + " entries";
      return false;
    }
    out.number = static_cast<int64_t>(bits);
    return true;
  case TypeKind::Integer: {
    int64_t number = 0;
    if (type.minimum < 0) {
      number = signedValue(bits, width);
    } else if (bits > static_cast<uint64_t>(INT64_MAX)) {
      error = "the model gives " + std::to_string(bits) + ", which a replay slot cannot hold";
      return false;
    } else {
      number = static_cast<int64_t>(bits);
    }
    if (number < type.minimum || number > type.maximum) {
      error = "the model gives " + std::to_string(number) + " for a " + type.spelling;
      return false;
    }
    out.number = number;
    return true;
  }
  default:
    error = "a parameter of type " + type.spelling + " is not a scalar";
    return false;
  }
}

bool fillValue(const PropertyType &type, const ProveTerm &term, const Model &model, Value &out, std::string &error) {
  switch (type.kind) {
  case TypeKind::Struct: {
    if (term.parts.size() != type.fields.size()) {
      error = "the fields of " + type.spelling + " do not match its verification condition";
      return false;
    }
    out = Value{};
    for (size_t i = 0; i < type.fields.size(); ++i) {
      Value part;
      if (!fillValue(*type.fields[i].second, term.parts[i], model, part, error)) {
        return false;
      }
      out.parts.push_back(std::move(part));
    }
    return true;
  }
  case TypeKind::Vector:
  case TypeKind::Array: {
    const ModelValue *length = lookup(model, term.len);
    const int64_t count = length == nullptr ? 0 : signedValue(length->bits, length->width);
    if (count < 0 || count > type.maxLength) {
      error = "the model has a sequence of " + std::to_string(count) + " elements; a replay takes at most " +
              std::to_string(type.maxLength);
      return false;
    }
    const ModelValue *array = lookup(model, term.term);
    out = Value{};
    out.number = count;
    for (int i = 0; i < type.maxLength; ++i) {
      uint64_t bits = array == nullptr ? 0 : array->fallback;
      if (array != nullptr) {
        const auto entry = array->entries.find(static_cast<uint64_t>(i));
        if (entry != array->entries.end()) {
          bits = entry->second;
        }
      }
      Value element;
      if (i < count) {
        if (!scalarValue(*type.element, bits, array == nullptr ? 32 : array->elemWidth, element, error)) {
          return false;
        }
      } else {
        element = property::defaultValue(*type.element);
      }
      out.parts.push_back(std::move(element));
    }
    return true;
  }
  default: {
    const ModelValue *scalar = lookup(model, term.term);
    return scalarValue(type, scalar == nullptr ? 0 : scalar->bits, scalar == nullptr ? 32 : scalar->width, out, error);
  }
  }
}

// ---- JSON -------------------------------------------------------------------------------------------------------

std::string typedJson(const PropertyType &type, const Value &value) {
  switch (type.kind) {
  case TypeKind::Bool:
    return value.number != 0 ? "true" : "false";
  case TypeKind::Enum:
    return quote(static_cast<size_t>(value.number) < type.entries.size() ? type.entries[static_cast<size_t>(value.number)]
                                                                         : std::to_string(value.number));
  case TypeKind::Struct: {
    std::string text = "{";
    for (size_t i = 0; i < type.fields.size() && i < value.parts.size(); ++i) {
      text += (i == 0 ? "" : ",") + quote(type.fields[i].first) + ":" + typedJson(*type.fields[i].second, value.parts[i]);
    }
    return text + "}";
  }
  case TypeKind::Vector:
  case TypeKind::Array: {
    std::string text = "[";
    for (int64_t i = 0; i < value.number && static_cast<size_t>(i) < value.parts.size(); ++i) {
      text += (i == 0 ? "" : ",") + typedJson(*type.element, value.parts[static_cast<size_t>(i)]);
    }
    return text + "]";
  }
  default:
    return std::to_string(value.number);
  }
}

// A value the model gives without the types of the program: a number (two's complement, signed), a bool by its sort.
std::string rawScalarJson(const ModelValue *value, const std::string &sort) {
  if (value == nullptr) {
    return "0";
  }
  if (sort == "Bool" || value->isBool) {
    return value->bits != 0 ? "true" : "false";
  }
  return std::to_string(signedValue(value->bits, value->width));
}

std::string rawTermJson(const ProveTerm &term, const Model &model, const std::map<std::string, ProveSymbol> &symbols) {
  if (!term.parts.empty()) {
    std::string text = "[";
    for (size_t i = 0; i < term.parts.size(); ++i) {
      text += (i == 0 ? "" : ",") + rawTermJson(term.parts[i], model, symbols);
    }
    return text + "]";
  }
  if (!term.len.empty()) {
    const ModelValue *length = lookup(model, term.len);
    const ModelValue *array = lookup(model, term.term);
    const int64_t count = length == nullptr ? 0 : signedValue(length->bits, length->width);
    std::string text = "{\"length\":" + std::to_string(count) + ",\"elements\":[";
    for (int64_t i = 0; i < count && static_cast<size_t>(i) < SequenceListLimit; ++i) {
      uint64_t bits = array == nullptr ? 0 : array->fallback;
      if (array != nullptr && array->entries.count(static_cast<uint64_t>(i)) != 0) {
        bits = array->entries.at(static_cast<uint64_t>(i));
      }
      text += (i == 0 ? "" : ",") + std::to_string(signedValue(bits, array == nullptr ? 32 : array->elemWidth));
    }
    return text + "]}";
  }
  const auto symbol = symbols.find(term.term);
  return rawScalarJson(lookup(model, term.term), symbol == symbols.end() ? std::string() : symbol->second.sort);
}

std::string stateJson(const ProveSymbol &symbol, const Model &model) {
  const ModelValue *value = lookup(model, symbol.name);
  std::string text = "{\"name\":" + quote(symbol.source) + ",\"symbol\":" + quote(symbol.name) + ",\"value\":";
  if (value != nullptr && value->kind == ModelValue::Kind::Array) {
    text += "{\"default\":" + std::to_string(signedValue(value->fallback, value->elemWidth)) + ",\"stores\":{";
    bool first = true;
    for (const auto &entry : value->entries) {
      text += (first ? "" : ",") + quote(std::to_string(entry.first)) + ":" +
              std::to_string(signedValue(entry.second, value->elemWidth));
      first = false;
    }
    return text + "}}}";
  }
  text += rawScalarJson(value, symbol.sort);
  if (value != nullptr && !value->isBool && value->width > 0) {
    text += ",\"bits\":" + quote(hex(value->bits, value->width));
  }
  return text + "}";
}

std::string obligationJson(const ProveScript &script, const ProveObligation &obligation) {
  return "\"function\":" + quote(script.path) + ",\"obligation\":{\"number\":" + std::to_string(obligation.number) +
         ",\"kind\":" + quote(obligation.kind) + ",\"description\":" + quote(obligation.description) + "}";
}

std::string traceJson(const ReplayReport &report) {
  std::string text = "{\"status\":";
  switch (report.status) {
  case ReplayStatus::Failed:
    text += "\"failed\"";
    break;
  case ReplayStatus::Passed:
    text += "\"passed\"";
    break;
  case ReplayStatus::Discarded:
    text += "\"precondition_not_met\"";
    break;
  default:
    text += "\"not_run\"";
  }
  text += ",\"message\":" + quote(report.reason) + ",\"instructions\":" + std::to_string(report.instructions) +
          ",\"trace\":[";
  const size_t begin = report.trace.size() > TraceListLimit ? report.trace.size() - TraceListLimit : 0;
  for (size_t i = begin; i < report.trace.size(); ++i) {
    text += (i == begin ? "" : ",") + std::string("{") +
            (report.trace[i].function.empty() ? std::string() : "\"function\":" + quote(report.trace[i].function) + ",") +
            "\"line\":" + std::to_string(report.trace[i].line) + ",\"column\":" + std::to_string(report.trace[i].column) + "}";
  }
  return text + "],\"trace_truncated\":" + (begin > 0 || report.instructions > TraceWindow ? "true" : "false") + "}";
}

std::string inputsText(const std::vector<PropertyParameter> &parameters, const std::vector<Value> &values) {
  std::string text;
  for (size_t i = 0; i < parameters.size() && i < values.size(); ++i) {
    text += (i == 0 ? "" : ", ") + parameters[i].name + " = " + property::renderValue(parameters[i].type, values[i]);
  }
  return text;
}

bool askSolver(const DiagnoseRequest &request, bool wantModel, std::string &output) {
  const std::string script = buildDiagnosisScript(request.script->text, request.obligation->number, wantModel);
  std::string error;
  return runSolver(*request.solver, script, output, error);
}

} // namespace

bool diagnoseObligation(const DiagnoseRequest &request, Diagnosis &out) {
  const ProveScript &script = *request.script;
  const ProveObligation &obligation = *request.obligation;
  if (obligation.number <= 0) {
    return false;
  }
  const std::string head = "{\"class\":";
  if (request.answer == "unknown") {
    std::string output;
    if (!askSolver(request, false, output)) {
      return false;
    }
    const std::string reason = parseReasonUnknown(output);
    const std::string diagnosisScript = buildDiagnosisScript(script.text, obligation.number, false);
    std::vector<Hotspot> hotspots = findHotspots(diagnosisScript, 1000);
    // The terms of the failed check come first: they are what this answer was about.
    const size_t checkAt = diagnosisScript.rfind("; obligation ");
    const std::vector<Hotspot> inCheck =
        checkAt == std::string::npos ? std::vector<Hotspot>() : findHotspots(diagnosisScript.substr(checkAt), 1000);
    for (Hotspot &hotspot : hotspots) {
      hotspot.inCheck = std::any_of(inCheck.begin(), inCheck.end(), [&](const Hotspot &h) { return h.term == hotspot.term; });
    }
    std::stable_sort(hotspots.begin(), hotspots.end(), [](const Hotspot &a, const Hotspot &b) { return a.inCheck && !b.inCheck; });
    if (hotspots.size() > HotspotLimit) {
      hotspots.resize(HotspotLimit);
    }
    const bool budget = reason.find("resource") != std::string::npos || reason.find("canceled") != std::string::npos ||
                        reason.find("timeout") != std::string::npos || reason.find("max") != std::string::npos;
    std::string hot = "[";
    for (size_t i = 0; i < hotspots.size(); ++i) {
      hot += (i == 0 ? "" : ",") + std::string("{\"kind\":") + quote(hotspots[i].kind) + ",\"term\":" + quote(hotspots[i].term) +
             ",\"count\":" + std::to_string(hotspots[i].count) +
             ",\"in_check\":" + (hotspots[i].inCheck ? "true" : "false") + "}";
    }
    hot += "]";
    out.diagnosisClass = "solver_timeout";
    out.message = "solver_timeout: " + obligation.description + " was not decided" +
                  (reason.empty() ? std::string() : " (" + reason + ")");
    out.proofJson = head + "\"solver_timeout\"," + obligationJson(script, obligation) +
                    ",\"rlimit\":" + std::to_string(request.options->proveRlimit) + ",\"reason\":" + quote(reason) +
                    ",\"budget_exhausted\":" + (budget ? "true" : "false") + ",\"hotspots\":" + hot +
                    ",\"hint\":" + quote("raise --prove-rlimit, or move the quantified or non-linear term into a helper function with its own ensure") + "}";
    out.notes = {"class: solver_timeout", "rlimit: " + std::to_string(request.options->proveRlimit)};
    if (!reason.empty()) {
      out.notes.push_back("reason: " + reason);
    }
    for (const Hotspot &hotspot : hotspots) {
      out.notes.push_back("hotspot: " + hotspot.kind + " " + hotspot.term);
    }
    return true;
  }

  std::string output;
  if (!askSolver(request, true, output)) {
    return false;
  }
  const Model model = parseModel(output);
  if (!model.found) {
    return false;
  }
  std::map<std::string, ProveSymbol> symbols;
  for (const ProveSymbol &symbol : script.symbols) {
    symbols[symbol.name] = symbol;
  }
  std::set<std::string> involved(obligation.goalSymbols.begin(), obligation.goalSymbols.end());
  involved.insert(obligation.contextSymbols.begin(), obligation.contextSymbols.end());
  std::vector<const ProveSymbol *> loopSymbols;
  std::set<std::string> callees;
  for (const std::string &name : involved) {
    const auto found = symbols.find(name);
    if (found == symbols.end()) {
      continue;
    }
    if (found->second.role == "local") {
      loopSymbols.push_back(&found->second);
    } else if (found->second.role == "callee_result") {
      callees.insert(found->second.source);
    }
  }

  // Replay the parameters of the model on the VM.
  ReplayReport replay;
  const Definition *definition = nullptr;
  for (const Definition &candidate : request.program->definitions) {
    if (candidate.fullPath == script.path) {
      definition = &candidate;
      break;
    }
  }
  if (definition == nullptr || request.vmBackend == nullptr) {
    replay.reason = "the VM is not available";
  } else {
    const ReplayFill fill = [&](const std::vector<PropertyParameter> &parameters, std::vector<Value> &values,
                                std::string &error) {
      if (parameters.size() != script.parameters.size()) {
        error = "the parameters of " + script.path + " do not match its verification condition";
        return false;
      }
      for (size_t i = 0; i < parameters.size(); ++i) {
        Value value;
        if (!fillValue(parameters[i].type, script.parameters[i].term, model, value, error)) {
          return false;
        }
        values.push_back(std::move(value));
      }
      return true;
    };
    replay = replayOnVm(*request.options, *request.vmBackend, *request.program, *definition, fill, TraceWindow);
  }

  std::string inputs = "[";
  for (size_t i = 0; i < script.parameters.size(); ++i) {
    std::string value;
    if (i < replay.parameters.size() && i < replay.values.size()) {
      value = typedJson(replay.parameters[i].type, replay.values[i]);
    } else {
      value = rawTermJson(script.parameters[i].term, model, symbols);
    }
    inputs += (i == 0 ? "" : ",") + std::string("{\"name\":") + quote(script.parameters[i].name) + ",\"type\":" +
              quote(i < replay.parameters.size() ? replay.parameters[i].type.spelling : std::string()) +
              ",\"value\":" + value + "}";
  }
  inputs += "]";
  const std::string inputText = inputsText(replay.parameters, replay.values);
  // A constant of the model that was not read is not guessed: it counts as 0 and the diagnostic says so.
  // Only report symbols the diagnosis actually reads; z3 echoes script `define-fun` abbreviations (pc, c, etc.) verbatim.
  const std::string firstProblem = relevantModelProblem(model, script, loopSymbols);
  const std::string modelProblem =
      firstProblem.empty() ? std::string() : ",\"model_problem\":" + quote(firstProblem);
  const std::string vm = traceJson(replay);

  if (replay.status == ReplayStatus::Failed) {
    out.diagnosisClass = "counterexample_confirmed";
    out.message = "counterexample_confirmed: " + obligation.description + " fails for " + inputText + " (VM: " + replay.reason + ")";
    out.proofJson = head + "\"counterexample_confirmed\"," + obligationJson(script, obligation) +
                    ",\"vm_verified\":true,\"inputs\":" + inputs + ",\"vm\":" + vm + modelProblem +
                    ",\"hint\":" + quote("the function fails on these inputs: fix the code or weaken the require") + "}";
    out.notes = {"class: counterexample_confirmed", "inputs: " + inputText, "vm: " + replay.reason};
    return true;
  }
  const std::string replayNote = replay.status == ReplayStatus::NotRun ? "not replayed: " + replay.reason
                                 : replay.status == ReplayStatus::Discarded ? "the inputs of the model fail the require of the function"
                                                                            : "the VM ran the inputs without a failure";
  if (!callees.empty()) {
    const std::string callee = *callees.begin();
    std::string names = "[";
    for (const std::string &name : callees) {
      names += (names.size() == 1 ? "" : ",") + quote(name);
    }
    names += "]";
    out.diagnosisClass = "callee_contract_insufficient";
    out.message = "callee_contract_insufficient: " + obligation.description + " depends on the result of " + callee +
                  ", whose ensure leaves it free";
    out.proofJson = head + "\"callee_contract_insufficient\"," + obligationJson(script, obligation) +
                    ",\"vm_verified\":false,\"callee\":" + quote(callee) + ",\"callees\":" + names +
                    ",\"missing_ensure\":" + quote(obligation.description) + ",\"inputs\":" + inputs +
                    ",\"vm\":" + vm + modelProblem +
                    ",\"hint\":" + quote("add an ensure to " + callee + " that gives the caller what " + obligation.description + " needs") +
                    "}";
    out.notes = {"class: callee_contract_insufficient", "callee: " + callee,
                 "needs: an ensure of " + callee + " that gives " + obligation.description, "vm: " + replayNote};
    return true;
  }
  if (!loopSymbols.empty()) {
    std::set<std::string> goalLocals;
    std::set<std::string> goalNames(obligation.goalSymbols.begin(), obligation.goalSymbols.end());
    for (const ProveSymbol *symbol : loopSymbols) {
      if (goalNames.count(symbol->name) != 0) {
        goalLocals.insert(symbol->source);
      }
    }
    if (goalLocals.empty()) {
      for (const ProveSymbol *symbol : loopSymbols) {
        goalLocals.insert(symbol->source);
      }
    }
    std::string state = "[";
    for (size_t i = 0; i < loopSymbols.size(); ++i) {
      state += (i == 0 ? "" : ",") + stateJson(*loopSymbols[i], model);
    }
    state += "]";
    std::string locals = "[";
    std::string localsText;
    for (const std::string &name : goalLocals) {
      locals += (locals.size() == 1 ? "" : ",") + quote(name);
      localsText += (localsText.empty() ? "" : ", ") + name;
    }
    locals += "]";
    out.diagnosisClass = "invariant_too_weak";
    out.message = "invariant_too_weak: " + obligation.description + " does not follow from the loop invariants (free: " +
                  localsText + ")";
    out.proofJson = head + "\"invariant_too_weak\"," + obligationJson(script, obligation) +
                    ",\"vm_verified\":false,\"state\":" + state + ",\"unconstrained_locals\":" + locals +
                    ",\"inputs\":" + inputs + ",\"vm\":" + vm + modelProblem + ",\"hint\":" +
                    quote(std::string("add or strengthen an invariant of the loop so that it, with the loop condition, implies the failed condition") +
                          (replay.status == ReplayStatus::NotRun ? "; the VM did not run the inputs of the model, so a real defect is not ruled out" : "")) +
                    "}";
    out.notes = {"class: invariant_too_weak", "unconstrained locals: " + localsText, "vm: " + replayNote};
    return true;
  }
  // An entry state the VM did not fault on: it cannot check this kind of obligation (an invariant), or could not run the inputs.
  out.diagnosisClass = "counterexample_confirmed";
  out.message = "counterexample_confirmed: " + obligation.description + " fails for " +
                (inputText.empty() ? "the inputs of the model" : inputText) + " (not confirmed on the VM: " + replayNote + ")";
  out.proofJson = head + "\"counterexample_confirmed\"," + obligationJson(script, obligation) +
                  ",\"vm_verified\":false,\"inputs\":" + inputs + ",\"vm\":" + vm + modelProblem + ",\"hint\":" +
                  quote("the model meets the preconditions and breaks the obligation, but the VM did not fail on it: " + replayNote) + "}";
  out.notes = {"class: counterexample_confirmed", "inputs: " + inputText, "vm: " + replayNote};
  return true;
}

} // namespace primec::prove
