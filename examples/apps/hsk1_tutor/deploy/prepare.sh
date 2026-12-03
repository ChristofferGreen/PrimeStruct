#!/usr/bin/env bash
# Fills deploy/src/ with the build inputs of the container image: the C++ for the app and the stdlib files it links.
# Run it from anywhere; it needs a built `primec` (build-release/primec by default, or PRIMEC=path).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../../.." && pwd)"
primec="${PRIMEC:-$root/build-release/primec}"
mkdir -p "$here/src"
"$primec" --emit=optcpp "$root/examples/apps/hsk1_tutor/main.prime" -o "$here/src/app.cpp"
cp "$root/stdlib/std/net/native/net_shim.cpp" "$root/stdlib/std/net/native/net_common.h" \
   "$root/stdlib/std/os/os_posix.cpp" "$here/src/"
echo "deploy/src is ready: docker build -t stepbystep $here"
