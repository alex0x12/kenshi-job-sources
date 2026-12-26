// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The plugin's own objects against the fake game: what each hook does to the game's answer.
#include "check.h"
#include "world.h"
#include "../src/jobs.h"
#include "../src/save.h"
#include "../src/saveformat.h"

#include <fstream>

using namespace fake;

namespace js
{
    void closeSelection() { ++fake::closes; } // the interface is not part of the stand
}

namespace
{
    std::string g_dir;
    size_t g_mark;

    std::string fresh() // log lines written since the last call
    {
        std::ifstream f((g_dir + "JobSources.log").c_str(), std::ios::binary);
        std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::string tail = all.substr(g_mark);
        g_mark = all.size();
        return tail;
    }
    int count(const std::string& log, const char* event)
    {
        const std::string key = std::string("\t") + event + "\t";
        int n = 0;
        for (size_t at = log.find(key); at != std::string::npos; at = log.find(key, at + 1))
            ++n;
        return n;
    }
    bool contains(const std::string& log, const char* text) { return log.find(text) != std::string::npos; }

    GameData* water;
    GameData* rice;
    GameData* veg;

    js::Job jobFor(Character* hero, Building* target)
    {
        js::Job j;
        j.hero = js::toId(of(hero));
        j.heroName = objects[hero].name;
        j.bound = true;
        j.target = js::placeOf(target);
        Obj& o = objects[target];
        j.storageTarget = !o.production;
        if (o.production)
            j.outputs = js::Resources(1, o.output->stringID);
        return j;
    }
    // What marking in the interface records.
    void mark(Character* hero, Building* target, js::Side side, Building* b, bool on = true)
    {
        js::Mark m;
        m.place = js::placeOf(b);
        const js::Facts facts(b);
        std::vector<GameData*> list = side == js::STORE ? facts.inputs : facts.production ? facts.outputs : facts.inputs;
        if (!(facts.anyInput && !facts.production))
            m.resources = js::sids(list);
        js::g_store.setMark(jobFor(hero, target), side, m, on);
    }

    // The source the AI gets for `item` of the job on `target`.
    Building* source(Character* hero, Building* target, GameData* item)
    {
        wanted = item;
        AI* ai = objects[hero].ai;
        const hand in = of(target);
        hand out;
        hooked<FindFn>(addressOf(&AI::findResourceSourceForMe))(ai, in, out, false);
        return out == in ? 0 : out.getBuilding(); // unchanged: the game found nothing
    }
    hand sourceHand(Character* hero, Building* target, GameData* item)
    {
        wanted = item;
        hand out;
        hooked<FindFn>(addressOf(&AI::findResourceSourceForMe))(objects[hero].ai, of(target), out, false);
        return out == of(target) ? hand() : out;
    }
    // The call as the game sees it: the answer in `out` and the score.
    float search(Character* hero, Building* target, GameData* item, hand& out)
    {
        wanted = item;
        return hooked<FindFn>(addressOf(&AI::findResourceSourceForMe))(objects[hero].ai, of(target), out, false);
    }
    // Where the AI would put `item`, the building `from` being left out.
    Building* place(Character* hero, GameData* item, Building* from)
    {
        wanted = item;
        hand out;
        hooked<FindFn>(addressOf(&AI::findResourceDestinationForMe))(
            objects[hero].ai, from ? of(from) : hand(), out, false);
        return out.getBuilding();
    }
    // Only asking whether a place exists.
    Building* probe(Character* hero, GameData* item, Building* from)
    {
        return static_cast<Building*>(hooked<StoreFn>(addressOf(&AI::findResourceStorageBulidingFor))(
            objects[hero].ai, item, static_cast<StorageBuilding*>(from)));
    }
    void cacheClear(Character* hero) { objects[hero].ai->resultsCache.resourceSourceCache.clear(); }
    size_t cached(Character* hero) { return objects[hero].ai->resultsCache.resourceSourceCache.size(); }

    void goal(Character* hero, int type, const hand& subject)
    {
        static Task t;
        t.type = type;
        t.subject = subject;
        hooked<GoalFn>(addressOf(&AITaskSytem::_NV_setCurrentGoal))(objects[hero].ai->taskSystemAI,
                                                                   reinterpret_cast<Tasker*>(&t), 1.0f, 2);
    }
    bool act(Character* hero, Task& task)
    {
        static CharBody* body = blank<CharBody>();
        body->character = hero;
        return hooked<ActionFn>(addressOf(static_cast<bool (CharBody::*)(Tasker*)>(&CharBody::_NV_setCurrentAction)))(
            body, reinterpret_cast<Tasker*>(&task));
    }
    void action(Character* hero, int type, const hand& subject)
    {
        static Task t;
        t.type = type;
        t.subject = subject;
        act(hero, t);
    }

#include "jobs_cases.h"

    std::string objectsTag() // a name no earlier run has used
    {
        std::ostringstream s;
        s << GetCurrentProcessId() << '-' << GetTickCount();
        return s.str();
    }
#include "save_cases.h"
#include "clicks_cases.h"
#include "own_cases.h"

    // 42310|42310 in a save: a storage may name one item in two of its lists.
    void factsCases()
    {
        Building* twice = box("Twice", 10, record("Twice", "40-twice"), water, 3);
        static StorageBuilding::ConsumptionItem* limits[2];
        limits[0] = slot(water);
        limits[1] = slot(water);
        lektor<StorageBuilding::ConsumptionItem*>& many =
            static_cast<StorageBuilding*>(static_cast<UseableStuff*>(twice))->manyLimitItems;
        many.stuff = limits;
        many.count = many.maxSize = 2;
        objects[twice].alsoHeld.push_back(water);
        const js::Facts facts(twice);
        check(facts.inputs.size() == 1, "a storage that names an item twice accepts it once");
        check(facts.held.size() == 1, "and holds it once");
        Building* mill = machine("Twice mill", 20, record("Twice mill", "41-mill"), water, rice, 0);
        objects[mill].inputs.push_back(slot(water));
        check(js::Facts(mill).inputs.size() == 1, "a recipe that names an input twice takes it once");
    }
}

int main()
{
    char path[MAX_PATH];
    GetModuleFileNameA(0, path, MAX_PATH);
    g_dir = path;
    g_dir.erase(g_dir.find_last_of('\\') + 1);
    DeleteFileA((g_dir + "JobSources.log").c_str());

    water = record("Water", "1-water");
    rice = record("Rice", "2-rice");
    veg = record("Vegetables", "3-veg");
    GameData* tankData = record("Water Tank", "10-tank");
    GameData* mcData = record("Collector", "11-mc");
    GameData* farmData = record("Farm", "12-farm");
    GameData* riceBoxData = record("Rice box", "13-ricebox");
    GameData* kitchenData = record("Kitchen", "14-kitchen");

    ou = blank<GameWorld>();
    Character* ann = character("Ann", true);
    Character* bob = character("Bob", true);
    Character* npc = character("Trader", false);

    // The hero stands at 0: by the game's rule the nearer building always wins.
    Building* nearTank = box("Near tank", 5, tankData, water, 1);
    Building* farTank = box("Far tank", 500, record("Big tank", "15-big"), water, 20);
    Building* midTank = box("Mid tank", 100, record("Mid tank", "16-mid"), water, 8);
    Building* farm = machine("Farm", 300, farmData, water, rice, 0);
    Building* farm2 = machine("Farm two", 320, record("Farm two", "17-farm2"), water, rice, 0);
    Building* nearRice = box("Near rice", 10, riceBoxData, rice, 0);
    Building* farRice = box("Far rice", 700, record("Rice box two", "18-ricebox2"), rice, 0);
    Building* kitchen = machine("Kitchen", 310, kitchenData, veg, record("Meal", "4-meal"), 0);
    Building* vegBox = box("Veg box", 20, record("Veg box", "19-veg"), veg, 5);
    Building* bigTank = box("Big water", 50, record("Store tank", "20-store"), water, 0);

    job(ann, 87, farm);
    job(ann, 87, farm2);
    job(ann, 87, kitchen);
    job(ann, 124, bigTank);
    job(bob, 87, farm);
    job(npc, 87, farm);

    check(js::ctxInit(), "thread storage");
    js::logOpen(std::wstring(g_dir.begin(), g_dir.end()), true);
    std::string hooked_report;
    js::installAi(hooked_report);
    check(!contains(hooked_report, "FAIL") && js::g_takeRules && js::g_storeRules, "all hooks, both rules on");
    std::string log = fresh();

    // ---- 9 / acceptance 10: nothing marked ----
    check(source(ann, farm, water) == nearTank, "9: the game's own choice");
    check(cached(ann) == 1, "9: the cache is left alone");
    check(place(ann, rice, farm) == nearRice && probe(ann, rice, farm) == nearRice, "9: storing as in the game");
    goal(ann, 87, of(farm));
    action(ann, 92, of(nearTank));
    check(fresh().empty(), "9: not a line in the log");
    cacheClear(ann);

    // ---- take from ----
    mark(ann, farm, js::TAKE, nearTank);
    mark(ann, farm, js::TAKE, farTank);
    check(source(ann, farm, water) == farTank, "3: the fullest marked tank, not the nearest");
    check(cached(ann) == 0, "cache entry removed after a limited search");
    log = fresh();
    check(count(log, "SOURCE") == 1 && contains(log, "chosen=Far tank@500,0") && contains(log, "Near tank@5,0:1"),
          "SOURCE with counts");
    source(ann, farm, water);
    check(fresh().empty(), "the same decision is not repeated in the log");

    objects[farTank].stock.count[water] = 8;
    objects[nearTank].stock.count[water] = 10;
    check(source(ann, farm, water) == farTank, "3: held while it has half of the fullest");
    objects[farTank].stock.count[water] = 4;
    check(source(ann, farm, water) == nearTank, "3: released below half");
    objects[farTank].stock.count[water] = 20;
    objects[nearTank].stock.count[water] = 1;
    check(source(ann, farm, water) == farTank, "3: and the fullest again");

    objects[farTank].unreachable = true;
    check(source(ann, farm, water) == nearTank, "4: unreachable, the next marked one");
    objects[farTank].unreachable = false;

    // the game refuses a source without saying so in `found`
    objects[farTank].unreachable = objects[nearTank].unreachable = true;
    fresh();
    hand answer;
    check(search(ann, farm, water, answer) == 0.0f && answer == of(farm),
          "4: every marked source refused: the game's own empty answer");
    std::string refusal = fresh();
    check(count(refusal, "NONE") == 1 && contains(refusal, "chosen=-") && count(refusal, "LEAK") == 0,
          "and it is logged as none, not as a leak");
    objects[farTank].unreachable = objects[nearTank].unreachable = false;
    const hand stale = of(farTank); // `found` may already hold a marked building, from an earlier search
    preset = &stale;
    objects[farTank].unreachable = true;
    check(search(ann, farm, water, answer) == 1.0f && answer == of(nearTank),
          "4: a refused source already in `found` is not taken for a success");
    objects[farTank].unreachable = false;
    preset = 0;

    // a source the marks do not cover is reported
    stash = loose(water);
    fresh();
    search(ann, farm, water, answer);
    check(answer == of(stash) && contains(fresh(), "how=search"), "LEAK: the game found something unmarked");
    stash = 0;
    ground.clear();

    // a stale cache entry of another job must not be answered to a limited search
    objects[ann].ai->resultsCache.resourceSourceCache[water] = of(midTank);
    check(source(ann, farm, water) == farTank, "cache entry removed before a limited search");

    fresh();
    objects[farTank].stock.count[water] = 0;
    objects[nearTank].stock.count[water] = 0;
    check(source(ann, farm, water) == 0, "4: marked sources empty: no source, although another tank is full");
    log = fresh();
    check(count(log, "NONE") == 1 && contains(log, "side=take"), "NONE");
    check(count(log, "LEAK") == 0, "nothing found is no leak");
    objects[farTank].stock.count[water] = 20;
    objects[nearTank].stock.count[water] = 1;

    Item* puddle = loose(water);
    check(source(ann, farm, water) == farTank, "5: a limited item is not picked up from the ground");
    objects[farTank].stock.count[water] = 0;
    objects[nearTank].stock.count[water] = 0;
    check(sourceHand(ann, farm, water).isNull(), "5: not even when there is nothing else");
    check(sourceHand(ann, farm2, water).index == of(puddle).index, "5: a job without marks picks it up");
    cacheClear(ann);
    ground.clear();
    objects[farTank].stock.count[water] = 20;
    objects[nearTank].stock.count[water] = 1;

    check(source(bob, farm, water) == nearTank, "1: Bob's marks are his own (none)");
    mark(bob, farm, js::TAKE, midTank);
    check(source(bob, farm, water) == midTank && source(ann, farm, water) == farTank, "1: each hero his tank");
    cacheClear(bob);
    check(source(npc, farm, water) == nearTank, "9: non-players untouched");
    cacheClear(npc);

    mark(ann, kitchen, js::TAKE, midTank);
    check(source(ann, kitchen, water) == midTank, "2: kitchen takes water from the marked tank");
    Item* carrot = loose(veg);
    check(sourceHand(ann, kitchen, veg).index == of(carrot).index, "2: and vegetables as in the game");
    cacheClear(ann);
    ground.clear();
    check(source(ann, kitchen, veg) == vegBox, "2: from any box");
    cacheClear(ann);

    mark(ann, bigTank, js::TAKE, midTank);
    check(source(ann, bigTank, water) == midTank, "2: hauling to a storage takes from the marked one");
    check(source(ann, bigTank, veg) == 0, "2: and nothing else from anywhere");

    goal(ann, 93, of(farm)); // a one-off "fill" order on the target of a job in the list
    check(source(ann, farm, water) == farTank, "11: a one-off order on a job's target obeys the marks");
    cacheClear(ann);

    // one job removed: its marks stop acting at once
    std::vector<Task*> kept = jobs[ann];
    jobs[ann].erase(jobs[ann].begin());
    check(source(ann, farm, water) == nearTank, "10: no job with that target, no limit");
    jobs[ann] = kept;
    cacheClear(ann);

    // ---- store in ----
    fresh();
    mark(ann, farm, js::STORE, farRice);
    check(place(ann, rice, farm) == farRice, "6: output goes to the marked box, not the nearest");
    log = fresh();
    check(count(log, "DEST") == 1 && contains(log, "chosen=Far rice@700,0") && contains(log, "ask=place"), "DEST");
    check(probe(ann, rice, farm) == farRice, "7: the check before emptying the farm sees only the marks");
    objects[farRice].full = true;
    check(place(ann, rice, farm) == 0 && probe(ann, rice, farm) == 0, "7: marked full: nowhere, not the other box");
    log = fresh();
    check(contains(log, "\tNONE\t") && contains(log, "side=store") && contains(log, "Far rice@700,0:0 full"), "NONE, full");
    check(probe(ann, rice, 0) == 0, "8: ditching does not fill another box either");
    objects[farRice].full = false;
    check(place(ann, rice, farm2) == farRice, "8: the unmarked farm uses the marked farm's box");
    check(place(ann, rice, 0) == farRice && probe(ann, rice, 0) == farRice, "8: ditching too");
    check(probe(ann, rice, nearRice) == nearRice || probe(ann, rice, nearRice) == farRice,
          "a fetch check is answered");
    check(probe(ann, rice, vegBox) == nearRice, "fetching from somebody else's building is not limited");
    check(probe(ann, water, nearTank) == bigTank, "water has no store marks: as in the game");
    check(place(bob, rice, farm) == nearRice, "1: Bob has no store marks");

    // hauling into a storage is not stopped by another job's marks
    mark(ann, farm2, js::STORE, farRice);
    Building* hauled = box("Hauled rice", 15, record("Third box", "21-third"), rice, 0);
    job(ann, 124, hauled);
    check(probe(ann, rice, vegBox) == nearRice, "124: the check before fetching is not narrowed to the farm's marks");
    local.pop_back();
    jobs[ann].pop_back();
    cacheClear(ann);

    // ---- the hero went past the marks ----
    fresh();
    goal(ann, 87, of(farm));
    action(ann, 92, of(farTank));
    check(count(fresh(), "LEAK") == 0, "collecting from a marked source is no leak");
    action(ann, 92, of(midTank));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "dir=take") && contains(log, "at=Mid tank@100,0")
          && contains(log, "task=92"), "LEAK: collecting from an unmarked source");
    action(ann, 93, of(farm));
    check(count(fresh(), "LEAK") == 0, "filling the job's own machine is no leak");
    action(ann, 93, of(nearRice));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "dir=store"), "LEAK: putting output into an unmarked box");
    Item* drop = loose(water);
    action(ann, 2, of(drop));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "dir=ground"), "LEAK: picking a limited item off the ground");
    static_cast<InventoryItemBase*>(drop)->isInInventory = true;
    action(ann, 3, of(drop));
    check(count(fresh(), "LEAK") == 0, "an item in an inventory is no leak");
    ground.clear();
    goal(ann, 29, of(nearRice));
    check(count(fresh(), "LEAK") == 0, "the same leak is not repeated within a minute");
    js::forgetChanges();
    goal(ann, 29, of(nearRice));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "how=goal"), "LEAK: a goal outside the marks");
    goal(ann, 87, of(farm2));
    check(count(fresh(), "LEAK") == 0, "a goal that is a job's own target is no leak");

    // busy with a listed job that has no marks: the other jobs' take marks say nothing about it
    Building* still = machine("Still", 330, record("Still", "22-still"), rice, record("Sake", "5-sake"), 0);
    job(ann, 87, still);
    goal(ann, 87, of(still));
    js::forgetChanges();
    fresh();
    action(ann, 92, of(midTank));
    check(count(fresh(), "LEAK") == 0, "a job without marks takes from anywhere");
    Item* spill = loose(water);
    action(ann, 2, of(spill));
    check(count(fresh(), "LEAK") == 0, "and from the ground");
    ground.clear();
    action(ann, 93, of(still));
    check(count(fresh(), "LEAK") == 0, "filling its own machine is no leak either");
    action(ann, 93, of(nearRice));
    log = fresh();
    check(count(log, "LEAK") == 1 && contains(log, "dir=store"), "8: what it puts away still follows the store marks");
    local.pop_back();
    jobs[ann].pop_back();

    // ---- faults and missing hooks ----
    objects[farTank].brokenName = true;
    objects[farTank].stock.count[water] = 21; // a new decision, so that it is reported
    cacheClear(ann);
    fresh();
    check(source(ann, farm, water) == farTank, "a fault while logging keeps the answer");
    check(contains(fresh(), "where=source report"), "and is recorded");
    objects[farTank].brokenName = false;

    refuse = addressOf(&AI::itemOnGroundStealingCheckIsSafe);
    std::string installed;
    js::installAi(installed);
    check(!js::g_takeRules && js::g_storeRules && contains(installed, "itemOnGroundStealingCheckIsSafe=FAIL"),
          "without the ground ban the take rule is off as a whole");
    cacheClear(ann);
    check(source(ann, farm, water) == nearTank, "and the game decides");
    cacheClear(ann);
    refuse = addressOf(&AI::findResourceStorageBulidingFor);
    installed.clear();
    js::installAi(installed);
    check(js::g_takeRules && !js::g_storeRules, "without the storage hook the store rule is off");
    check(place(ann, rice, farm) == nearRice, "and the game decides where to put");
    refuse = 0;

    noClock = true; // the game has not started yet
    fresh();
    bool thrown = false;
    try
    {
        js::Line("HOOKS", 0, false).f("game", "test").write();
    }
    catch (...) { thrown = true; }
    check(!thrown && count(fresh(), "HOOKS") == 1, "the start line needs no game clock");
    noClock = false;

    startCases();
    instanceCases();
    jobsCases();
    ownCases();
    saveCases();
    clickCases();
    factsCases();

    return report("hooks");
}
