#!/usr/bin/env bash
# Patch-bump a VERSION file. Usage: bump-version.sh [--dry-run] [FILE]
# FILE defaults to <repo>/VERSION. The patch must stay below 256 (AU version segment).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DRY=0
FILE=""
for arg in "$@"; do
    case "$arg" in
        --dry-run) DRY=1 ;;
        *) FILE="$arg" ;;
    esac
done
FILE="${FILE:-$ROOT/VERSION}"

if [ ! -f "$FILE" ]; then
    echo "FAIL: $FILE not found" >&2
    exit 1
fi

CUR="$(tr -d '[:space:]' < "$FILE")"
if ! [[ "$CUR" =~ ^([0-9]+)\.([0-9]+)\.([0-9]+)$ ]]; then
    echo "FAIL: malformed version '$CUR' in $FILE" >&2
    exit 1
fi
MAJ="${BASH_REMATCH[1]}"; MIN="${BASH_REMATCH[2]}"; PAT=$((10#${BASH_REMATCH[3]}))
if [ "$PAT" -ge 255 ]; then
    echo "FAIL: patch $PAT cannot be bumped (AU version segment must stay below 256)" >&2
    exit 1
fi
NEW="$MAJ.$MIN.$((PAT + 1))"
echo "version $CUR -> $NEW"
if [ "$DRY" -eq 0 ]; then
    TMPF="$(mktemp "$(dirname "$FILE")/.version.XXXXXX")"
    printf '%s\n' "$NEW" > "$TMPF"
    mv "$TMPF" "$FILE"
fi
