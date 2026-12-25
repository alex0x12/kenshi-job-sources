// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Clicks in the world while buildings carry badges. Main thread only.
#include "clicks.h"

#include <kenshi/PlayerInterface.h>

// Set by PlayerInterface::update for the one frame in which the button was released.
static_assert(offsetof(PlayerInterface, mLeftUp) == 0x2F1, "PlayerInterface::mLeftUp");
static_assert(offsetof(PlayerInterface, mRightUp) == 0x2F3, "PlayerInterface::mRightUp");

namespace js
{
    namespace
    {
        typedef void (*SelectFn)(PlayerInterface*, RootObject*, bool);
        typedef bool (*OrderFn)(PlayerInterface*, Building*, const Ogre::Vector3&, bool);

        SelectFn o_select;
        OrderFn o_order;
        BadgeClick g_click;

        // In selection mode a click on a building with a badge (either button) marks it instead. Both functions
        // hooked here are also called without a click (buildingSelected on every frame for the building under
        // the cursor), so the button's release is what makes it one.
        bool clickedBadged(RootObject* object)
        {
            try
            {
                return object && g_click(object);
            }
            catch (...) { fail("click"); }
            return false;
        }

        void h_select(PlayerInterface* self, RootObject* object, bool modifier)
        {
            if (!(self->mLeftUp && clickedBadged(object)))
                o_select(self, object, modifier);
        }

        bool h_order(PlayerInterface* self, Building* building, const Ogre::Vector3& position, bool interiors)
        {
            if (self->mRightUp && clickedBadged(building))
                return true;
            return o_order(self, building, position, interiors);
        }
    }

    void installClicks(std::string& report, BadgeClick click)
    {
        g_click = click;
        install(report, "selectObject", &PlayerInterface::selectObject, &h_select, &o_select);
        install(report, "buildingSelected", &PlayerInterface::buildingSelected, &h_order, &o_order);
    }
}
