#include "primec/pipeline/DefinitionDump.h"

#include "primec/ast/AstPrinter.h"
#include "primec/ir/IrModulePrinter.h"
#include "primec/pipeline/ProgramOutline.h"

#include <algorithm>
#include <unordered_set>

namespace primec {

namespace {

bool isClosure(const Definition &definition) {
  return definition.fullPath.find("__lambda") != std::string::npos;
}

bool isNamespace(const Definition &definition) {
  for (const Transform &transform : definition.transforms) {
    if (transform.name == "namespace") {
      return true;
    }
  }
  return false;
}

bool isBeneath(const std::string &fullPath, const std::string &path) {
  return fullPath.size() > path.size() + 1 && fullPath.compare(0, path.size(), path) == 0 &&
         fullPath[path.size()] == '/';
}

} // namespace

bool selectDumpDefinitions(const Program &program,
                           const std::string &path,
                           int instance,
                           DefinitionSelection &selection,
                           std::string &error) {
  selection = DefinitionSelection{};
  std::vector<std::string> instances;
  bool exact = false;
  std::vector<std::string> beneath;
  for (const Definition &definition : program.definitions) {
    if (isClosure(definition)) {
      continue;
    }
    const std::string reported = outlineDefinitionPath(definition.fullPath);
    if (definition.fullPath == path) {
      exact = !isNamespace(definition);
    } else if (reported == path) {
      instances.push_back(definition.fullPath);
    } else if (isBeneath(reported, path)) {
      beneath.push_back(definition.fullPath);
    }
  }
  std::sort(instances.begin(), instances.end());
  if (exact) {
    if (instance >= 0) {
      error = "--dump-instance: " + path + " is not a template";
      return false;
    }
    selection.fullPaths.push_back(path);
    return true;
  }
  if (!instances.empty()) {
    const int chosen = instance < 0 ? 0 : instance;
    if (static_cast<size_t>(chosen) >= instances.size()) {
      error = "--dump-instance " + std::to_string(chosen) + ": " + path + " has " +
              std::to_string(instances.size()) + " instance" + (instances.size() == 1 ? "" : "s") +
              " (numbered from 0)";
      return false;
    }
    selection.fullPaths.push_back(instances[static_cast<size_t>(chosen)]);
    selection.instanceNote = "instance " + std::to_string(chosen) + " of " +
                             std::to_string(instances.size()) + ": " +
                             instances[static_cast<size_t>(chosen)];
    return true;
  }
  if (instance >= 0) {
    error = "--dump-instance: " + path + " is not a template that something instantiates";
    return false;
  }
  if (!beneath.empty()) {
    selection.fullPaths = beneath;
    return true;
  }
  error = "--dump-definition: no definition at " + path +
          " (a template that nothing instantiates has no instance to dump)";
  return false;
}

std::string printSelectedDefinitions(const Program &program, const DefinitionSelection &selection) {
  const std::unordered_set<std::string> chosen(selection.fullPaths.begin(),
                                               selection.fullPaths.end());
  Program shown;
  for (const Definition &definition : program.definitions) {
    if (chosen.count(definition.fullPath) != 0) {
      shown.definitions.push_back(definition);
    }
  }
  AstPrinter printer;
  std::string text;
  if (!selection.instanceNote.empty()) {
    text = selection.instanceNote + "\n";
  }
  return text + printer.print(shown);
}

bool formatSelectedFunctions(const IrModule &module,
                             const DefinitionSelection &selection,
                             const std::string &path,
                             std::string &text,
                             std::string &error) {
  text = selection.instanceNote.empty() ? std::string() : selection.instanceNote + "\n";
  bool found = false;
  for (const std::string &fullPath : selection.fullPaths) {
    for (size_t index = 0; index < module.functions.size(); ++index) {
      if (module.functions[index].name == fullPath) {
        text += formatIrFunction(module, index);
        found = true;
      }
    }
  }
  if (!found) {
    error = "--dump-definition: " + path +
            " has no lowered function (the entry point does not reach it, or it is inlined at "
            "every call)";
  }
  return found;
}

} // namespace primec
