#include "primec/pipeline/BuildForeignHeaders.h"

#include "primec/support/ProcessRunner.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace primec {

std::vector<std::string> parseMakeDependencies(const std::string &text) {
  std::vector<std::string> paths;
  std::string current;
  bool afterTarget = false;
  auto flush = [&]() {
    if (!current.empty()) {
      paths.push_back(current);
      current.clear();
    }
  };
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '\\' && i + 1 < text.size()) {
      const char next = text[i + 1];
      if (next == '\n') {
        flush();
        ++i;
      } else if (next == '\r' || next == ' ') {
        if (next == ' ') {
          current.push_back(' ');
        }
        ++i;
      } else {
        current.push_back(c);
      }
      continue;
    }
    if (!afterTarget && c == ':' && (i + 1 >= text.size() || text[i + 1] == ' ' || text[i + 1] == '\n')) {
      // The target (`x.o`) is everything before the first colon that ends a word.
      current.clear();
      afterTarget = true;
      continue;
    }
    if (c == ' ' || c == '\n' || c == '\t') {
      flush();
      continue;
    }
    current.push_back(c);
  }
  flush();
  return paths;
}

std::vector<std::string> foreignHeaderDependencies(const BuildStep &step,
                                                   const std::string &projectDir,
                                                   const std::string &scratchFile) {
  if (step.foreignHeader.empty()) {
    return {};
  }
  auto absolute = [&](const std::string &path) {
    const std::filesystem::path given(path);
    return (given.is_absolute() ? given : std::filesystem::path(projectDir) / given)
        .lexically_normal()
        .string();
  };
  std::vector<std::string> command = {"clang++", "-MM", "-x", step.foreignCpp ? "c++-header" : "c-header"};
  if (!step.foreignStd.empty()) {
    command.push_back("-std=" + step.foreignStd);
  }
  for (const std::string &dir : step.foreignIncludeDirs) {
    command.push_back("-I" + absolute(dir));
  }
  command.push_back("-MF");
  command.push_back(scratchFile);
  command.push_back(absolute(step.foreignHeader));
  std::vector<std::string> found;
  if (systemProcessRunner().run(command) == 0) {
    std::ifstream list(scratchFile, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(list)), std::istreambuf_iterator<char>());
    for (const std::string &path : parseMakeDependencies(text)) {
      found.push_back(absolute(path));
    }
  }
  std::error_code removeError;
  std::filesystem::remove(scratchFile, removeError);
  if (found.empty()) {
    std::error_code ec;
    if (std::filesystem::is_regular_file(absolute(step.foreignHeader), ec)) {
      found.push_back(absolute(step.foreignHeader));
    }
  }
  return found;
}

} // namespace primec
