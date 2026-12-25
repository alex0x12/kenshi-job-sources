// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The button in the job list and the selection mode. Main thread only.
#pragma once

#include "plugin.h"

namespace js
{
    // Also runs the upkeep of the marks from the game's main loop, with or without the button.
    void installUi(std::string& report);
    void closeSelection(); // before a load or a new game
}
