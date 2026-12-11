#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/run_wasm_runtime_checks.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/run_wasm_runtime_checks.sh" "$@"
