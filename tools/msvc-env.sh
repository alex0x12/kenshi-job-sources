# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# Visual C++ 2010 SP1 x64 (cl 16.00.40219) under Wine. Sourced from bash; ROOT must be set.
source "$ROOT/tools/wine-env.sh"
TC="$EXT/toolchain"
VC86="$TC/msi/kb86/Program Files/Microsoft Visual Studio 10.0/VC"       # CRT/STL headers and libs
VC64="$TC/msi/kb/Program Files(64)/Microsoft Visual Studio 10.0/VC"     # x64 cl/link
SDK="$TC/msi/build/Program Files/Microsoft SDKs/Windows/v7.1"
CL_EXE="$VC64/bin/amd64/cl.exe"
CRT="$TC/msi/kb/Win/System64"

win() { winepath -w "$1"; }
export INCLUDE="$(win "$ROOT/tools/include");$(win "$VC86/include");$(win "$SDK/Include");$(win "$EXT/deps/KenshiLib/Include");$(win "$EXT/deps/KenshiLib/Include/ogre");$(win "$EXT/deps/KenshiLib/Include/mygui");$(win "$TC/x-boost")"
export LIB="$(win "$VC86/lib/amd64");$(win "$SDK/Lib/x64");$(win "$EXT/deps/KenshiLib/Libraries");$(win "$TC/x-boost/stage/lib")"
export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;msvcr100=n,b;msvcp100=n,b"

# cl starts link from its own directory; its msvcr100.dll is put next to it once.
[ -f "$VC64/bin/amd64/msvcr100.dll" ] || cp "$CRT/msvcr100.dll" "$VC64/bin/amd64/"
msvc() { wine "$CL_EXE" "$@"; }
