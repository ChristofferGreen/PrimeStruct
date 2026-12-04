#!/usr/bin/env bash
# Fills deploy/src/ and deploy/course/ with the build inputs of the container image: the C++ for the app, the stdlib files it
# links, the JSON course files the app reads at startup and the word pictures (SVG) it serves.
# Run it from anywhere; it needs a built `primec` (build-release/primec by default, or PRIMEC=path).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../../.." && pwd)"
primec="${PRIMEC:-$root/build-release/primec}"
mkdir -p "$here/src"
"$primec" --emit=optcpp "$root/examples/apps/hsk1_tutor/main.prime" -o "$here/src/app.cpp"
cp "$root/stdlib/std/net/native/net_shim.cpp" "$root/stdlib/std/net/native/net_common.h" \
   "$root/stdlib/std/os/os_posix.cpp" "$here/src/"
mkdir -p "$here/course"
rm -f "$here/course/"*.json
cp "$root/examples/apps/hsk1_tutor/course/"*.json "$here/course/"
# The word pictures (course/images/*.svg, served at /images/<file>.svg); the contact sheet is for review and stays out.
mkdir -p "$here/course/images"
rm -f "$here/course/images/"*.svg
cp "$root/examples/apps/hsk1_tutor/course/images/"*.svg "$here/course/images/"
# The licence texts of the character data (a derived subset of Make Me a Hanzi) ship with it.
mkdir -p "$here/course/licenses"
rm -f "$here/course/licenses/"*
cp "$root/examples/apps/hsk1_tutor/course/licenses/"* "$here/course/licenses/"
echo "deploy/src and deploy/course are ready: docker build -t stepbystep $here"
