#!/usr/bin/env bash
# Prefer the packages already installed in the digest-pinned devkitPro image.
set -euo pipefail
if (( $# == 0 )); then exit 2; fi
if dkp-pacman -Q "$@"; then
    echo "All required packages already installed; no network refresh needed."
    exit 0
fi
# Only refresh when a dependency is actually absent; never ignore a failed install.
for attempt in 1 2 3; do
    if dkp-pacman -Syu --noconfirm --needed "$@"; then
        dkp-pacman -Q "$@"
        exit 0
    fi
    if (( attempt < 3 )); then sleep "$((attempt*5))"; fi
done
exit 1
