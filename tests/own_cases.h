// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// What goes into the hero's own machines: the game offers them before any storage. Included by hooks_test.cpp.

GameData* r_rice;
GameData* r_water;
GameData* r_sake;
GameData* r_meal;
Character* rei;
Character* bea;
Building *kitchen, *still, *paddy, *ricebox, *tap, *tap2, *sakeNear, *sakeFar;

// The search behind "where to put", with the hands (the game asks findResourceDestinationForMe) or without
// them (the scores of emptying a building); `about` 0: no building is named. No place found: 0.
Building* where(Character* hero, Building* about, bool includeHands = true)
{
    wanted = 0;
    AI* ai = objects[hero].ai;
    const hand what = about ? of(about) : hand();
    hand out;
    const bool found = includeHands
        ? hooked<FindFn>(addressOf(&AI::findResourceDestinationForMe))(ai, what, out, false) > 0
        : ai->findResourceDestinationFor(what, out, false);
    return found ? out.getBuilding() : 0;
}

typedef void (*Steps)();
Steps g_steps;
void runSteps(AITaskSytem*) { g_steps(); }

// A plan for the job on `subject`, built as the game does it: `steps` happen inside runGOAP.
void plan(Character* hero, Building* subject, Steps steps)
{
    static Task t;
    t.type = 87;
    t.subject = subject ? of(subject) : hand();
    g_steps = steps;
    inPlan = &runSteps;
    objects[hero].ai->taskSystemAI->runGOAP(reinterpret_cast<Tasker*>(&t), false, false);
    inPlan = 0;
}
// The game drops the goal when a step is done.
void dropGoal(Character* hero)
{
    AITaskSytem* tasks = objects[hero].ai->taskSystemAI;
    tasks->currentGoal.taskData = 0;
    tasks->currentGoal.subject.setNull();
}

void fetchRice() { action(rei, 92, of(ricebox)); }
void fetchRiceAndWater()
{
    action(rei, 92, of(ricebox));
    action(rei, 247, of(tap));
}
void harvest() { action(rei, 92, of(paddy)); }
void fetchOtherWater() { action(rei, 92, of(tap2)); }

bool forStill(GameData* item)
{
    return js::samePlace(js::g_store.carriedFor(js::toId(of(rei)), item->stringID), js::placeOf(still));
}
bool forNothing(GameData* item)
{
    return js::g_store.carriedFor(js::toId(of(rei)), item->stringID).id.none();
}
void forgetCargo()
{
    plan(rei, ricebox, &fetchRice); // a take for something that is no job of the hero
    plan(rei, 0, &fetchRiceAndWater);
    dropGoal(rei);
}

Building* g_found;
void askFromBox() { g_found = where(rei, ricebox, false); }
void askFromPaddy() { g_found = where(rei, paddy, false); }

// ---- in the middle of the game's search ----

int g_seen, g_seenOther;
void countJobs(AI* ai)
{
    g_seen = ai->taskSystemAI->getPermajobCount();
    g_seenOther = objects[bea].ai->taskSystemAI->getPermajobCount();
}
int seenBy(Character* hero, Building* about, bool includeHands = true)
{
    g_seen = g_seenOther = -1;
    inSearch = &countJobs;
    where(hero, about, includeHands);
    inSearch = 0;
    return g_seen;
}
void breakOff(AI*) { throw 1; }

// The action just given once more, as another task object.
bool again(Character* hero, int type, const hand& subject)
{
    Task* t = new Task;
    t->type = type;
    t->subject = subject;
    return act(hero, *t);
}

__declspec(noinline) ContainerItem* backpack() // noinline: see fake::Obj
{
    return object<ContainerItem>("Backpack", (itemType)2, sizeof(ContainerItem), Ogre::Vector3(0, 0, 0), 0);
}

bool g_stubbed;
void vanish(AI* ai) // the main thread takes the jobs away between the count and the data
{
    AITaskSytem* tasks = ai->taskSystemAI;
    const int count = tasks->getPermajobCount();
    std::vector<Task*> kept = jobs[rei];
    jobs[rei].clear();
    g_stubbed = count > 0;
    for (int i = 0; i < count; ++i)
    {
        const char* data = reinterpret_cast<const char*>(tasks->getPermajobData(i));
        g_stubbed = g_stubbed && data && !reinterpret_cast<const hand*>(data + 0x10)->getBuilding();
    }
    jobs[rei] = kept;
}

bool fullList(Character* hero)
{
    AITaskSytem* tasks = objects[hero].ai->taskSystemAI;
    if (tasks->getPermajobCount() != (int)jobs[hero].size())
        return false;
    for (size_t i = 0; i < jobs[hero].size(); ++i)
        if (tasks->getPermajobData((int)i) != reinterpret_cast<const Tasker*>(jobs[hero][i]))
            return false;
    return true;
}

void ownCases()
{
    std::string report_;
    js::installAi(report_); // the fault cases above left a rule off
    check(contains(report_, "findResourceDestinationFor=ok") && contains(report_, "runGOAP=ok")
          && contains(report_, "getPermajobCount=ok") && contains(report_, "getPermajobData=ok") && js::g_hideRules,
          "16: the four hooks are in place");
    js::g_store.reset();
    js::forgetChanges();
    fake::local.clear();
    fake::buildings.clear();

    r_rice = record("Rice", "o-rice");
    r_water = record("Water", "o-water");
    r_sake = record("Sake", "o-sake");
    r_meal = record("Meal", "o-meal");
    rei = character("Rei", true);
    bea = character("Bea", true);

    // The hero stands at 0. Kitchen and Still are near, the marked rice box is far.
    kitchen = machine("Kitchen", 40, record("Kitchen", "o-kitchen"), r_rice, r_meal, 0);
    still = machine("Sake Still", 50, record("Sake Still", "o-still"), r_rice, r_sake, 0);
    objects[still].inputs.push_back(slot(r_water));
    paddy = machine("Paddy", 300, record("Paddy", "o-paddy"), r_water, r_rice, 0);
    ricebox = box("Rice store", 400, record("Rice store", "o-box"), r_rice, 10);
    tap = box("Tap", 200, record("Tap", "o-tap"), r_water, 10);
    tap2 = box("Tap two", 210, record("Tap two", "o-tap2"), r_water, 10);
    sakeNear = box("Near cellar", 10, record("Near cellar", "o-sb1"), r_sake, 0);
    sakeFar = box("Far cellar", 500, record("Far cellar", "o-sb2"), r_sake, 0);
    job(rei, 87, kitchen);
    job(rei, 87, still);
    job(rei, 87, paddy);
    job(bea, 87, still);
    job(bea, 87, paddy);

    // ---- 11: no marks ----
    Stock& hands = objects[rei].stock;
    hands.count[r_rice] = 5;
    fresh();
    check(where(rei, 0) == kitchen, "the game's own order: a machine of the job list takes the rice first");
    check(seenBy(rei, 0) == 3, "11: no marks, the whole job list");
    check(fresh().empty(), "11: not a line in the log");

    // ---- 1, 2, 3 ----
    mark(rei, paddy, js::STORE, ricebox);
    fresh();
    check(where(rei, 0) == ricebox, "1: unmarked machines of the job list get no rice");
    std::string log = fresh();
    check(count(log, "HIDE") == 2 && contains(log, "from=-") && contains(log, "hands=1") && contains(log, "item=Rice")
          && contains(log, "hidden=Sake Still@50,0") && contains(log, "hidden=Kitchen@40,0"), "HIDE lines");
    where(rei, 0);
    check(count(fresh(), "HIDE") == 0, "HIDE is not repeated");
    hands.count[r_rice] = 0;
    objects[rei].backpack = backpack();
    objects[objects[rei].backpack].stock.count[r_rice] = 3;
    check(where(rei, 0) == ricebox, "1: the same for rice in the backpack");
    objects[rei].backpack = 0;
    hands.count[r_rice] = 5;
    objects[ricebox].full = true;
    check(where(rei, 0) == 0, "2: the marked box full: nowhere");
    objects[ricebox].full = false;
    objects[ricebox].unreachable = true;
    check(where(rei, 0) == 0, "2: the marked box out of reach: nowhere");
    objects[ricebox].unreachable = false;
    mark(rei, paddy, js::STORE, still);
    check(where(rei, 0) == still && seenBy(rei, 0) == 2, "3: a marked machine is offered, and stays in the list");
    mark(rei, paddy, js::STORE, still, false);

    // ---- 4, 5, 6: what was fetched for a machine ----
    plan(rei, still, &fetchRice);
    dropGoal(rei);
    check(forStill(r_rice), "4: rice taken for the Still");
    check(where(rei, paddy) == still, "4: it goes to the Still, though the game asks about an empty paddy");
    check(where(rei, 0) == still, "4: and when the game names no building");
    check(seenBy(rei, 0) == 2, "4: the kitchen, which also wants rice, is not offered");
    objects[paddy].stock.count[r_rice] = 3;
    check(where(rei, paddy) == ricebox, "5: the paddy is being emptied, the rice gets mixed: the marks act");
    plan(rei, paddy, &harvest);
    dropGoal(rei);
    objects[paddy].stock.count[r_rice] = 0;
    check(forNothing(r_rice), "6: harvesting an own machine forgets");
    check(where(rei, 0) == ricebox, "6: and the rice goes where marked");

    // ---- the game takes a machine from a job of any type, and one may stand in several slots ----
    Building* press = machine("Press", 30, record("Press", "o-press"), r_rice, r_meal, 0);
    job(rei, 200, press);
    job(rei, 200, press);
    check(where(rei, 0) == ricebox && seenBy(rei, 0) == 1, "a machine of another job type, in two slots, is left out");
    plan(rei, press, &fetchRice);
    dropGoal(rei);
    check(where(rei, 0) == press, "and what is fetched for it goes into it");
    jobs[rei].pop_back();
    jobs[rei].pop_back();
    fake::local.pop_back();

    // ---- 7: two ingredients ----
    plan(rei, still, &fetchRiceAndWater);
    dropGoal(rei);
    check(forStill(r_rice) && forStill(r_water), "7: rice, then water for the Still: both remembered");
    action(rei, 92, of(ricebox)); // no goal, no plan: what it is for is not known
    check(forNothing(r_rice) && forStill(r_water), "a take for an unknown target forgets its own items only");
    goal(rei, 87, of(still));
    action(rei, 92, of(ricebox));
    check(forStill(r_rice), "outside a plan the goal says what the take is for");
    goal(rei, 87, of(tap2));
    action(rei, 92, of(ricebox));
    check(forNothing(r_rice), "a target that is no job forgets");
    goal(rei, 87, of(still)); // left over from the last step
    action(rei, 92, of(ricebox));
    plan(rei, 0, &fetchRice);
    check(forNothing(r_rice), "inside a plan only its own target counts, even an empty one");
    dropGoal(rei);

    // ---- 8, 9: the checks before emptying a building ----
    hands.count[r_rice] = 0;
    check(where(rei, ricebox, false) != 0, "8: emptying the rice store has somewhere to go");
    check(seenBy(rei, ricebox, false) == 3, "8: and that check leaves no machine out");
    g_found = 0;
    plan(rei, still, &askFromBox);
    check(g_found != 0, "8: also while the plan for the Still is built");
    objects[paddy].stock.count[r_rice] = 3;
    objects[ricebox].full = true;
    g_found = still;
    plan(rei, paddy, &askFromPaddy);
    check(g_found == 0, "9: the plan for the paddy: the marked box is full, its rice has no place");
    plan(rei, still, &askFromPaddy);
    check(g_found == still, "9: the plan for the Still: the Still takes it");
    objects[ricebox].full = false;
    objects[paddy].stock.count[r_rice] = 0;
    dropGoal(rei);

    // ---- 10: what has no marks ----
    hands.count[r_water] = 5;
    check(where(rei, 0) == still && seenBy(rei, 0) == 3, "10: water has no marks: machines as in the game");
    objects[still].full = true;
    check(where(rei, 0) == paddy, "10: the paddy too");
    objects[still].full = false;
    check(seenBy(rei, paddy) == 3, "10: an empty paddy brings no rice into the search: nothing is left out over it");
    hands.count[r_water] = 0;
    hands.count[r_rice] = 5;

    // ---- 12: only inside the search, only for the owner ----
    check(fullList(rei), "12: outside the search the job list is whole");
    check(seenBy(rei, 0) == 1 && g_seenOther == 2, "13: another hero's list is not touched");
    check(fullList(rei), "12: and whole again after it");
    inSearch = &breakOff;
    bool thrown = false;
    try { where(rei, 0); }
    catch (...) { thrown = true; }
    inSearch = 0;
    check(thrown && fullList(rei), "12: whole after a fault inside the search too");
    mark(rei, still, js::STORE, sakeFar);
    hands.count[r_sake] = 1;
    objects[ricebox].full = true;
    check(where(rei, 0) == sakeFar, "12: inside the search the plugin still sees all jobs: the hidden Still's marks act");
    objects[ricebox].full = false;
    hands.count[r_sake] = 0;
    mark(rei, still, js::STORE, sakeFar, false);

    // ---- 13: two heroes ----
    mark(bea, paddy, js::STORE, ricebox);
    plan(rei, still, &fetchRice);
    dropGoal(rei);
    objects[bea].stock.count[r_rice] = 5;
    check(where(rei, 0) == still && where(bea, 0) == ricebox, "13: what one hero carries does not excuse another");

    // ---- 14: a job removed under the search ----
    forgetCargo();
    g_stubbed = false;
    inSearch = &vanish;
    where(rei, 0);
    inSearch = 0;
    check(g_stubbed, "14: a vanished slot reads as a job without a target, never as null");

    // ---- 15: the log ----
    mark(rei, paddy, js::TAKE, tap);
    js::forgetChanges();
    fresh();
    action(rei, 92, of(tap2));
    check(count(fresh(), "LEAK") == 0, "15: the target of a take is unknown: not judged");
    goal(rei, 87, of(paddy)); // the goal of the step before
    plan(rei, still, &fetchRice);
    js::forgetChanges();
    fresh();
    plan(rei, still, &fetchOtherWater);
    log = fresh();
    check(count(log, "LEAK") == 0, "15: the first step of a plan knows its job: no false leak from the old goal");
    check(count(log, "STEP") == 1 && contains(log, "task=92") && contains(log, "at=Tap two@210,0")
          && contains(log, "job=Sake Still@50,0") && contains(log, "for=") && contains(log, "Rice>Sake Still@50,0"),
          "STEP line");
    plan(rei, still, &fetchOtherWater);
    check(count(fresh(), "STEP") == 0, "the same step again is written once");
    plan(rei, still, &fetchRice);
    check(count(fresh(), "STEP") == 1, "another step is written");
    plan(rei, still, &fetchOtherWater);
    check(count(fresh(), "STEP") == 1, "and the first one again after it");

    plan(rei, paddy, &fetchOtherWater);
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "dir=take") && contains(log, "job=Paddy@300,0"),
          "15: a real take from an unmarked source is still reported");

    plan(rei, still, &fetchRice);
    dropGoal(rei);
    js::forgetChanges();
    fresh();
    action(rei, 93, of(still));
    check(count(fresh(), "LEAK") == 0, "15: putting into the Still what was fetched for it is no leak");
    action(rei, 93, of(kitchen));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "dir=store") && contains(log, "at=Kitchen@40,0"),
          "15: into another machine it is");
    forgetCargo();
    js::forgetChanges();
    fresh();
    action(rei, 93, of(still));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "dir=store"), "15: and into the Still without having fetched for it");

    // ---- a repeated action: the game deletes the task it was given ----
    forgetCargo();
    action(rei, 92, of(ricebox)); // no goal yet: for no machine
    goal(rei, 87, of(still));
    js::forgetChanges();
    fresh();
    check(!again(rei, 92, of(ricebox)), "a repeat is refused, and the game's answer is passed on");
    log = fresh();
    check(forStill(r_rice), "a repeated take is remembered, although its task is gone");
    check(count(log, "STEP") == 1 && contains(log, "task=92") && contains(log, "at=Rice store@400,0")
          && contains(log, "job=Sake Still@50,0"), "and its step is written");
    action(rei, 93, of(kitchen));
    js::forgetChanges();
    fresh();
    again(rei, 93, of(kitchen));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "task=93") && contains(log, "at=Kitchen@40,0"),
          "a repeated step past the marks is reported as what it is");
    check(count(log, "ERR") == 0, "without a fault");
    const int given_ = actions;
    badMatch = true;
    action(rei, 92, of(ricebox));
    badMatch = false;
    check(actions == given_ + 1 && contains(fresh(), "where=action"), "an unreadable task still reaches the game");
    forgetCargo();
    js::forgetChanges();

    // ---- 16: a hook missing ----
    void* const needed[] = { addressOf(&AI::findResourceDestinationFor), addressOf(&AITaskSytem::runGOAP),
                             addressOf(&OrdersReceiver::getPermajobCount),
                             addressOf(&OrdersReceiver::getPermajobData),
                             // without it nothing is remembered and the rice would go round in circles
                             addressOf(static_cast<bool (CharBody::*)(Tasker*)>(&CharBody::_NV_setCurrentAction)) };
    for (size_t i = 0; i < sizeof needed / sizeof *needed; ++i)
    {
        refuse = needed[i];
        report_.clear();
        js::installAi(report_);
        std::ostringstream what;
        what << "16: without hook " << i << " the rule is off, the others are on";
        check(!js::g_hideRules && js::g_takeRules && js::g_storeRules && contains(report_, "=FAIL")
              && where(rei, 0) == kitchen, what.str().c_str());
    }
    refuse = 0;
    report_.clear();
    js::installAi(report_);
    check(js::g_hideRules && where(rei, 0) == ricebox, "16: and on again");

    js::g_storeRules = false;
    check(where(rei, 0) == kitchen, "16: with the store rules off, nothing is hidden");
    js::g_storeRules = true;
    js::g_store.reset();
}
