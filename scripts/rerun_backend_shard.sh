#!/bin/bash
# Compatibility entrypoint: runs scripts/dev/rerun_backend_shard.sh with the same arguments.
exec bash "$(dirname "${BASH_SOURCE[0]}")/dev/rerun_backend_shard.sh" "$@"
