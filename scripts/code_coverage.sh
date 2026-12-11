#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/code_coverage.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/code_coverage.sh" "$@"
