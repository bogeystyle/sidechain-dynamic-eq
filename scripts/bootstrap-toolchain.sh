#!/usr/bin/env bash
# Installs the pinned build tools (cmake, ninja) into the project-local .venv.
#
# Idempotent: when the pinned versions are already present it prints
# "toolchain ok" and exits 0. The project root comes from this script's own
# location, so it can be run from any directory. The tools are only ever run
# by absolute path from .venv/bin.
set -euo pipefail

# Where the tools come from. "pypi" is the pinned PyPI wheels that Charlie
# approved at the legitimacy checkpoint (plan 01-01, Task 1).
TOOL_SOURCE="pypi"

case "$TOOL_SOURCE" in
  pypi) EXPECTED_CMAKE="4.4.5" ;;
  *)
    echo "ERROR: unsupported TOOL_SOURCE '$TOOL_SOURCE' (approved: pypi)" >&2
    exit 1
    ;;
esac
EXPECTED_NINJA="1.13.2"

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VENV="$ROOT/.venv"

# First line of "<tool> --version"; empty when the tool is missing or broken.
first_line() {
  local out
  out="$("$1" --version 2>/dev/null)" || return 0
  printf '%s' "${out%%$'\n'*}"
}

toolchain_ok() {
  local cmake_line ninja_line
  cmake_line="$(first_line "$VENV/bin/cmake")"
  ninja_line="$(first_line "$VENV/bin/ninja")"
  [ "$cmake_line" = "cmake version $EXPECTED_CMAKE" ] || return 1
  # The PyPI ninja wheel is Kitware's build and reports a suffixed version
  # such as "1.13.2.git.kitware.jobserver-pipe-1", so accept the pinned
  # version bare or followed by a dotted suffix.
  [ "$ninja_line" = "$EXPECTED_NINJA" ] || [[ "$ninja_line" == "$EXPECTED_NINJA".* ]]
}

if toolchain_ok; then
  echo "toolchain ok"
  exit 0
fi

echo "Installing toolchain into $VENV (source: $TOOL_SOURCE)"
python3 -m venv "$VENV"
# --only-binary: wheels only. A source build would run unvetted build code and
# pull in further packages that were not part of the approval.
"$VENV/bin/python" -m pip install --only-binary=:all: \
  "cmake==$EXPECTED_CMAKE" "ninja==$EXPECTED_NINJA"

if ! toolchain_ok; then
  echo "ERROR: installed tools do not report the pinned versions" >&2
  echo "  cmake: $(first_line "$VENV/bin/cmake") (want cmake version $EXPECTED_CMAKE)" >&2
  echo "  ninja: $(first_line "$VENV/bin/ninja") (want $EXPECTED_NINJA or $EXPECTED_NINJA.<suffix>)" >&2
  exit 1
fi

echo "toolchain installed:"
echo "  $(first_line "$VENV/bin/cmake")"
echo "  ninja $(first_line "$VENV/bin/ninja")"
