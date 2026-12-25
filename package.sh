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
stage="$ROOT/build/package" # the archives are made and checked here, then moved to dist/
mod="$stage/JobSources-$version.zip"
source="$stage/JobSources-$version-source.zip"

rm -rf "$stage" "$ROOT/dist"
bash build.sh
mkdir -p "$stage/JobSources" "$stage/check" "$ROOT/dist"
cp build/JobSources/{JobSources.dll,JobSources.ini,JobSources.mod,RE_Kenshi.json} "$stage/JobSources/"
cp LICENSE "$stage/JobSources/LICENSE.txt"
(cd "$stage" && zip -qrX "$mod" JobSources) # -X: no user or group ids
git archive --format=zip --prefix="JobSources-$version/" -o "$source" HEAD

# Nothing of this machine goes out: no user name and no folder of it, neither in the files nor in the DLL.
unzip -q "$mod" -d "$stage/check/mod"
unzip -q "$source" -d "$stage/check/source"
if grep -rniaF -e "$(id -un)" -e "$HOME" -e "$ROOT" "$stage/check"; then
    echo "package.sh: the lines above name this machine or its user; no archives made" >&2
    exit 1
fi

mv "$mod" "$source" "$ROOT/dist/"
for archive in "$ROOT/dist/"*.zip; do
    echo "== $archive"
    unzip -Z1 "$archive"
    sha256sum "$archive" | cut -d' ' -f1
done
