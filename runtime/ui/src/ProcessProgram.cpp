// Where the programs a UI backend starts live (runtime/ui/include/primec/ui/ProcessProgram.h).

#include "primec/ui/ProcessProgram.h"

#include <dlfcn.h>
#include <filesystem>
#include <system_error>

namespace primec::ui {

namespace {

namespace fs = std::filesystem;

// The folder of the library or program this code is in (a bundle's Contents/MacOS); empty when unknown.
fs::path hostFolder() {
  Dl_info info{};
  if (dladdr(reinterpret_cast<void *>(&locateProgram), &info) == 0 || info.dli_fname == nullptr) {
    return {};
  }
  return fs::path(info.dli_fname).parent_path();
}

bool isExecutableFile(const fs::path &path) {
  std::error_code ignored;
  return fs::is_regular_file(path, ignored);
}

} // namespace

std::string locateProgram(std::string_view program) {
  if (program.empty()) {
    return {};
  }
  if (program.find('/') != std::string_view::npos) {
    return std::string(program);
  }
  const fs::path folder = hostFolder();
  if (!folder.empty() && isExecutableFile(folder / program)) {
    return (folder / program).string();
  }
#ifdef PRIMESTRUCT_PROCESS_BUILD_DIR
  if (isExecutableFile(fs::path(PRIMESTRUCT_PROCESS_BUILD_DIR) / program)) {
    return (fs::path(PRIMESTRUCT_PROCESS_BUILD_DIR) / program).string();
  }
#endif
  return {};
}

std::string bundledStdlibFolder() {
  const fs::path folder = hostFolder();
  if (folder.empty()) {
    return {};
  }
  const fs::path bundled = folder.parent_path() / "Resources" / "stdlib";
  std::error_code ignored;
  return fs::is_directory(bundled, ignored) ? bundled.string() : std::string();
}

} // namespace primec::ui
