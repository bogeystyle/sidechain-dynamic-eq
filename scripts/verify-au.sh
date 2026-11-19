#!/usr/bin/env bash
# Gate for an installed AU: arch, identity, version, signature, single registration, auval.
# Usage: scripts/verify-au.sh [DEST]   (default: the installed copy of the last build)
# The identity is read from docs/AU-IDS.md and compared with the installed Info.plist.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

fail() { echo "FAIL $1: $2" >&2; exit 1; }
pass() { echo "PASS $1"; }

if [ "$#" -ge 1 ]; then
    DEST="$1"
else
    BUNDLE="$(cat "$ROOT/build/au-bundle-path.txt")"
    DEST="$HOME/Library/Audio/Plug-Ins/Components/$(basename "$BUNDLE")"
fi
[ -d "$DEST" ] || fail bundle "$DEST not found"
NAME="$(basename "$DEST" .component)"
PLIST="$DEST/Contents/Info.plist"
mkdir -p "$ROOT/build"

# (a) architecture
ARCHS="$(lipo -archs "$DEST/Contents/MacOS/$NAME")"
[ "$ARCHS" = "arm64" ] || fail arch "expected arm64, got '$ARCHS'"
pass "arch arm64"

# (b) identity: plist vs docs/AU-IDS.md (the AU_TYPE= / AU_SUBTYPE= / AU_MANUFACTURER= lines, parsed, never sourced)
doc() { sed -n "s/^$1=//p" "$ROOT/docs/AU-IDS.md" | head -n 1; }
plist() { /usr/libexec/PlistBuddy -c "Print :AudioComponents:0:$1" "$PLIST"; }
TYPE="$(plist type)"; SUB="$(plist subtype)"; MANU="$(plist manufacturer)"
[ "$TYPE" = "$(doc AU_TYPE)" ] || fail codes "type '$TYPE' != docs '$(doc AU_TYPE)'"
[ "$SUB" = "$(doc AU_SUBTYPE)" ] || fail codes "subtype '$SUB' != docs '$(doc AU_SUBTYPE)'"
[ "$MANU" = "$(doc AU_MANUFACTURER)" ] || fail codes "manufacturer '$MANU' != docs '$(doc AU_MANUFACTURER)'"
pass "codes match docs/AU-IDS.md ($TYPE $SUB $MANU)"

# (c) version integer from VERSION
IFS=. read -r MAJ MIN PAT _ < "$ROOT/VERSION"
EXPECTED=$(( (MAJ << 16) + (MIN << 8) + PAT ))
ACTUAL="$(plist version)"
[ "$ACTUAL" = "$EXPECTED" ] || fail version "plist $ACTUAL != expected $EXPECTED from VERSION"
pass "version $ACTUAL"

# (d) signature
codesign --verify --deep --strict "$DEST" 2>/dev/null || fail signature "codesign --verify failed"
SIGINFO="$(codesign -dvv "$DEST" 2>&1)"
case "$SIGINFO" in
    *Signature=adhoc*) ;;
    *) fail signature "not an ad-hoc signature" ;;
esac
pass "signature adhoc, verified"

# (e) exactly one registration (registration is asynchronous after an install)
COUNT=0
for _ in $(seq 1 30); do
    COUNT="$(auval -l | grep -cE "^$TYPE +$SUB +$MANU " || true)"
    [ "$COUNT" -ge 1 ] && break
    sleep 1
done
[ "$COUNT" = "1" ] || fail registration "expected 1 registration, found $COUNT"
pass "registration count 1"

# (f) auval, validate mode only, under a 120 s guard
set +e
perl -e 'alarm 120; exec @ARGV' auval -v "$TYPE" "$SUB" "$MANU" > "$ROOT/build/auval.log" 2>&1
RC=$?
set -e
[ "$RC" -eq 0 ] || fail auval "exit $RC (see build/auval.log)"
grep -q 'AU VALIDATION SUCCEEDED' "$ROOT/build/auval.log" || fail auval "no success line in build/auval.log"
pass "auval validation"

# Informational only (not gating): validation out of process.
set +e
perl -e 'alarm 120; exec @ARGV' auval -v "$TYPE" "$SUB" "$MANU" -oop > "$ROOT/build/auval-oop.log" 2>&1
OOP_RC=$?
set -e
if [ "$OOP_RC" -eq 0 ] && grep -q 'AU VALIDATION SUCCEEDED' "$ROOT/build/auval-oop.log"; then
    echo "INFO auval -oop: PASS"
else
    echo "INFO auval -oop: not passing (exit $OOP_RC), see build/auval-oop.log (non-gating)"
fi
