#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/test_count.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/test_count.sh" "$@"
