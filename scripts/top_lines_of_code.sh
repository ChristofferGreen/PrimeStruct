#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/top_lines_of_code.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/top_lines_of_code.sh" "$@"
