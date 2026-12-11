#!/bin/sh
# Finds OpenSSL 3 for stdlib/std/net/native/tls_shim.cpp and prints how to link it.
#
#   scripts/dev/openssl3_flags.sh                prints the --link-arg flags for primec (default)
#   scripts/dev/openssl3_flags.sh --include-dir  prints the directory holding openssl/ssl.h
#   scripts/dev/openssl3_flags.sh --library-dir  prints the directory holding libssl and libcrypto (empty: the system's)
#   scripts/dev/openssl3_flags.sh --version      prints the OpenSSL version found
#
# Order of the search: $OPENSSL_PREFIX; Homebrew's openssl@3 (/opt/homebrew, /usr/local, `brew --prefix`); pkg-config.
# Homebrew is looked at before pkg-config on purpose: pkg-config on a Mac can name another OpenSSL formula (a 4.x one),
# and the shim is written for 3. On Linux pkg-config's OpenSSL is taken when it is 3 or newer. Exit 1, with the reason
# on stderr, when there is none; nothing is installed or downloaded.
mode="${1:---link-args}"

has_openssl3() {
  [ -f "$1/include/openssl/ssl.h" ] && grep -Eq 'OPENSSL_VERSION_MAJOR[[:space:]]+[3-9]' "$1/include/openssl/opensslv.h" 2>/dev/null
}

include_dir=""
library_dir=""
version=""

use_prefix() {
  include_dir="$1/include"
  library_dir="$1/lib"
  version="$(sed -n 's/^# *define OPENSSL_FULL_VERSION_STR "\(.*\)"/\1/p' "$1/include/openssl/opensslv.h" 2>/dev/null | head -n 1)"
}

found=""
if [ -n "${OPENSSL_PREFIX:-}" ] && has_openssl3 "$OPENSSL_PREFIX"; then
  use_prefix "$OPENSSL_PREFIX"
  found=1
fi
if [ -z "$found" ]; then
  brew_prefix=""
  if command -v brew >/dev/null 2>&1; then
    brew_prefix="$(brew --prefix openssl@3 2>/dev/null)"
  fi
  for candidate in "$brew_prefix" /opt/homebrew/opt/openssl@3 /usr/local/opt/openssl@3; do
    if [ -n "$candidate" ] && has_openssl3 "$candidate"; then
      use_prefix "$candidate"
      found=1
      break
    fi
  done
fi
if [ -z "$found" ] && command -v pkg-config >/dev/null 2>&1 && pkg-config --exists openssl 2>/dev/null; then
  pkg_version="$(pkg-config --modversion openssl)"
  major="${pkg_version%%.*}"
  if [ "$major" = 3 ] || { [ "$major" -ge 3 ] 2>/dev/null && [ "$(uname -s)" != Darwin ]; }; then
    include_dir="$(pkg-config --variable=includedir openssl)"
    library_dir="$(pkg-config --variable=libdir openssl)"
    version="$pkg_version"
    found=1
  fi
fi
if [ -z "$found" ]; then
  echo "openssl3_flags.sh: OpenSSL 3 was not found." >&2
  echo "  Set OPENSSL_PREFIX to an OpenSSL 3 install, or install one: Homebrew 'brew install openssl@3'," >&2
  echo "  Debian and Ubuntu 'apt install libssl-dev'. Without it the TLS tests are skipped." >&2
  exit 1
fi

case "$mode" in
--include-dir) echo "$include_dir" ;;
--library-dir) echo "$library_dir" ;;
--version) echo "$version" ;;
--link-args)
  echo "--link-arg=-I$include_dir --link-arg=-L$library_dir --link-arg=-Wl,-rpath,$library_dir --link-arg=-lssl --link-arg=-lcrypto"
  ;;
*)
  echo "usage: openssl3_flags.sh [--link-args|--include-dir|--library-dir|--version]" >&2
  exit 2
  ;;
esac
