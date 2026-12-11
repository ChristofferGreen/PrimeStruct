#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/collect_backtrace.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/collect_backtrace.sh" "$@"
