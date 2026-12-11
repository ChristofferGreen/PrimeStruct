#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/lines_of_code.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/lines_of_code.sh" "$@"
