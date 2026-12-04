#include "primec/support/StdlibModuleDemand.h"

#include <algorithm>

namespace primec {

namespace {
thread_local std::vector<std::string> *tls_requested = nullptr;
} // namespace

StdlibModuleDemandScope::StdlibModuleDemandScope(std::vector<std::string> &requested)
    : previous_(tls_requested) {
  tls_requested = &requested;
}

StdlibModuleDemandScope::~StdlibModuleDemandScope() { tls_requested = previous_; }

void requestStdlibModule(std::string_view moduleKey) {
  if (tls_requested == nullptr) {
    return;
  }
  const bool known = std::any_of(tls_requested->begin(), tls_requested->end(), [&](const std::string &key) {
    return key == moduleKey;
  });
  if (!known) {
    tls_requested->emplace_back(moduleKey);
  }
}

} // namespace primec
