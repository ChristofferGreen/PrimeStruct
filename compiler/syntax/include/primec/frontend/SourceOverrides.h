#pragma once

// Replaces the text of source files for the compiles that run while a ScopedSourceOverrides is alive on the thread: a
// file the import resolver reads (the input file and every imported file) comes from the table when its absolute path
// is in it, and from disk otherwise. The tools that compile a changed copy of a program (the raise lint tries each
// rewrite before it reports it) use it, so no file is written. The table is private to the thread.

#include <map>
#include <string>

namespace primec {

class ScopedSourceOverrides {
public:
  // `texts` maps the key of a file (see sourceOverrideKey) to the text it has during the scope.
  explicit ScopedSourceOverrides(std::map<std::string, std::string> texts);
  ScopedSourceOverrides(const ScopedSourceOverrides &) = delete;
  ScopedSourceOverrides &operator=(const ScopedSourceOverrides &) = delete;
  ~ScopedSourceOverrides();

  // The overriding text of `key`, or null.
  const std::string *find(const std::string &key) const;

private:
  std::map<std::string, std::string> texts_;
  const ScopedSourceOverrides *previous_ = nullptr;
};

// The key a path has in the table: absolute and lexically normal, with `/` separators.
std::string sourceOverrideKey(const std::string &path);

// The overriding text of `path` (any spelling of the path). False when no scope is alive on this thread or it does not
// name the file.
bool lookupSourceOverride(const std::string &path, std::string &out);

} // namespace primec
