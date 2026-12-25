#!/usr/bin/env bash
# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# Release archives of a committed state: dist/JobSources-<VERSION>.zip and dist/JobSources-<VERSION>-source.zip.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
if [ -n "$(git status --porcelain)" ]; then
    echo "package.sh: commit first, the archives are made of HEAD" >&2
    exit 1
fi
version="$(cat VERSION)"
mod="$ROOT/dist/JobSources-$version.zip"
source="$ROOT/dist/JobSources-$version-source.zip"
stage="$ROOT/build/package"

bash build.sh
rm -rf "$stage" "$mod" "$source"
mkdir -p "$stage/JobSources" "$ROOT/dist"
cp build/JobSources/{JobSources.dll,JobSources.ini,JobSources.mod,RE_Kenshi.json} "$stage/JobSources/"
cp LICENSE "$stage/JobSources/LICENSE.txt"
(cd "$stage" && zip -qrX "$mod" JobSources) # -X: no user or group ids
git archive --format=zip --prefix="JobSources-$version/" -o "$source" HEAD

# Nothing of this machine goes out: no user name and no folder of it, neither in the files nor in the DLL.
unzip -q "$mod" -d "$stage/check/mod"
unzip -q "$source" -d "$stage/check/source"
if grep -rniaF -e "$(id -un)" -e "$HOME" -e "$ROOT" "$stage/check"; then
    rm -f "$mod" "$source"
    echo "package.sh: the lines above name this machine or its user; no archives made" >&2
    exit 1
fi

for archive in "$mod" "$source"; do
    echo "== $archive"
    unzip -Z1 "$archive"
    sha256sum "$archive" | cut -d' ' -f1
done
