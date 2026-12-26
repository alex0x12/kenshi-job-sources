#!/usr/bin/env bash
# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# Compares the vtable offsets in the listing with those in the function names of vtcheck.cpp.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$ROOT/tools/msvc-env.sh"
mkdir -p "$ROOT/build/vtcheck"
cp "$ROOT/tools/vtcheck.cpp" "$ROOT/build/vtcheck/"
cd "$ROOT/build/vtcheck"
msvc /nologo /c /O2 /MD /EHa /DNDEBUG /DUNICODE /D_UNICODE /FA vtcheck.cpp >cl.log 2>&1 || { cat cl.log; exit 1; }

python3 -I - vtcheck.asm <<'EOF'
import re, sys
asm = open(sys.argv[1], errors="replace").read()
procs = re.findall(r"^(vt_\w+)_0x([0-9A-F]+)\s+PROC(.*?)^\1_0x\2\s+ENDP", asm, re.M | re.S)
assert len(procs) == 17, len(procs)
bad = 0
for name, want, body in procs:
    # The first indirect jump through the table: call/jmp QWORD PTR [reg+N] (N decimal or hex with h).
    m = re.search(r"\b(?:call|jmp|rex_jmp)\s+QWORD PTR \[r\w+(?:\+(\w+))?\]", body)
    got = None
    if m:
        t = m.group(1) or "0"
        got = int(t[:-1], 16) if t.endswith("H") else int(t)
    ok = got == int(want, 16)
    bad += not ok
    print(f"{name[3:]:24} expected 0x{int(want, 16):X}, in code {hex(got) if got is not None else '?'}  {'OK' if ok else 'MISMATCH'}")
sys.exit(1 if bad else 0)
EOF
