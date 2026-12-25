#!/usr/bin/env bash
# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# tools/make-mod.sh: the header the Kenshi launcher shows. Run by tests/run.sh.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIR="$ROOT/build/tests-mod"
rm -rf "$DIR"
mkdir -p "$DIR"
cd "$DIR"
passed=0
failed=0
same() { # expected on stdin
    if cmp -s - "$1"; then passed=$((passed + 1)); else failed=$((failed + 1)); echo "FAIL $2"; fi
}
make() { bash "$ROOT/tools/make-mod.sh" "$@" || true; }

: >empty
make empty empty empty.mod
# The file as it was before it had an author: version 17, a 30-byte header without dependencies, no records.
same empty.mod "mod: no author and no description give the empty mod" \
    < <(printf '\x11\0\0\0\x1e\0\0\0\x01\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\x01\0\0\0\0\0\0\0\0\0\x09\0\0\0\0\0\0\0')

# 2 and 300 bytes; the description starts with a two-byte letter and ends with a newline that is not part of it.
tail="$(printf 'x%.0s' {1..298})"
echo ab >author
printf '\xc3\xa9%s\n' "$tail" >description
make author description full.mod
same full.mod "mod: author and description with their lengths in bytes" \
    < <(printf '\x11\0\0\0\x4c\x01\0\0\x01\0\0\0\x02\0\0\0ab\x2c\x01\0\0\xc3\xa9%s\0\0\0\0\0\0\0\0\x01\0\0\0\0\0\0\0\0\0\x09\0\0\0\0\0\0\0' "$tail")

echo "mod: passed $passed, failed $failed"
[ "$failed" = 0 ]
