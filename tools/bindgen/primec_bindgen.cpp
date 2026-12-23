// primec-bindgen: reads a C header with libclang and prints the PrimeStruct `[extern]` declarations of it
// (docs/architecture/FfiPlan.md, section 5). `primec bind` forwards its arguments here.
#include "BindgenEffects.h"
#include "BindgenModel.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {

void usage() {
  std::cerr << "usage: primec-bindgen <header> [-o file] [--namespace name] [--lib name] "
               "[--include name]\n"
               "       [--prefix-strip prefix] [--handle Type:destroy_fn] [--pure fn] [--only fn]\n"
               "       [--effects fn:effect,effect] [--source file] [--infer-effects] "
               "[--verify-effects]\n"
               "       [--c++] [--instantiate ns::f<type>] [--std name] [-I dir] [-D macro]\n";
}

} // namespace

int main(int argc, char **argv) {
  using namespace primec_bindgen;
  BindgenOptions options;
  std::string outputPath;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto value = [&]() -> std::string {
      if (i + 1 >= argc) {
        std::cerr << "primec-bindgen: " << arg << " needs a value\n";
        usage();
        std::exit(2);
      }
      return argv[++i];
    };
    if (arg == "-o") {
      outputPath = value();
    } else if (arg == "--namespace") {
      options.namespaceName = value();
    } else if (arg == "--lib") {
      options.libName = value();
    } else if (arg == "--include") {
      options.includeName = value();
    } else if (arg == "--prefix-strip") {
      options.prefixStrip = value();
    } else if (arg == "--handle") {
      const std::string text = value();
      const size_t colon = text.find(':');
      if (colon == std::string::npos) {
        std::cerr << "primec-bindgen: --handle takes Type:destroy_function\n";
        return 2;
      }
      options.handles.emplace_back(text.substr(0, colon), text.substr(colon + 1));
    } else if (arg == "--pure") {
      options.pureNames.insert(value());
    } else if (arg == "--only") {
      options.onlyNames.insert(value());
    } else if (arg == "--effects") {
      const std::string text = value();
      const size_t colon = text.find(':');
      if (colon == std::string::npos) {
        std::cerr << "primec-bindgen: --effects takes fn:effect,effect\n";
        return 2;
      }
      options.effects[text.substr(0, colon)] = text.substr(colon + 1);
    } else if (arg == "--source") {
      options.sources.push_back(value());
    } else if (arg == "--infer-effects") {
      options.inferEffects = true;
    } else if (arg == "--verify-effects") {
      options.verifyEffects = true;
    } else if (arg == "--c++") {
      options.cpp = true;
    } else if (arg == "--instantiate") {
      options.instantiations.push_back(value());
    } else if (arg == "--std") {
      options.stdName = value();
    } else if (arg == "-I" || arg == "-D") {
      options.clangArgs.push_back(arg + value());
    } else if (arg.rfind("-I", 0) == 0 || arg.rfind("-D", 0) == 0) {
      options.clangArgs.push_back(arg);
    } else if (!arg.empty() && arg[0] == '-') {
      std::cerr << "primec-bindgen: unknown option " << arg << "\n";
      usage();
      return 2;
    } else if (options.header.empty()) {
      options.header = arg;
    } else {
      std::cerr << "primec-bindgen: more than one header\n";
      return 2;
    }
  }
  if (options.header.empty()) {
    usage();
    return 2;
  }
  const std::filesystem::path headerPath(options.header);
  if (options.includeName.empty()) {
    options.includeName = headerPath.filename().string();
  }
  if (options.namespaceName.empty()) {
    for (const char c : headerPath.stem().string()) {
      options.namespaceName += std::isalnum(static_cast<unsigned char>(c)) != 0 ? c : '_';
    }
  }
  BindgenModule module;
  std::string error;
  if (!extractModule(options, module, error)) {
    std::cerr << "primec-bindgen: " << error;
    return 1;
  }
  if (options.inferEffects || options.verifyEffects) {
    IrEffectReport report;
    if (!analyzeSourcesEffects(options, report, error) ||
        !applyAndVerifyEffects(options, module, report, error)) {
      std::cerr << "primec-bindgen: " << error;
      return 1;
    }
  }
  const std::string text = renderModule(options, module);
  if (outputPath.empty()) {
    std::cout << text;
  } else {
    std::ofstream out(outputPath, std::ios::binary);
    out << text;
    if (!out) {
      std::cerr << "primec-bindgen: cannot write " << outputPath << "\n";
      return 1;
    }
  }
  return 0;
}
