#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MODE="${1:-debug}"

case "$MODE" in
debug|release)
    ;;
*)
    echo "Usage: build.sh [release]" >&2
    exit 2
    ;;
esac

exec "$ROOT/CCMake/linux_amd64_bin/ccmake" \
    -C "$ROOT" \
    -c "CCMake/build_files/linux_amd64.mc" \
    -f "CCMake/build_files/build.mk" \
    -D "build_mode=$MODE"
