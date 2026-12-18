#include "primec/pipeline/LibraryLink.h"

#include "primec/frontend/ExpandedSource.h"
#include "primec/ir/IrLinker.h"
#include "primec/pipeline/BuildRunner.h"
#include "primec/pipeline/LibraryBuild.h"
#include "primec/support/CompilerSourceId.h"
#include "LibraryOwnership.h"

#include <algorithm>
#include <map>
#include <unordered_set>

namespace primec {

bool loadLibraries(const std::vector<std::string> &paths,
                   std::vector<LoadedLibrary> &out,
                   std::string &error) {
  out.clear();
  if (paths.empty()) {
    return true;
  }
  LibraryArchiveExpectations expected;
  expected.compilerBuildId = compilerSourceBuildId();
  for (const std::string &path : paths) {
    LoadedLibrary library;
    library.path = path;
    std::string readError;
    if (!readLibraryArchiveFile(path, expected, library.content, readError)) {
      error = "cannot use library " + path + ": " + readError;
      return false;
    }
    out.push_back(std::move(library));
  }
  std::sort(out.begin(), out.end(), [](const LoadedLibrary &left, const LoadedLibrary &right) {
    return left.content.manifest.name < right.content.manifest.name;
  });
  std::map<std::string, const LoadedLibrary *> byName;
  for (const LoadedLibrary &library : out) {
    if (!byName.emplace(library.content.manifest.name, &library).second) {
      error = "library " + library.content.manifest.name + " is supplied twice";
      return false;
    }
  }
  if (!checkLibraryRootsDisjoint(libraryRootOwners(out), error)) {
    return false;
  }
  for (const LoadedLibrary &library : out) {
    for (const LibraryManifestDependency &dependency : library.content.manifest.libraries) {
      const auto found = byName.find(dependency.name);
      if (found == byName.end()) {
        error = "library " + library.content.manifest.name + " needs library " + dependency.name;
        return false;
      }
      if (found->second->content.manifest.interfaceHash != dependency.interfaceHash) {
        error = "library " + dependency.name + " changed since library " +
                library.content.manifest.name + " was compiled; rebuild";
        return false;
      }
    }
  }
  return true;
}

std::vector<std::string> libraryForeignLinkArgs(const std::vector<LoadedLibrary> &libraries) {
  std::vector<std::string> args;
  for (const LoadedLibrary &library : libraries) {
    for (const std::string &arg : library.content.foreignLinkArgs) {
      if (std::find(args.begin(), args.end(), arg) == args.end()) {
        args.push_back(arg);
      }
    }
  }
  return args;
}

std::vector<LibraryInterfaceUnit>
libraryInterfaceUnits(const std::vector<LoadedLibrary> &libraries) {
  std::vector<LibraryInterfaceUnit> units;
  units.reserve(libraries.size());
  for (const LoadedLibrary &library : libraries) {
    LibraryInterfaceUnit unit;
    unit.name = library.content.manifest.name;
    unit.displayPath = library.path;
    unit.interfaceHash = library.content.manifest.interfaceHash;
    unit.roots = library.content.manifest.roots;
    unit.text = library.content.interfaceText;
    units.push_back(std::move(unit));
  }
  return units;
}

std::vector<LibraryManifestDependency> importedLibraries(const ExpandedSource &source) {
  std::vector<LibraryManifestDependency> libraries;
  for (const SourceUnit &unit : source.units) {
    if (unit.kind != SourceUnitKind::Library) {
      continue;
    }
    const size_t colon = unit.moduleKey.rfind(':');
    if (colon == std::string::npos) {
      continue;
    }
    libraries.push_back({unit.moduleKey.substr(0, colon), unit.moduleKey.substr(colon + 1)});
  }
  std::sort(libraries.begin(),
            libraries.end(),
            [](const LibraryManifestDependency &left, const LibraryManifestDependency &right) {
              return left.name < right.name;
            });
  return libraries;
}

bool linkProgramLibraries(IrModule &module,
                          const Options &options,
                          const ExpandedSource *source,
                          std::string &error) {
  if (options.libraryPaths.empty()) {
    return true;
  }
  std::vector<LoadedLibrary> libraries;
  if (!loadLibraries(options.libraryPaths, libraries, error)) {
    return false;
  }
  if (source != nullptr) {
    for (const LibraryManifestDependency &compiledAgainst : importedLibraries(*source)) {
      const auto library =
          std::find_if(libraries.begin(), libraries.end(), [&](const LoadedLibrary &candidate) {
            return candidate.content.manifest.name == compiledAgainst.name;
          });
      if (library == libraries.end() ||
          library->content.manifest.interfaceHash != compiledAgainst.interfaceHash) {
        error =
            "library " + compiledAgainst.name + " changed since this program was compiled; rebuild";
        return false;
      }
    }
  }
  // Only the functions the program reaches are merged: a library carries every function of its archive, and a program
  // that calls one of them has no use for the rest.
  std::vector<const IrModule *> codes;
  for (const LoadedLibrary &library : libraries) {
    codes.push_back(&library.content.code);
  }
  const std::unordered_set<std::string> reached = reachableLibraryFunctionNames(module, codes);
  for (const LoadedLibrary &library : libraries) {
    // The stdlib routines a library's code reached are the same source in the program and in every library; the
    // stdlib definitions a library owns are not read by the program, so they do not meet a copy.
    IrLinkOptions linkOptions;
    linkOptions.sharedRoots.push_back("/std");
    linkOptions.onlyFunctions = &reached;
    std::string linkError;
    if (!linkIrModule(module, library.content.code, linkError, &linkOptions)) {
      error = "cannot link library " + library.content.manifest.name + ": " + linkError;
      return false;
    }
  }
  return checkIrImportsResolved(module, error);
}

} // namespace primec
