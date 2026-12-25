# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# Wine environment for the compiler: its own prefix inside the toolchain, no windows, nothing left in the system.
# Sourced from bash; ROOT (this repository) must be set.
# toolchain/ and deps/ are not part of the repository: symlinks in ROOT, or KENSHI_BUILD_ROOT holding both.
EXT="${KENSHI_BUILD_ROOT:-$ROOT}"
if [ ! -d "$EXT/toolchain" ] || [ ! -d "$EXT/deps" ]; then
    echo "toolchain/ and deps/ not found in $EXT (set KENSHI_BUILD_ROOT)" >&2
    exit 1
fi
export WINEPREFIX="$EXT/toolchain/wineprefix"
export WINEARCH=win64
export WINEDEBUG=-all
export WINEDLLOVERRIDES="mscoree=;mshtml=;winemenubuilder.exe=d"
unset DISPLAY WAYLAND_DISPLAY
