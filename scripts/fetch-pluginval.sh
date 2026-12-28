#!/usr/bin/env bash
# Downloads pluginval v1.0.4 (Tracktion's official release) into the gitignored tools/pluginval/.
# The zip must match scripts/pluginval.sha256 before it is unpacked. Does nothing when already there.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIR="$ROOT/tools/pluginval"
ZIP="$DIR/pluginval_macOS.zip"
URL="https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_macOS.zip"

matches() { (cd "$DIR" && shasum -a 256 -c "$ROOT/scripts/pluginval.sha256" > /dev/null 2>&1); }

if [ -d "$DIR/pluginval.app" ] && matches; then
    echo "pluginval ok"
    exit 0
fi

mkdir -p "$DIR"
curl -sSL --fail --retry 3 --max-time 120 -o "$ZIP" "$URL"
if ! matches; then
    echo "FAIL checksum: the download does not match scripts/pluginval.sha256" >&2
    rm -f "$ZIP"
    exit 1
fi
unzip -q -o "$ZIP" -d "$DIR"
echo "pluginval installed in tools/pluginval"
