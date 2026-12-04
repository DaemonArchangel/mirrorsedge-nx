#!/usr/bin/env bash
# Run on a local checkout with the user's own supported XEX at app/assets/default.xex.
# Generated output stays in ignored directories; never upload game assets or generated code.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
REXGLUE="${REXGLUE:-$ROOT/sdk/out/linux-amd64/rexglue}"
if [[ ! -x "$REXGLUE" ]]; then
    echo "Missing host rexglue. Run bash tools/me_build_host.sh or set REXGLUE to the executable." >&2
    exit 1
fi
REXGLUE="$(realpath "$REXGLUE")"
python3 "$ROOT/tools/me_xex_preflight.py" "$ROOT/app/assets/default.xex" "$@"
# Never silently apply the non-idempotent post-codegen passes to an old tree.
if [[ -d "$ROOT/app/generated" ]] && find "$ROOT/app/generated" -mindepth 1 -maxdepth 1 ! -name rexglue.cmake -print -quit | grep -q .; then
    echo "Move the existing app/generated directory aside before regenerating." >&2
    exit 1
fi
mkdir -p "$ROOT/out"
(
    cd "$ROOT/app"
    REXGLUE_DUMP_IMAGE="$ROOT/out/renut_image.bin" "$REXGLUE" codegen renut_manifest.toml
)
test -s "$ROOT/app/generated/rexglue.cmake"
test -s "$ROOT/app/generated/sources.cmake"
test -s "$ROOT/out/renut_image.bin"
python3 "$ROOT/tools/post_codegen.py"
