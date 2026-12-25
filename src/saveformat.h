// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The text of JobSources.txt and its place in a save folder. Nothing here calls the game.
#pragma once

#include "core.h"

namespace js
{
    std::string serialize(const Jobs& jobs);
    // Appends what could be read to `jobs`; returns the number of lines that had to be skipped.
    int parse(const std::string& text, Jobs& jobs);

    std::wstring widen(const std::string& utf8);
    // `location` and `name` as the game gives them to saveGame: the save folder, with a trailing separator.
    std::wstring savePath(const std::string& location, const std::string& name);

    // Through a temporary file, so a half-written file never replaces a good one.
    bool writeFile(const std::wstring& path, const std::string& text);
    // False when there is no file or it cannot be read.
    bool readFile(const std::wstring& path, std::string& text);
    // True when no file is left.
    bool removeFile(const std::wstring& path);
}
