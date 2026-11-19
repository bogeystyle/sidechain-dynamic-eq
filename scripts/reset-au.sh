#!/usr/bin/env bash
# One command: remove the installed AU, clear the AU cache, restart the registrar,
# rebuild, reinstall and re-verify.
# Usage: reset-au.sh [--full|--light] [args for build-install.sh...]
#   --full   (default) also empties ~/Library/Caches/AudioUnitCache; the host rescans
#            every Audio Unit on its next launch (slow first launch).
#   --light  keep the cache; remove bundle, restart registrar, reinstall.
# Env: SDEQ_HOST_PROCESS (default "Logic Pro X") is refused while running (exit 2).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
HOST="${SDEQ_HOST_PROCESS:-Logic Pro X}"
MODE=full
case "${1:-}" in
    --full)  MODE=full;  shift ;;
    --light) MODE=light; shift ;;
esac

if pgrep -x "$HOST" >/dev/null 2>&1; then
    echo "refusing: $HOST is running; quit it first" >&2
    exit 2
fi

COMP_DIR="$HOME/Library/Audio/Plug-Ins/Components"
NAME="SidechainDynamicEQ.component"
if [ -f "$ROOT/build/au-bundle-path.txt" ]; then
    NAME="$(basename "$(cat "$ROOT/build/au-bundle-path.txt")")"
fi
case "$NAME" in
    ?*.component) ;;
    *) echo "FAIL: unexpected bundle name '$NAME'" >&2; exit 1 ;;
esac

echo "Removing installed bundle: $COMP_DIR/$NAME"
rm -rf "$COMP_DIR/$NAME"

if [ "$MODE" = full ]; then
    CACHE="$HOME/Library/Caches/AudioUnitCache"
    if [ -d "$CACHE" ]; then
        echo "WARNING: clearing $CACHE; Logic will rescan every Audio Unit on its next launch (slow first launch)."
        find "$CACHE" -mindepth 1 -maxdepth 1 -exec rm -rf {} +
    fi
fi

killall -9 AudioComponentRegistrar 2>/dev/null || true
sleep 2

exec "$ROOT/scripts/build-install.sh" "$@"
