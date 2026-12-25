// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Clicks against a fake mouse that behaves as the game's: every frame the building under the cursor goes to
// buildingSelected, which gives an order on the right button's release and selects on the left one's.

Character* clicker;
Building* badged; // the one building that has a badge
Building* worked; // the target of the job the panel is open for

bool badgeClick(RootObject* object)
{
    if (object != static_cast<RootObject*>(badged))
        return false;
    js::JobView job;
    if (js::viewJob(87, of(worked), job))
        js::toggle(clicker, job, js::TAKE, badged);
    return true;
}

// One frame of the game with the cursor over `under`.
void frame(PlayerInterface* player, Building* under, bool leftUp, bool rightUp)
{
    player->mLeftUp = leftUp;
    player->mRightUp = rightUp;
    const Ogre::Vector3 at(0, 0, 0);
    hooked<OrderFn>(addressOf(&PlayerInterface::buildingSelected))(player, under, at, false);
}

void clickCases()
{
    js::g_store.reset();
    js::forgetChanges();
    clicker = character("Cleo", true);
    worked = machine("Click farm", 300, record("Click farm", "30-clickfarm"), water, rice, 0);
    badged = box("Click tank", 40, record("Click tank", "31-clicktank"), water, 3);
    Building* plain = box("Plain tank", 60, record("Plain tank", "32-plaintank"), water, 3);
    job(clicker, 87, worked);
    PlayerInterface* player = blank<PlayerInterface>();
    std::string installed;
    js::installClicks(installed, &badgeClick);
    fresh();

    for (int i = 0; i < 100; ++i)
        frame(player, badged, false, false);
    check(count(fresh(), "MARK") == 0, "14: a hundred frames of hovering mark nothing");

    frame(player, badged, false, true);
    for (int i = 0; i < 100; ++i)
        frame(player, badged, false, false);
    std::string log = fresh();
    check(count(log, "MARK") == 1 && contains(log, "on=1") && fake::orders == 0,
          "14: a right click marks once and gives no order");

    frame(player, badged, true, false);
    for (int i = 0; i < 100; ++i)
        frame(player, badged, false, false);
    log = fresh();
    check(count(log, "MARK") == 1 && contains(log, "on=0") && fake::selections == 0,
          "14: a left click marks once and selects nothing");

    // the game also selects without a click: with the button held, and when cycling through the squad
    player->mLeftUp = false;
    hooked<SelectFn>(addressOf(&PlayerInterface::selectObject))(player, badged, false);
    check(count(fresh(), "MARK") == 0 && fake::selections == 1, "a selection without a click is the game's");

    frame(player, plain, true, false);
    check(count(fresh(), "MARK") == 0 && fake::selections == 2, "a building without a badge is selected");
    frame(player, plain, false, true);
    check(count(fresh(), "MARK") == 0 && fake::orders == 1, "and takes orders");
}
