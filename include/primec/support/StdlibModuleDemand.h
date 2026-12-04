#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace primec {

// Stdlib modules the compiler finds a program needs only while it rewrites it (`a + b` on a `String` needs the
// members of `/std/text/view`, which a program that only makes Strings does not import). The rewrite names the module
// with requestStdlibModule; the pipeline installs a StdlibModuleDemandScope around one compilation, and when that
// compilation fails with modules requested it imports them and compiles again.
class StdlibModuleDemandScope {
public:
  explicit StdlibModuleDemandScope(std::vector<std::string> &requested);
  ~StdlibModuleDemandScope();
  StdlibModuleDemandScope(const StdlibModuleDemandScope &) = delete;
  StdlibModuleDemandScope &operator=(const StdlibModuleDemandScope &) = delete;

private:
  std::vector<std::string> *previous_;
};

// Records a request for the module with import key `moduleKey` (`/std/text/view`); a no-op outside a scope.
void requestStdlibModule(std::string_view moduleKey);

} // namespace primec
