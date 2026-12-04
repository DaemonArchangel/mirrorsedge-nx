#!/usr/bin/env bash
# Run on a local checkout with the user's own supported XEX at app/assets/default.xex.
# Generated output stays in ignored directories; never upload game assets or generated code.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
case "$(uname -m)" in
    x86_64) HOST_PLATFORM=linux-amd64 ;;
    aarch64|arm64) HOST_PLATFORM=linux-arm64 ;;
    *) echo "Unsupported Linux host architecture" >&2; exit 1 ;;
esac
REXGLUE="${REXGLUE:-$ROOT/sdk/out/$HOST_PLATFORM/rexglue}"
if [[ ! -x "$REXGLUE" ]]; then
    echo "Missing host rexglue. Run bash tools/me_build_host.sh or set REXGLUE to the executable." >&2
    exit 1
fi
REXGLUE="$(realpath "$REXGLUE")"
export LD_LIBRARY_PATH="$(dirname "$REXGLUE")${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
python3 "$ROOT/tools/me_xex_preflight.py" "$ROOT/app/assets/default.xex" "$@"
# Never silently apply the non-idempotent post-codegen passes to an old tree.
if [[ -d "$ROOT/app/generated" ]] && find "$ROOT/app/generated" -mindepth 1 -maxdepth 1 ! -name rexglue.cmake -print -quit | grep -q .; then
    echo "Move the existing app/generated directory aside before regenerating." >&2
    exit 1
fi
mkdir -p "$ROOT/out"
# Never accept an image dump left by an older codegen invocation.
rm -f "$ROOT/out/renut_image.bin"
(
    cd "$ROOT/app"
    REXGLUE_DUMP_IMAGE="$ROOT/out/renut_image.bin" "$REXGLUE" codegen renut_manifest.toml --ignore-stamp
)
test -s "$ROOT/app/generated/rexglue.cmake"
test -s "$ROOT/app/generated/sources.cmake"
test -s "$ROOT/out/renut_image.bin"
python3 "$ROOT/tools/post_codegen.py"
