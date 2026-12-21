#!/bin/sh
# A stand-in for an SMT solver, for the tests of `primec --prove` that run on a machine without one: it reads the script
# on standard input and answers each (check-sat) with `unsat`. PROVE_FAKE_ANSWER=sat|unknown makes the first answer that
# one; PROVE_FAKE_ANSWER=silent prints nothing.
answer="${PROVE_FAKE_ANSWER:-unsat}"
count=$(grep -c '^(check-sat)')
if [ "$answer" = silent ]; then
  exit 0
fi
index=0
while [ "$index" -lt "$count" ]; do
  if [ "$index" -eq 0 ]; then
    echo "$answer"
  else
    echo unsat
  fi
  index=$((index + 1))
done
