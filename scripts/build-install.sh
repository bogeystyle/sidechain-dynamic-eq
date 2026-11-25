#!/usr/bin/env bash
# One command: configure (Release), build, install, ad-hoc sign, verify the AU.
# Extra arguments are passed to CMake as-is (e.g. -DSDEQ_SIDECHAIN_DEFAULT_ON=OFF).
# --bump-patch first increments the patch in VERSION (scripts/bump-version.sh).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export PATH="$ROOT/.venv/bin:$PATH"

if [ ! -x "$ROOT/.venv/bin/cmake" ]; then
    echo "FAIL: $ROOT/.venv/bin/cmake missing; run scripts/bootstrap-toolchain.sh first" >&2
    exit 1
fi

ARGS=()
for a in "$@"; do
    case "$a" in
        --bump-patch) "$ROOT/scripts/bump-version.sh" "$ROOT/VERSION" ;;
        *) ARGS+=("$a") ;;
    esac
done

cmake -S "$ROOT" -B "$ROOT/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
    ${ARGS[@]+"${ARGS[@]}"}
cmake --build "$ROOT/build" --target SidechainEQ_AU sdeq_tests sdeq_plugin_tests sdeq_rt_tests

BUNDLE="$(cat "$ROOT/build/au-bundle-path.txt")"
NAME="$(basename "$BUNDLE")"
case "$NAME" in
    ?*.component) ;;
    *) echo "FAIL: unexpected bundle name '$NAME'" >&2; exit 1 ;;
esac
DEST="$HOME/Library/Audio/Plug-Ins/Components/$NAME"

rm -rf "$DEST"
ditto "$BUNDLE" "$DEST"
xattr -cr "$DEST"
codesign --force --deep --sign - "$DEST"
codesign --verify --deep --strict --verbose=2 "$DEST"

echo "Installed $DEST"
"$ROOT/scripts/verify-au.sh" "$DEST"
