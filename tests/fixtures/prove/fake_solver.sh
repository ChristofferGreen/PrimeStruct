#!/bin/sh
# A stand-in for an SMT solver, for the tests of `primec --prove` that run on a machine without one: it reads the script
# on standard input and answers each (check-sat). It is no solver; it answers from the script's markers:
#   - a check of an obligation answers `unsat`; PROVE_FAKE_ANSWER=sat|unknown makes the first one that answer;
#     PROVE_FAKE_ANSWER=silent prints nothing; PROVE_FAKE_ANSWER=push-canceled prints Z3's `push canceled` error before
#     an `unsat` line; PROVE_FAKE_ANSWER=syntax-error prints a genuine SMT error line before `unsat`.
#   - a vacuity check (`; obligation N (vacuity-...)`) asks for satisfiability: it answers `sat`, except `unsat` when
#     the query is trivially false (`(assert false)`, `(assert (not true))`, or a name defined as one of those), which
#     is what an `ensure(true)` produces. It cannot decide a contradiction such as `require(x > 0, x < 0)` (a real solver
#     does): PROVE_FAKE_VACUITY=unsat-require answers `unsat` to each `vacuity-require` check, and
#     PROVE_FAKE_VACUITY=unknown answers `unknown` to each vacuity check.
#   - PROVE_FAKE_SAT=3,5 and PROVE_FAKE_UNKNOWN=7 name the checks (the `N` of `; obligation N`) that answer `sat` and
#     `unknown`, whatever the rest do; this is also how a diagnosis run (a script of one check followed by
#     `(get-model)` or `(get-info :reason-unknown)`) is answered. `(get-model)` prints the file
#     `$PROVE_FAKE_MODELS/<N>.model` (a model in the text z3 and cvc5 print) and `(get-info :reason-unknown)` prints
#     `(:reason-unknown "$PROVE_FAKE_REASON")`.
# PROVE_FAKE_LOG=<file> gets one line per run that reads a script (a cache hit starts no run); PROVE_FAKE_VERSION
# replaces the version `--version` prints.
if [ "$1" = "--version" ]; then
  echo "fake-solver ${PROVE_FAKE_VERSION:-1}"
  exit 0
fi
if [ -n "$PROVE_FAKE_LOG" ]; then
  echo run >> "$PROVE_FAKE_LOG"
fi
answer="${PROVE_FAKE_ANSWER:-unsat}"
if [ "$answer" = silent ]; then
  cat > /dev/null
  exit 0
fi
awk -v first="$answer" -v vac="${PROVE_FAKE_VACUITY:-}" -v sats="${PROVE_FAKE_SAT:-}" -v unknowns="${PROVE_FAKE_UNKNOWN:-}" \
    -v models="${PROVE_FAKE_MODELS:-}" -v reason="${PROVE_FAKE_REASON:-}" '
  BEGIN {
    n = split(sats, satList, ",")
    for (i = 1; i <= n; i++) { satSet[satList[i]] = 1 }
    n = split(unknowns, unknownList, ",")
    for (i = 1; i <= n; i++) { unknownSet[unknownList[i]] = 1 }
  }
  /^; obligation [0-9]+/ { current = $3 }
  /^; obligation [0-9]+ \(vacuity-require/ { vacuity = 1; kindRequire = 1; next }
  /^; obligation [0-9]+ \(vacuity-/ { vacuity = 1; kindRequire = 0; next }
  /^; obligation/ { vacuity = 0; next }
  /^\(define-fun [A-Za-z0-9_]+ \(\) Bool / {
    name = $2
    body = $0
    sub(/^\(define-fun [A-Za-z0-9_]+ \(\) Bool /, "", body)
    sub(/\)$/, "", body)
    trivial[name] = (body == "false" || body == "(not true)")
    next
  }
  /^\(push 1\)/ { falsy = 0; next }
  /^\(assert / {
    body = $0
    sub(/^\(assert /, "", body)
    sub(/\)$/, "", body)
    if (body == "false" || body == "(not true)" || trivial[body]) { falsy = 1 }
    next
  }
  /^\(check-sat\)/ {
    if (first == "push-canceled") {
      print "(error \"line 11 column 7: push canceled\")"
      print "unsat"
      next
    }
    if (first == "syntax-error") {
      print "(error \"line 3 column 12: unexpected token\")"
      print "unsat"
      next
    }
    if (current in satSet) { print "sat" }
    else if (current in unknownSet) { print "unknown" }
    else if (vacuity) {
      if (vac == "unknown") { print "unknown" }
      else if (vac == "unsat-require" && kindRequire) { print "unsat" }
      else { print (falsy ? "unsat" : "sat") }
    } else if (!used) {
      print first
      used = 1
    } else {
      print "unsat"
    }
    next
  }
  /^\(get-model\)/ {
    file = models "/" current ".model"
    if (models != "" && (getline line < file) > 0) {
      print line
      while ((getline line < file) > 0) { print line }
      close(file)
    } else {
      print "()"
    }
    next
  }
  /^\(get-info :reason-unknown\)/ {
    print "(:reason-unknown \"" reason "\")"
    next
  }
'
