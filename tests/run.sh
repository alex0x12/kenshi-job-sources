#!/usr/bin/env bash
# Offline stand under Wine. Usage: tests/run.sh [core|hooks]  (default: all)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$ROOT/tools/msvc-env.sh"
DIR="$ROOT/build/tests"
rm -rf "$DIR"
mkdir -p "$DIR/src" "$DIR/tests"
cp "$ROOT"/src/* "$DIR/src/"
cp "$ROOT"/tests/*.h "$ROOT"/tests/*.cpp "$DIR/tests/"
cp "$CRT/msvcr100.dll" "$CRT/msvcp100.dll" "$DIR/"
cd "$DIR"
FLAGS="/nologo /W3 /O2 /MD /EHa /DNDEBUG /DUNICODE /D_UNICODE"
status=0
export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;winedbg.exe=d"

if [ "${1:-core}" = core ]; then
    msvc $FLAGS src\\core.cpp src\\saveformat.cpp tests\\core_test.cpp /Fecore.exe >core.log 2>&1 \
        || { grep -E 'error' core.log | head -30; exit 1; }
    wine core.exe || status=1
fi
exit $status
