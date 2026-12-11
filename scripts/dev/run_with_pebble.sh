#!/bin/sh
# Runs a command with PEBBLE_BIN set to Pebble, Let's Encrypt's test ACME server, which the ACME tests start themselves
# (tests/unit/backend_host/test_acme.cpp). Exit 77 (ctest's "skipped") with the reason when Pebble is not installed, as
# scripts/dev/run_wasm_runtime_checks.sh does for wasmtime. Nothing is installed or downloaded.
#
#   scripts/dev/run_with_pebble.sh <command> [args...]
#
# The order of the search: $PEBBLE_BIN, `pebble` on PATH, $HOME/go/bin/pebble, and $GOBIN or $GOPATH/bin when Go is
# installed (`go install github.com/letsencrypt/pebble/v2/cmd/pebble@latest` puts it there).
if [ "$#" -eq 0 ]; then
  echo "usage: run_with_pebble.sh <command> [args...]" >&2
  exit 2
fi

found=""
if [ -n "${PEBBLE_BIN:-}" ] && [ -x "$PEBBLE_BIN" ]; then
  found="$PEBBLE_BIN"
fi
if [ -z "$found" ] && command -v pebble >/dev/null 2>&1; then
  found="$(command -v pebble)"
fi
if [ -z "$found" ] && [ -x "${HOME:-/nonexistent}/go/bin/pebble" ]; then
  found="$HOME/go/bin/pebble"
fi
if [ -z "$found" ] && command -v go >/dev/null 2>&1; then
  for directory in "$(go env GOBIN 2>/dev/null)" "$(go env GOPATH 2>/dev/null)/bin"; do
    if [ -n "$directory" ] && [ -x "$directory/pebble" ]; then
      found="$directory/pebble"
      break
    fi
  done
fi

if [ -z "$found" ]; then
  echo "ACME tests against Pebble skipped: Pebble is not installed. Install it with 'go install github.com/letsencrypt/pebble/v2/cmd/pebble@latest' (it lands in ~/go/bin), or set PEBBLE_BIN to the binary."
  exit 77
fi

PEBBLE_BIN="$found"
export PEBBLE_BIN
exec "$@"
