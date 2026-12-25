// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Clicks in the world while buildings carry badges. Main thread only.
#pragma once

#include "plugin.h"

namespace js
{
    // Marks or unmarks the badged building that was clicked; false: not one of them, the game gets the click.
    typedef bool (*BadgeClick)(RootObject*);
    void installClicks(std::string& report, BadgeClick click);
}
