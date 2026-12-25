#!/usr/bin/env bash
# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# One command: from src/ and mod/ to the ready mod folder build/JobSources/.
# The compiler and dependencies are found by tools/wine-env.sh (toolchain/, deps/ or KENSHI_BUILD_ROOT).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$ROOT/tools/msvc-env.sh"

OUT="$ROOT/build/JobSources"
OBJ="$ROOT/build/obj"
rm -rf "$OUT" "$OBJ"
mkdir -p "$OUT" "$OBJ"
cp "$ROOT"/src/* "$OBJ/"

cd "$OBJ"
# The Release switches of the KenshiLib examples; /EHa so that catch also sees access violations.
msvc /nologo /W3 /O2 /Oi /Gy /GL /MD /EHa /DNDEBUG /D_WINDLL /DUNICODE /D_UNICODE /MP \
    *.cpp /Fe"JobSources.dll" /LD /link /LTCG /OPT:REF /OPT:ICF /MAP /MANIFEST:NO KenshiLib.lib MyGUIEngine_x64.lib \
    >build.log 2>&1 || { grep -E 'error|warning LNK' build.log | head -30; exit 1; }
grep -E 'warning' build.log | head -20 || true

cp JobSources.dll "$OUT/"
cp "$ROOT"/mod/* "$OUT/"
# An empty mod: file version 17, a 30-byte header without dependencies, no records.
printf '\x11\0\0\0\x1e\0\0\0\x01\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\x01\0\0\0\0\0\0\0\0\0\x09\0\0\0\0\0\0\0' \
    >"$OUT/JobSources.mod"

echo "Ready: $OUT"
ls -l "$OUT"
sha256sum "$OUT/JobSources.dll" | cut -d' ' -f1
