#!/bin/sh
# Runs a command only where an SMT solver for `primec --prove` is installed. Exit 77 (ctest's "skipped") with the reason
# when neither z3 nor cvc5 is on PATH, as scripts/dev/run_with_pebble.sh does for Pebble. Nothing is installed or
# downloaded.
#
#   scripts/dev/run_with_smt_solver.sh <command> [args...]
if [ "$#" -eq 0 ]; then
  echo "usage: run_with_smt_solver.sh <command> [args...]" >&2
  exit 2
fi

if command -v z3 >/dev/null 2>&1 || command -v cvc5 >/dev/null 2>&1; then
  exec "$@"
fi

echo "primec --prove solver tests skipped: neither z3 nor cvc5 is on PATH. Install one (for example 'brew install z3' or 'apt install z3') to run them."
exit 77
