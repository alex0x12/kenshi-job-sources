#!/usr/bin/env bash
# Job Sources. SPDX-License-Identifier: GPL-3.0-only
# make-mod.sh AUTHOR_FILE DESCRIPTION_FILE OUT.mod
# An empty mod with the header the launcher shows: file version 17, no dependencies, no records.
set -euo pipefail
export LC_ALL=C # ${#s} counts bytes

le32() {
    local n=$1 i
    for i in 1 2 3 4; do
        printf "\\x$(printf %02x $((n & 255)))"
        n=$((n >> 8))
    done
}
string() { le32 ${#1}; printf %s "$1"; }

author="$(cat "$1")"
description="$(cat "$2")"
{
    le32 17
    le32 $((30 + ${#author} + ${#description})) # header length
    le32 1                                      # mod version
    string "$author"
    string "$description"
    string ""                             # dependencies
    string ""                             # references
    printf '\x01\0\0\0\0\0\0\0\0\0'       # what the game's editor puts after them in a new mod
    le32 9                                # last id
    le32 0                                # records
} >"$3"
