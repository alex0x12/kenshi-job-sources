// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The marks travel with the game's saves, in JobSources.txt in the save's folder. Main thread only.
#pragma once

#include "plugin.h"

namespace js
{
    // Turns the rules off when marks of one game could act in another.
    void installSave(std::string& report);
}
