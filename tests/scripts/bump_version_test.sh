#!/usr/bin/env bash
# Shell test for scripts/bump-version.sh. Uses temp fixtures only, never the real VERSION.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUMP="$ROOT/scripts/bump-version.sh"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
FAILED=0

pass() { echo "ok $1"; }
fail() { echo "not ok $1"; FAILED=1; }

# run_case NAME CONTENT EXPECTED_EXIT EXPECTED_FILE_CONTENT EXPECTED_STDOUT_OR_EMPTY [args...]
run_case() {
    local name="$1" content="$2" want_rc="$3" want_file="$4" want_out="$5"
    shift 5
    local f="$TMP/$name.VERSION" out rc=0
    printf '%s' "$content" > "$f"
    out="$("$BUMP" "$@" "$f" 2>/dev/null)" || rc=$?
    local got_file
    got_file="$(cat "$f")"
    if [ "$rc" -eq "$want_rc" ] && [ "$got_file" = "$want_file" ] \
        && { [ -z "$want_out" ] || [ "$out" = "$want_out" ]; }; then
        pass "$name"
    else
        echo "  rc=$rc (want $want_rc) file='$got_file' (want '$want_file') out='$out'"
        fail "$name"
    fi
}

run_case patch_bump        "0.1.0"   0 "0.1.1"   "version 0.1.0 -> 0.1.1"
run_case patch_254         "1.2.254" 0 "1.2.255" "version 1.2.254 -> 1.2.255"
run_case ceiling_255       "1.2.255" 1 "1.2.255" ""
run_case malformed_word    "abc"     1 "abc"     ""
run_case malformed_two     "1.2"     1 "1.2"     ""
run_case malformed_x       "1.2.x"   1 "1.2.x"   ""
run_case malformed_empty   ""        1 ""        ""
run_case dry_run           "0.1.0"   0 "0.1.0"   "version 0.1.0 -> 0.1.1" --dry-run

rc=0
"$BUMP" "$TMP/does-not-exist" >/dev/null 2>&1 || rc=$?
if [ "$rc" -eq 1 ]; then pass missing_file; else echo "  rc=$rc"; fail missing_file; fi

exit "$FAILED"
