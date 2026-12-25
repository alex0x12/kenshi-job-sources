#!/usr/bin/env bash
# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# Offline stand under Wine. Usage: tests/run.sh [core|hooks|mod]  (default: all)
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

part="${1:-all}"

if [ "$part" = mod ] || [ "$part" = all ]; then
    bash "$ROOT/tests/mod_test.sh" || status=1
fi

if [ "$part" = core ] || [ "$part" = all ]; then
    msvc $FLAGS src\\core.cpp src\\saveformat.cpp src\\layout.cpp tests\\core_test.cpp /Fecore.exe >core.log 2>&1 \
        || { grep -E 'error' core.log | head -30; exit 1; }
    wine core.exe || status=1
fi

# The plugin's own objects against the fake game: the plugin imports KenshiLib, the stand exports it.
if [ "$part" = hooks ] || [ "$part" = all ]; then
    mkdir -p hooks
    {
        msvc $FLAGS /c src\\core.cpp src\\log.cpp src\\ai.cpp src\\jobs.cpp src\\save.cpp src\\saveformat.cpp src\\clicks.cpp /Fohooks\\
        msvc $FLAGS /c /DKENSHILIB_EXPORT tests\\hooks_test.cpp /Fohooks\\
        msvc /nologo hooks\\core.obj hooks\\log.obj hooks\\ai.obj hooks\\jobs.obj hooks\\save.obj hooks\\saveformat.obj hooks\\clicks.obj hooks\\hooks_test.obj /Fehooks.exe \
            /link /SUBSYSTEM:CONSOLE /OPT:NOICF /MAP
    } >hooks.log 2>&1 || { grep -E 'error' hooks.log | head -30; exit 1; }
    wine hooks.exe || status=1
fi
exit $status
