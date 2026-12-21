#pragma once

// The external SMT solver `primec --prove` runs: how it is found, started and read. Solvers are optional tools; nothing
// here is needed to print the verification conditions.

#include <optional>
#include <string>
#include <vector>

namespace primec::prove {

struct SolverInfo {
  std::string path;
  // `z3` or `cvc5`; any other program is started like z3.
  std::string name;
  std::vector<std::string> args;
};

// `requested` is `--prove-solver` (a program name or a path; empty looks for z3, then cvc5 on `pathVariable`).
std::optional<SolverInfo> findSolver(const std::string &requested, const std::string &pathVariable);

// Starts the solver, writes `script` to its standard input and reads its standard output to the end. False with `error`
// set when the program cannot be started or does not exit normally.
bool runSolver(const SolverInfo &solver, const std::string &script, std::string &output, std::string &error);

// What `<solver> --version` prints (trimmed), or empty when it cannot be run. It is part of the proof cache key.
std::string solverVersion(const SolverInfo &solver);

// The `sat`, `unsat` and `unknown` lines of the output, in order; `problem` holds the first line that is an error.
std::vector<std::string> parseSolverAnswers(const std::string &output, std::string &problem);

} // namespace primec::prove
