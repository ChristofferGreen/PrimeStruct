#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/benchmark.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/benchmark.sh" "$@"
