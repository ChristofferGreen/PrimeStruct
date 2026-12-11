#!/usr/bin/env bash
# Builds Name.app from a PrimeStruct native UI program. By default the bundle holds the
# bytecode-only runner and the program compiled to bytecode (no compiler ships in the bundle);
# with --native it holds the program compiled to a native executable by primec's own native
# backend (scripts/packaging/build_native_app.sh --direct: no VM, no bytecode, no C++ compiler) and the AppKit
# backend as a dylib next to it in Contents/MacOS; with --optexe it compiles via primec --emit=optexe
# (linking libprimec_ui_appkit_lib.a, os_posix.cpp, os_macos.mm, AppKit, Foundation, plus any
# forwarded --link-arg flags). Either way: an Info.plist and an ad-hoc signature for local runs.
# Notarization is out of scope.
#
# Usage: scripts/packaging/bundle_macos_app.sh [--native|--optexe] [--link-arg ARG]... <app.prime> <Name> [output-dir] [build-dir] [icon.icns]
# (scripts/packaging/make_app_icon.py draws the notepad's icon.)
set -euo pipefail

usage() {
  echo "Usage: $0 [--native|--optexe] [--link-arg ARG]... <app.prime> <Name> [output-dir] [build-dir] [icon.icns]" >&2
  exit 64
}

NATIVE=0
OPTEXE=0
EXTRA_LINK_ARGS=()
POSITIONAL=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --native) NATIVE=1; shift ;;
    --optexe) OPTEXE=1; shift ;;
    --link-arg)
      [[ $# -ge 2 ]] || usage
      EXTRA_LINK_ARGS+=("--link-arg" "$2")
      shift 2
      ;;
    -*) usage ;;
    *) POSITIONAL+=("$1"); shift ;;
  esac
done

if [[ $NATIVE -eq 1 && $OPTEXE -eq 1 ]]; then
  echo "cannot combine --native and --optexe" >&2
  usage
fi

if [[ ${#POSITIONAL[@]} -lt 2 ]]; then
  usage
fi

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PROGRAM="${POSITIONAL[0]}"
NAME="${POSITIONAL[1]}"
OUT_DIR="${POSITIONAL[2]:-$ROOT_DIR/build-release/apps}"
BUILD_DIR="${POSITIONAL[3]:-$ROOT_DIR/build-release}"
ICON="${POSITIONAL[4]:-}"
BUNDLE_ID="com.primestruct.${NAME//[^A-Za-z0-9]/-}"

TOOLS=(primec)
if [[ $NATIVE -eq 0 && $OPTEXE -eq 0 ]]; then
  TOOLS+=(primestruct_app_runtime)
fi
for tool in "${TOOLS[@]}"; do
  if [[ ! -x "$BUILD_DIR/$tool" ]]; then
    echo "missing $BUILD_DIR/$tool; build it first (cmake --build $BUILD_DIR --target $tool)" >&2
    exit 1
  fi
done

APP="$OUT_DIR/$NAME.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"

if [[ $NATIVE -eq 1 ]]; then
  bash "$ROOT_DIR/scripts/packaging/build_native_app.sh" "$PROGRAM" "$APP/Contents/MacOS/$NAME" \
    --backend appkit --direct --build-dir "$BUILD_DIR" \
    "${EXTRA_LINK_ARGS[@]+"${EXTRA_LINK_ARGS[@]}"}" >/dev/null
elif [[ $OPTEXE -eq 1 ]]; then
  bash "$ROOT_DIR/scripts/packaging/build_native_app.sh" "$PROGRAM" "$APP/Contents/MacOS/$NAME" \
    --backend appkit --build-dir "$BUILD_DIR" \
    --link-arg "$ROOT_DIR/stdlib/std/os/os_posix.cpp" \
    --link-arg "$ROOT_DIR/stdlib/std/os/os_macos.mm" \
    "${EXTRA_LINK_ARGS[@]+"${EXTRA_LINK_ARGS[@]}"}" >/dev/null
else
  "$BUILD_DIR/primec" --emit=ir "$PROGRAM" -o "$APP/Contents/Resources/app.psir"
  cp "$BUILD_DIR/primestruct_app_runtime" "$APP/Contents/MacOS/$NAME"
fi

# The script runner (docs/architecture/NativeUiPlan.md section 18): Run starts PrimeScriptRunner (the development runner, whose
# `--script-host` mode runs the editor's text) from beside the program, and the stdlib the scripts import from.
if [[ $NATIVE -eq 1 && -x "$BUILD_DIR/primestruct_app" ]]; then
  cp "$BUILD_DIR/primestruct_app" "$APP/Contents/MacOS/PrimeScriptRunner"
  cp -R "$ROOT_DIR/stdlib" "$APP/Contents/Resources/stdlib"
fi
# The compiler the editor starts in the background for a project's outline (ps_ui_process_start finds it beside the
# program; it finds the bundled stdlib through PRIMESTRUCT_STDLIB).
if [[ $NATIVE -eq 1 && -x "$BUILD_DIR/primec" ]]; then
  cp "$BUILD_DIR/primec" "$APP/Contents/MacOS/primec"
fi

ICON_KEY=""
if [[ -n "$ICON" ]]; then
  cp "$ICON" "$APP/Contents/Resources/AppIcon.icns"
  ICON_KEY="<key>CFBundleIconFile</key><string>AppIcon</string>"
fi

# The file types the program declares (file_types.txt next to it, or PS_DOCUMENT_TYPES) become the bundle's
# document types and the types it exports (scripts/packaging/document_types_plist.py). PS_NO_DOCUMENT_TYPES=1 leaves them out:
# a bundle that declares types can become the system's handler of the user's files, so tests that do not look at
# the types do not declare them.
DOCUMENT_KEYS=""
TYPES_FILE="${PS_DOCUMENT_TYPES:-$(dirname "$PROGRAM")/file_types.txt}"
if [[ -z "${PS_NO_DOCUMENT_TYPES:-}" && -f "$TYPES_FILE" ]]; then
  DOCUMENT_KEYS="$(python3 "$ROOT_DIR/scripts/packaging/document_types_plist.py" "$TYPES_FILE")"
fi

# PS_UI_ELEMENT=1 makes an agent app (LSUIElement): no Dock icon and no menu bar of its own when Launch Services starts
# it. For the bundles the UI tests build, so a test's launch never shows anything; never for an app people use.
ELEMENT_KEY=""
if [[ -n "${PS_UI_ELEMENT:-}" && "${PS_UI_ELEMENT}" != "0" ]]; then
  ELEMENT_KEY="<key>LSUIElement</key><true/>"
fi

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>$NAME</string>
  <key>CFBundleDisplayName</key><string>$NAME</string>
  <key>CFBundleIdentifier</key><string>$BUNDLE_ID</string>
  <key>CFBundleExecutable</key><string>$NAME</string>
  $ICON_KEY
  $DOCUMENT_KEYS
  $ELEMENT_KEY
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>LSMinimumSystemVersion</key><string>13.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSPrincipalClass</key><string>NSApplication</string>
  <key>NSSupportsAutomaticTermination</key><false/>
  <key>NSSupportsSuddenTermination</key><false/>
</dict>
</plist>
PLIST

# The dylib of a native bundle is signed first, then the bundle seals it with the executable.
if [[ $NATIVE -eq 1 ]]; then
  codesign --force --sign - "$APP/Contents/MacOS/libps_ui_appkit.dylib" >/dev/null 2>&1 \
    || echo "warning: ad-hoc signing of the dylib failed" >&2
  if [[ -f "$APP/Contents/MacOS/PrimeScriptRunner" ]]; then
    codesign --force --sign - "$APP/Contents/MacOS/PrimeScriptRunner" >/dev/null 2>&1 \
      || echo "warning: ad-hoc signing of the script runner failed" >&2
  fi
  if [[ -f "$APP/Contents/MacOS/primec" ]]; then
    codesign --force --sign - "$APP/Contents/MacOS/primec" >/dev/null 2>&1 \
      || echo "warning: ad-hoc signing of the compiler failed" >&2
  fi
fi
codesign --force --sign - "$APP" >/dev/null 2>&1 || echo "warning: ad-hoc signing failed" >&2

# The first launch of new code waits for Gatekeeper's assessment; the bundle pays it here (scripts/packaging/warm_macos_app.sh,
# TODO-5755). PS_NO_WARMUP=1 skips it.
if [[ -z "${PS_NO_WARMUP:-}" ]]; then
  bash "$ROOT_DIR/scripts/packaging/warm_macos_app.sh" "$APP"
fi
echo "$APP"
