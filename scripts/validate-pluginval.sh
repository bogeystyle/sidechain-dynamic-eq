#!/usr/bin/env bash
# pluginval at strictness 5 on the installed AU (QUAL-03).
# Usage: scripts/validate-pluginval.sh [DEST]   (default: the installed copy of the last build)
# pluginval v1.0.4 lives in tools/pluginval/ (gitignored); its zip is checked against
# scripts/pluginval.sha256 before every run. PLUGINVAL overrides the binary path.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

fail() { echo "FAIL $1: $2" >&2; exit 1; }
pass() { echo "PASS $1"; }

if [ "$#" -ge 1 ]; then
    DEST="$1"
else
    [ -f "$ROOT/build/au-bundle-path.txt" ] || fail bundle "no build found (run scripts/build-install.sh first)"
    BUNDLE="$(cat "$ROOT/build/au-bundle-path.txt")"
    DEST="$HOME/Library/Audio/Plug-Ins/Components/$(basename "$BUNDLE")"
fi
[ -d "$DEST" ] || fail bundle "$DEST not found (run scripts/build-install.sh first)"

if [ -z "${PLUGINVAL:-}" ]; then
    [ -f "$ROOT/tools/pluginval/pluginval_macOS.zip" ] || fail pluginval "tools/pluginval/pluginval_macOS.zip missing (run scripts/fetch-pluginval.sh)"
    (cd "$ROOT/tools/pluginval" && shasum -a 256 -c "$ROOT/scripts/pluginval.sha256" > /dev/null) \
        || fail checksum "tools/pluginval/pluginval_macOS.zip does not match scripts/pluginval.sha256"
    # The zip is what the hash covers, but the extracted app is what runs: require it intact and signed by Tracktion.
    codesign --verify --deep --strict -R='anchor apple generic and certificate leaf[subject.OU] = "YLB5W3GE5T"' \
        "$ROOT/tools/pluginval/pluginval.app" 2>/dev/null || fail signature "pluginval.app is modified or not signed by Tracktion"
    PLUGINVAL="$ROOT/tools/pluginval/pluginval.app/Contents/MacOS/pluginval"
fi
[ -x "$PLUGINVAL" ] || fail pluginval "$PLUGINVAL is not executable"

OUT="$ROOT/build/pluginval"
rm -rf "$OUT"
mkdir -p "$OUT"

# 600 s guard, like verify-au.sh. pluginval returns 0 on pass and 1 on any failed test.
set +e
perl -e 'alarm 600; exec @ARGV' "$PLUGINVAL" --strictness-level 5 --output-dir "$OUT" \
    --validate "$DEST" > "$OUT/console.log" 2>&1
RC=$?
set -e
[ "$RC" -eq 0 ] || fail pluginval "exit $RC (see build/pluginval/console.log)"
pass "pluginval strictness 5"
