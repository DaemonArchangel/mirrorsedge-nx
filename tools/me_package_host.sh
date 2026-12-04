#!/usr/bin/env bash
# Package the host CLI with its runtime; no generated game code.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
case "$(uname -m)" in
    x86_64) PLATFORM=linux-amd64 ;;
    aarch64|arm64) PLATFORM=linux-arm64 ;;
    *) echo "Unsupported host architecture" >&2; exit 1 ;;
esac
SRC="${REXGLUE_OUTPUT_DIR:-$ROOT/sdk/out/$PLATFORM}"
DEST="${HOST_PACKAGE_DIR:-$ROOT/out/host-package}"
mkdir -p "$DEST"
test -x "$SRC/rexglue"
test -f "$SRC/librexruntime.so"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
mkdir "$scratch/rexglue"
cp -L "$SRC/rexglue" "$SRC/librexruntime.so" "$scratch/rexglue/"
# Any additional SDK shared libs from this build may be needed at runtime.
shopt -s nullglob
for lib in "$SRC"/*.so*; do
    cp -L "$lib" "$scratch/rexglue/"
done
(
    cd "$scratch/rexglue"
    export LD_LIBRARY_PATH="$PWD"
    ldd ./rexglue > dependencies.txt
    if grep -q "not found" dependencies.txt; then cat dependencies.txt >&2; exit 1; fi
    ./rexglue --version > version.txt
    ./rexglue codegen --help > codegen-help.txt
    git -C "$ROOT" rev-parse HEAD > source-commit.txt
    sha256sum rexglue *.so* > SHA256SUMS
)
tar -C "$scratch" -czf "$DEST/rexglue-$PLATFORM.tar.gz" rexglue
echo "$DEST/rexglue-$PLATFORM.tar.gz"
