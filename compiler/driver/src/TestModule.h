#pragma once

// The pieces of `primec --test` that compile and run one module: the compile of the program with a test as its entry
// point, and the capture of what a run writes to standard error.

#include "primec/backend/IrBackends.h"
#include "primec/ir/Ir.h"
#include "primec/support/Options.h"

#include <cstdio>
#include <optional>
#include <string>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace primec {

// Compiles the program with `entryPath` as the entry point to a VM module. `unoptimized` keeps every definition (a
// coverage run counts instructions, and what optimization folds away cannot be counted). `source`, when set, is the
// text compiled in place of the input file. False with `error` set when the program does not compile or lower.
bool compileTestModule(const Options &options,
                       const IrBackend &vmBackend,
                       const std::string &entryPath,
                       bool unoptimized,
                       const std::optional<std::string> &source,
                       IrModule &ir,
                       std::string &error);

// What a test wrote to standard error while it ran: a fault of the VM (a failed `require`, an index out of range)
// prints its text there and ends the run with status 3.
class StderrCapture {
public:
  StderrCapture() {
#if defined(__unix__) || defined(__APPLE__)
    file_ = std::tmpfile();
    if (file_ != nullptr) {
      std::fflush(stderr);
      saved_ = ::dup(2);
      if (saved_ < 0 || ::dup2(::fileno(file_), 2) < 0) {
        finish();
      }
    }
#endif
  }
  ~StderrCapture() {
    finish();
  }
  // Restores standard error and returns the captured text without its trailing newline.
  std::string finish() {
    std::string text;
#if defined(__unix__) || defined(__APPLE__)
    if (file_ != nullptr) {
      std::fflush(stderr);
      if (saved_ >= 0) {
        ::dup2(saved_, 2);
        ::close(saved_);
        saved_ = -1;
      }
      std::rewind(file_);
      char buffer[512];
      size_t count = 0;
      while ((count = std::fread(buffer, 1, sizeof(buffer), file_)) > 0) {
        text.append(buffer, count);
      }
      std::fclose(file_);
      file_ = nullptr;
    }
#endif
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
      text.pop_back();
    }
    return text;
  }

private:
  std::FILE *file_ = nullptr;
  int saved_ = -1;
};

} // namespace primec
