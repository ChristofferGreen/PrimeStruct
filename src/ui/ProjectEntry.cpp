#include "primec/ui/ProjectEntry.h"

#include "primec/ui/FolderTree.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

namespace primec::ui {

namespace {

constexpr size_t MaxScriptBytes = 262144;
const std::string SourceSuffix = ".prime";

bool endsWith(const std::string &text, const std::string &suffix) {
  return text.size() >= suffix.size() &&
         text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool plainRelativePath(const std::string &path) {
  if (path.empty() || path.front() == '/' || path.find('\\') != std::string::npos) {
    return false;
  }
  size_t start = 0;
  while (start <= path.size()) {
    const size_t end = path.find('/', start);
    const std::string part =
        path.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (part.empty() || part == "." || part == "..") {
      return false;
    }
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return true;
}

} // namespace

std::string firstNamedSource(const std::string &script) {
  size_t at = 0;
  while (at < script.size()) {
    if (script[at] != '"') {
      ++at;
      continue;
    }
    const size_t close = script.find('"', at + 1);
    if (close == std::string::npos) {
      break;
    }
    const std::string literal = script.substr(at + 1, close - at - 1);
    at = close + 1;
    if (endsWith(literal, SourceSuffix) && literal != "make.prime" &&
        !endsWith(literal, "/make.prime") && plainRelativePath(literal)) {
      return literal;
    }
  }
  return std::string();
}

std::string projectEntry(const std::string &folder) {
  if (isFilePath(folder + "/main.prime")) {
    return "main.prime";
  }
  const std::string makePath = folder + "/make.prime";
  if (isFilePath(makePath)) {
    std::ifstream in(makePath, std::ios::binary);
    std::string script(MaxScriptBytes, '\0');
    in.read(script.data(), static_cast<std::streamsize>(script.size()));
    script.resize(static_cast<size_t>(in.gcount()));
    const std::string named = firstNamedSource(script);
    if (!named.empty() && isFilePath(folder + "/" + named)) {
      return named;
    }
  }
  std::vector<FolderEntry> entries;
  std::string first;
  if (listFolder(folder, entries)) {
    for (const FolderEntry &entry : entries) {
      if (!entry.folder && entry.name != "make.prime" && endsWith(entry.name, SourceSuffix) &&
          (first.empty() || entry.name < first)) {
        first = entry.name;
      }
    }
  }
  return first;
}

std::string readTextFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::string();
  }
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

bool writeTextFile(const std::string &path, const std::string &text) {
  const std::filesystem::path target(path);
  std::error_code error;
  if (target.has_parent_path()) {
    std::filesystem::create_directories(target.parent_path(), error);
    if (error) {
      return false;
    }
  }
  std::ofstream file(target, std::ios::binary | std::ios::trunc);
  file.write(text.data(), static_cast<std::streamsize>(text.size()));
  return static_cast<bool>(file);
}

} // namespace primec::ui
