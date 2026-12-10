#include "primec/frontend/SourceOverrides.h"

#include <filesystem>
#include <system_error>
#include <utility>

namespace primec {
namespace {

thread_local const ScopedSourceOverrides *activeOverrides = nullptr;

} // namespace

std::string sourceOverrideKey(const std::string &path) {
  std::error_code ec;
  std::filesystem::path absolute = std::filesystem::absolute(path, ec);
  if (ec) {
    absolute = path;
  }
  return absolute.lexically_normal().generic_string();
}

ScopedSourceOverrides::ScopedSourceOverrides(std::map<std::string, std::string> texts)
    : texts_(std::move(texts)), previous_(activeOverrides) {
  activeOverrides = this;
}

ScopedSourceOverrides::~ScopedSourceOverrides() {
  activeOverrides = previous_;
}

const std::string *ScopedSourceOverrides::find(const std::string &key) const {
  const auto found = texts_.find(key);
  return found == texts_.end() ? nullptr : &found->second;
}

bool lookupSourceOverride(const std::string &path, std::string &out) {
  if (activeOverrides == nullptr) {
    return false;
  }
  const std::string *text = activeOverrides->find(sourceOverrideKey(path));
  if (text == nullptr) {
    return false;
  }
  out = *text;
  return true;
}

} // namespace primec
