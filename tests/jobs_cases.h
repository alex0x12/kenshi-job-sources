// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The panel's logic on the fake game. Included by hooks_test.cpp, inside its anonymous namespace.

void* const BASE_TOWN = (void*)0x1000;
void* const OTHER_TOWN = (void*)0x2000;
void* const OURS = (void*)0x3000;
void* const THEIRS = (void*)0x4000;

Building* at(Building* b)
{
    objects[b].town = BASE_TOWN;
    objects[b].faction = OURS;
    return b;
}
// A storage that accepts everything.
Building* chest(const char* name, float x, const char* id, GameData* held, int units)
{
    Building* b = at(building(name, x, record(name, id)));
    if (held)
        objects[b].stock.count[held] = units;
    return b;
}
bool has(const std::vector<Building*>& list, Building* b)
{
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i] == b)
            return true;
    return false;
}
js::JobView view(int type, Building* target)
{
    js::JobView v;
    js::viewJob(type, of(target), v);
    return v;
}
bool viewable(int type, const hand& target)
{
    js::JobView v;
    return js::viewJob(type, target, v);
}
js::Job stored(Character* hero, Building* target)
{
    js::Job j;
    js::g_store.find(js::toId(of(hero)), js::placeOf(target), j);
    return j;
}
bool stores(const js::Job& j, js::Side side, Building* b)
{
    return js::marked(j.marks(side), js::placeOf(b));
}

// lea rcx,[object]; call method  - as the game calls the screen projection
void callAt(unsigned char* code, int at, int object, int callee)
{
    const unsigned char bytes[] = { 0x48, 0x8D, 0x0D, 0, 0, 0, 0, 0xE8 };
    memcpy(code + at, bytes, sizeof bytes);
    *reinterpret_cast<int*>(code + at + 3) = object - (at + 7);
    *reinterpret_cast<int*>(code + at + 8) = callee - (at + 12);
}

// The first bytes of a function, with and without another plugin's hook on it.
void startCases()
{
    const unsigned char head[] = { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7 };
    unsigned char code[sizeof head];
    memcpy(code, head, sizeof head);
    check(js::startsAs(code, head, sizeof head), "the function as it is in the exe");
    code[0] = 0xE9; // AddHook: a jump over the first 5 bytes
    code[1] = 0x11;
    code[2] = 0x22;
    code[3] = 0x33;
    code[4] = 0x44;
    check(js::startsAs(code, head, sizeof head), "the same function hooked by another plugin");
    code[5] = 0x90;
    check(!js::startsAs(code, head, sizeof head), "a jump followed by other code is not it");
    memcpy(code, head, sizeof head);
    code[2] = 0x90;
    check(!js::startsAs(code, head, sizeof head), "other code without a jump is not it");
}

void instanceCases()
{
    unsigned char code[96] = { 0 };
    callAt(code, 0, 400, 40);
    code[40] = 0xE9; // a thunk to the method at 60
    *reinterpret_cast<int*>(code + 41) = 60 - 45;
    check(js::instanceFor(code, sizeof code, code + 60) == code + 400, "the object is found through a thunk");
    check(js::instanceFor(code, sizeof code, code + 40) == code + 400, "and when the thunk is the address known");
    check(js::instanceFor(code, sizeof code, code + 50) == 0, "no call of the method: no object");
    callAt(code, 13, 400, 60);
    check(js::instanceFor(code, sizeof code, code + 60) == code + 400, "callers that agree");
    callAt(code, 25, 500, 60);
    check(js::instanceFor(code, sizeof code, code + 60) == 0, "callers that disagree: no object");
}

void jobsCases()
{
    using js::TAKE;
    using js::STORE;
    js::g_store.reset();
    js::upkeepReset();
    fake::local.clear();
    fake::buildings.clear();

    GameData* water = record("Water", "j-water");
    GameData* rice = record("Rice", "j-rice");
    GameData* veg = record("Vegetables", "j-veg");
    GameData* beer = record("Grog", "j-grog");
    GameData* farmData = record("Rice farm", "j-farm");
    GameData* storeData = record("Water store", "j-store");

    Character* kim = character("Kim", true);
    objects[kim].faction = OURS;

    Building* farm = at(machine("Farm A", 1000, farmData, water, rice, 0));
    Building* farm2 = at(machine("Farm B", 1010, farmData, water, rice, 0));
    Building* farm3 = at(machine("Veg farm", 1020, record("Veg farm", "j-vfarm"), water, veg, 0));
    Building* waterStore = at(box("Water store", 1050, storeData, water, 0));
    Building* well = at(machine("Well", 1100, record("Well", "j-well"), 0, water, 4));
    Building* tank = at(box("Tank", 1200, record("Tank", "j-tank"), water, 8));
    Building* mixed = chest("Mixed chest", 1250, "j-mixed", water, 3);
    Building* empty = chest("Empty chest", 1255, "j-empty", 0, 0);
    Building* armour = chest("Armour chest", 1260, "j-armour", 0, 0);
    static_cast<StorageBuilding*>(static_cast<UseableStuff*>(armour))->specialItemTypesOnly = (itemType)3;
    Building* vegBox = at(box("Veg box", 1300, record("Veg box", "j-vegbox"), veg, 5));
    Building* riceBox = at(box("Rice box", 1400, record("Rice box", "j-ricebox"), rice, 0));
    Building* brewery = at(machine("Brewery", 1500, record("Brewery", "j-brew"), rice, beer, 0));
    Building* vein = at(machine("Vein", 1600, record("Vein", "j-vein"), 0, water, 9));
    vein->isFoliage = true;
    Building* unbuilt = at(box("Unbuilt tank", 1700, record("T2", "j-t2"), water, 5));
    unbuilt->_buildState.isComplete = false;
    Building* ruined = at(box("Ruined tank", 1800, record("T3", "j-t3"), water, 5));
    objects[ruined].destroyed = true;
    Building* elsewhere = at(box("Other town tank", 1900, record("T4", "j-t4"), water, 5));
    objects[elsewhere].town = OTHER_TOWN;
    Building* foreign = at(box("Foreign tank", 2000, record("T5", "j-t5"), water, 5));
    objects[foreign].faction = THEIRS;
    Building* faraway = at(box("Far tank", 20000, record("T6", "j-t6"), water, 5));
    Building* plain = at(building("Plain chest", 2100, record("Plain", "j-plain")));
    objects[plain].storage = false;

    // ---- which buttons a job row gets ----
    check(view(87, farm).canTake && view(87, farm).canStore, "a farm job offers both sides");
    check(!view(87, well).canTake && view(87, well).canStore, "a machine without raw material: store only");
    check(!view(152, farm).canTake && view(152, farm).canStore, "automatic machine: store only");
    check(view(124, waterStore).canTake && !view(124, waterStore).canStore, "hauling to: take only");
    check(view(124, mixed).anyInput && view(124, mixed).canTake, "hauling to a general chest");
    check(!viewable(93, of(farm)), "other job types have no button");
    check(!viewable(87, of(plain)), "a building workers cannot use has no button");
    hand nowhere;
    nowhere.type = (itemType)0;
    nowhere.index = 999999;
    check(!viewable(87, nowhere), "an unloaded target has no button");

    // ---- which buildings get a badge ----
    std::vector<Building*> list;
    const js::JobView farming = view(87, farm), hauling = view(124, waterStore);
    js::candidates(kim, farming, TAKE, list);
    check(has(list, well) && has(list, tank) && has(list, waterStore) && has(list, mixed) && has(list, empty),
          "take: machines that make it and storages that hold or accept it");
    check(!has(list, farm) && !has(list, farm2), "take: not the target nor its type");
    check(!has(list, vein), "take: not a natural vein");
    check(!has(list, unbuilt) && !has(list, ruined), "take: not unfinished or destroyed");
    check(!has(list, elsewhere) && !has(list, foreign) && !has(list, faraway), "take: only the same base");
    check(!has(list, vegBox) && !has(list, riceBox) && !has(list, armour) && !has(list, plain)
          && !has(list, brewery), "take: nothing that cannot give it");
    check(list.size() == 5, "take: five badges");

    js::candidates(kim, farming, STORE, list);
    check(has(list, riceBox) && has(list, brewery) && has(list, mixed) && has(list, empty),
          "store: storages that accept it and machines that need it");
    check(list.size() == 4, "store: nothing else, not a building of the target's type");

    js::candidates(kim, hauling, TAKE, list);
    check(has(list, well) && has(list, tank) && has(list, mixed) && has(list, empty) && list.size() == 4,
          "hauling to: sources of what the target accepts, not its own type");

    // ---- marking ----
    check(!js::hasMarks(kim, of(farm)), "nothing marked yet");
    js::toggle(kim, farming, TAKE, tank);
    js::Job j = stored(kim, farm);
    check(js::isMarked(kim, of(farm), TAKE, tank) && js::hasMarks(kim, of(farm)), "marked");
    check(!js::isMarked(kim, of(farm), STORE, tank), "only on its side");
    check(j.bound && !j.storageTarget && j.heroName == "Kim" && j.outputs.size() == 1 && j.outputs[0] == "j-rice",
          "the record knows the hero and what the target makes");
    check(j.take.size() == 1 && j.take[0].resources.size() == 1 && j.take[0].resources[0] == "j-water",
          "a storage mark remembers what it accepts");
    js::toggle(kim, farming, TAKE, mixed);
    js::toggle(kim, farming, TAKE, well);
    j = stored(kim, farm);
    check(j.take.size() == 3 && j.take[1].resources.empty(), "a general chest: anything");
    check(j.take.size() == 3 && j.take[2].resources.size() == 1 && j.take[2].resources[0] == "j-water",
          "a machine: what it makes");
    js::toggle(kim, farming, TAKE, mixed);
    js::toggle(kim, farming, TAKE, well);
    check(!js::isMarked(kim, of(farm), TAKE, mixed) && !js::isMarked(kim, of(farm), TAKE, well), "unmarked");

    objects[tank].faction = THEIRS;
    js::candidates(kim, farming, TAKE, list);
    check(has(list, tank), "a marked building keeps its badge so it can be unmarked");
    objects[tank].faction = OURS;

    js::toggle(kim, farming, STORE, riceBox);
    js::clearSide(kim, farming, TAKE);
    check(!js::isMarked(kim, of(farm), TAKE, tank) && js::isMarked(kim, of(farm), STORE, riceBox),
          "clear removes one side");
    js::clearSide(kim, farming, STORE);
    check(!js::hasMarks(kim, of(farm)), "and the record goes with the last mark");

    // ---- apply to all ----
    job(kim, 87, farm);
    job(kim, 87, farm2);
    job(kim, 87, farm3);
    job(kim, 124, waterStore);
    job(kim, 124, mixed);
    job(kim, 87, brewery);
    js::toggle(kim, farming, TAKE, tank);
    int changed = js::applyAll(kim, farming, TAKE);
    check(stores(stored(kim, farm2), TAKE, tank) && stores(stored(kim, farm3), TAKE, tank)
          && stores(stored(kim, waterStore), TAKE, tank), "apply to all: every job that takes water");
    check(!js::hasMarks(kim, of(brewery)) && !js::hasMarks(kim, of(mixed)),
          "apply to all: not other resources, not a general chest");
    check(changed == 3, "apply to all: three jobs changed");

    js::toggle(kim, farming, STORE, riceBox);
    js::applyAll(kim, farming, STORE);
    check(stores(stored(kim, farm2), STORE, riceBox), "apply to all on the store side");
    check(!stores(stored(kim, farm3), STORE, riceBox), "but not to a job that makes something else");
    check(stores(stored(kim, farm2), TAKE, tank), "and the other side is left alone");

    // a building of the target's own type is of no use to that job: the game never carries between those
    js::g_store.reset();
    js::toggle(kim, farming, TAKE, waterStore);
    js::applyAll(kim, farming, TAKE);
    check(!js::hasMarks(kim, of(waterStore)), "apply to all: no mark on a job whose target is of that type");
    check(stores(stored(kim, farm2), TAKE, waterStore), "apply to all: the others get it");

    // ---- tooltip ----
    std::string tip = js::describe(farming, TAKE, tank);
    check(contains(tip, "Tank") && contains(tip, "Water: 8"), "tooltip: name, resource, amount");
    objects[riceBox].full = true;
    tip = js::describe(farming, STORE, riceBox);
    check(contains(tip, "Rice box") && contains(tip, "Rice: 0 (full)"), "tooltip: full");
    objects[riceBox].full = false;
    check(!contains(js::describe(farming, STORE, riceBox), "full"), "tooltip: room again");
    check(!contains(js::describe(farming, TAKE, mixed), "Rice"), "tooltip: only what this side is about");

    // ---- upkeep ----
    static Character* squad[1];
    squad[0] = kim;
    ou->player = blank<PlayerInterface>();
    ou->player->playerCharacters.stuff = squad;
    ou->player->playerCharacters.count = 1;

    js::g_store.reset();
    js::upkeepReset();
    js::toggle(kim, farming, TAKE, tank);
    fresh();
    js::upkeep(1000);
    js::upkeep(5000);
    check(js::hasMarks(kim, of(farm)), "10: a job in the list is kept");
    std::vector<Task*> all = jobs[kim];
    jobs[kim].erase(jobs[kim].begin()); // the farm job
    js::upkeep(6000);
    check(js::hasMarks(kim, of(farm)), "10: one miss is not enough");
    js::upkeep(6500);
    check(js::hasMarks(kim, of(farm)), "10: nor two within a second");
    js::upkeep(7100);
    check(!js::hasMarks(kim, of(farm)), "10: forgotten after two misses a second apart");
    check(contains(fresh(), "\tFORGET\t"), "FORGET logged");
    jobs[kim] = all;

    js::toggle(kim, farming, TAKE, tank);
    jobs[kim].erase(jobs[kim].begin());
    ou->player->playerCharacters.count = 0;
    js::upkeep(10000);
    js::upkeep(12000);
    check(js::hasMarks(kim, of(farm)), "a hero who is not loaded loses nothing");
    ou->player->playerCharacters.count = 1;
    AI* mind = objects[kim].ai;
    objects[kim].ai = 0;
    js::upkeep(13000);
    js::upkeep(15000);
    check(js::g_store.all().size() == 1, "a hero whose job list cannot be read loses nothing");
    objects[kim].ai = mind;
    jobs[kim] = all;

    // read from a save after an import: other handles, nothing loaded at the old ones
    js::Jobs saved = js::g_store.all();
    check(saved.size() == 1, "one record");
    if (saved.size() != 1)
        return;
    saved[0].bound = false;
    saved[0].hero = js::Id(1, 9, 9, 777, 9);
    saved[0].outputs.clear();
    js::g_store.replace(saved);
    js::upkeepReset();
    js::upkeep(20000);
    j = stored(kim, farm);
    check(j.bound && j.hero == js::toId(of(kim)), "a record from a save finds its hero by name");
    check(j.outputs.size() == 1 && j.outputs[0] == "j-rice", "and learns what the target makes");

    saved = js::g_store.all();
    saved[0].target.id = js::Id(0, 9, 9, 888888, 9); // the handle leads nowhere and the job's target is not loaded
    saved[0].target.record = "j-gone";
    js::g_store.replace(saved);
    all = jobs[kim];
    jobs[kim].clear();
    hand unloaded;
    unloaded.type = (itemType)0;
    unloaded.index = 555555;
    Task* distant = new Task;
    distant->subject = unloaded;
    distant->type = 87;
    jobs[kim].push_back(distant);
    js::upkeepReset();
    js::upkeep(30000);
    js::upkeep(36000);
    js::upkeep(38000);
    check(js::g_store.all().size() == 1, "not forgotten while a target that could be it is not loaded");
    jobs[kim] = all;

    // the job lists of a game just loaded may still be filling up
    js::g_store.reset();
    js::toggle(kim, farming, TAKE, tank);
    all = jobs[kim];
    jobs[kim].clear();
    js::upkeepReset();
    js::upkeep(50000);
    js::upkeep(52000);
    js::upkeep(54000);
    check(js::hasMarks(kim, of(farm)), "right after a load nothing is forgotten");
    js::upkeep(55100);
    js::upkeep(56200);
    check(!js::hasMarks(kim, of(farm)), "and later it is");
    jobs[kim] = all;
    js::toggle(kim, farming, TAKE, tank);

    objects[kim].name = "Kimberly";
    js::upkeep(40000);
    check(js::g_store.all().size() == 1 && js::g_store.all()[0].heroName == "Kimberly", "a renamed hero keeps marks");
    objects[kim].name = "Kim";
    js::g_store.reset();
    jobs[kim].clear();
}
