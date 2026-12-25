# Job Sources. SPDX-License-Identifier: GPL-3.0-only
"""Every import of the DLL must exist among the exports of the DLLs in the game folder.

Usage: python3 -I check_imports.py PLUGIN.dll GAME_DIR   (runs nothing, only reads)
"""
import os
import re
import subprocess
import sys


def dump(path):
    return subprocess.run(["objdump", "-p", path], capture_output=True, text=True, check=True).stdout


imports, dll = {}, None
for line in dump(sys.argv[1]).splitlines():
    m = re.match(r"\s*DLL Name: (\S+)", line)
    if m:
        dll = m.group(1)
        imports[dll] = []
        continue
    m = re.match(r"\s*[0-9a-f]+\s+(?:<none>\s+)?[0-9a-f]+\s+(\S+)$", line)
    if m and dll:
        imports[dll].append(m.group(1))

bad = 0
for dll, names in imports.items():
    path = os.path.join(sys.argv[2], dll)
    if not os.path.exists(path):
        print(f"{dll}: {len(names)} импортов, системная (в папке игры нет)")
        continue
    exports = set(re.findall(r"^\s*\[\s*\d+\]\s.*?\s(\S+)$", dump(path), re.M))
    missing = [n for n in names if n not in exports]
    bad += len(missing)
    print(f"{dll}: {len(names)} импортов, нет в игре: {len(missing)}")
    for n in missing:
        print("   ", n)
sys.exit(1 if bad or not imports else 0)
