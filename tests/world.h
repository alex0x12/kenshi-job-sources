// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// A fake game for the stand: the KenshiLib functions the plugin calls, fake objects with the game's vtable
// slots (checked by tools/vtcheck.sh), and "originals" that behave as the game does where the mod relies on it.
#pragma once

#include "../src/plugin.h"
#include "../src/clicks.h"
#include <kenshi/PlayerInterface.h>
#include <kenshi/SaveManager.h>
#include <kenshi/SaveFileSystem.h>

#include <algorithm>
#include <map>
#include <new>
#include <string.h>

GameWorld* ou; // imported from the game in the DLL; the linker joins it (LNK4217)

namespace fake
{
    struct Stock
    {
        std::map<GameData*, int> count;
    };
    struct Obj // what the stand knows about a fake object
    {
        std::string name;
        GameData* data;
        Ogre::Vector3 pos;
        Stock stock;
        bool storage, production, brokenName, player, full, unreachable, destroyed;
        void* town;
        void* faction;
        std::vector<StorageBuilding::ConsumptionItem*> inputs;
        std::vector<GameData*> alsoHeld; // named again by getItemsWeWantRidOf
        GameData* output;
        AI* ai;
        ContainerItem* backpack;
        // Not inlined: deep inside a large function the compiler would import Vector3's constructor from Ogre.
        __declspec(noinline) Obj() : data(0), pos(0, 0, 0), storage(false), production(false), brokenName(false), player(false),
                full(false), unreachable(false), destroyed(false), town(0), faction(0), output(0), ai(0),
                backpack(0) {}
    };
    struct Task
    {
        char head[0x10]; // as in the game's Tasker: the target hand is at +0x10
        hand subject;
        int type;
    };

    std::map<const void*, Obj> objects;
    std::map<unsigned, Building*> buildings;
    std::map<unsigned, Item*> items;
    std::map<unsigned, Character*> characters;
    std::map<const Character*, std::vector<Task*> > jobs;
    std::vector<Building*> local; // what getAllLocalMachines lists
    std::vector<Item*> ground;
    std::vector<std::pair<void*, void*> > hooks;
    void* refuse; // AddHook fails for this target
    unsigned nextIndex = 100;
    int sourceSearches, listings, groundChecks;
    TaskData* const NO_DATA = 0;
    int saveCalls, newCalls, executeCalls, saveResult, loadResult, closes;
    bool filesBusy, noClock;
    Item* stash;        // see getResourceSource
    const hand* preset; // what `found` holds before a search, instead of the job's target
    int orders, selections; // what the game itself did with clicks
    std::map<const CharBody*, Task*> running; // the action each body is on
    int actions;                              // times the game was given one
    bool badMatch;                            // a task cannot be read

    template <class F> void* addressOf(F f) { return (void*&)f; }
    void* hookOf(void* target) // the last hook installed, or 0
    {
        for (size_t i = hooks.size(); i-- > 0;)
            if (hooks[i].first == target)
                return hooks[i].second;
        return 0;
    }
    template <class F> F hooked(void* target)
    {
        if (void* detour = hookOf(target))
            return (F)detour;
        printf("no hook for target\n");
        ExitProcess(2);
    }
    typedef float (*FindFn)(AI*, const hand&, hand&, bool);
    typedef float (*GetFn)(AI::AIResultsCacher*, hand&, GameData*, StorageBuilding*);
    typedef StorageBuilding* (*StoreFn)(AI*, GameData*, StorageBuilding*);
    typedef void (*LocalFn)(AI*, lektor<Building*>&, unsigned int);
    typedef bool (*GroundFn)(AI*, Item*);
    typedef void (*GoalFn)(AITaskSytem*, Tasker*, float, int);
    typedef bool (*ActionFn)(CharBody*, Tasker*);
    typedef void (*SelectFn)(PlayerInterface*, RootObject*, bool);
    typedef bool (*OrderFn)(PlayerInterface*, Building*, const Ogre::Vector3&, bool);
    typedef int (*CountFn)(const OrdersReceiver*);
    typedef const Tasker* (*DataFn)(const OrdersReceiver*, int);
    typedef bool (*ForFn)(AI*, const hand&, hand&, bool);
    typedef float (*GoapFn)(AITaskSytem*, Tasker*, bool, bool);

    // These four are patched in place, as the game's: every call, the plugin's own too, goes to the hook, and
    // the "original" the hook gets is the body.
    int countBody(const OrdersReceiver* self);
    const Tasker* dataBody(const OrdersReceiver* self, int slot);
    bool forBody(AI* self, const hand& forwhat, hand& out, bool includeHands);
    float goapBody(AITaskSytem* self, Tasker* task, bool, bool);
    void* bodyOf(void* target);

    void (*inPlan)(AITaskSytem*); // what happens while a plan is built
    void (*inSearch)(AI*);        // ...and in the middle of findResourceDestinationFor
}

// ---- KenshiLib ----
intptr_t KenshiLib::GetRealAddress(void* f) { return (intptr_t)f; }
KenshiLib::HookStatus KenshiLib::AddHook(void* target, void* detour, void** original)
{
    if (target == fake::refuse)
        return (HookStatus)1;
    fake::hooks.push_back(std::make_pair(target, detour));
    *original = fake::bodyOf(target);
    return SUCCESS;
}
KenshiLib::BinaryVersion KenshiLib::GetKenshiVersion() { return BinaryVersion(BinaryVersion::STEAM, "test"); }
void DebugLog(const std::string&) {}
void ErrorLog(const std::string&) {}
void ErrorLog(const char*) {}

// The building under the cursor comes here every frame: an order on the right button's release, a selection on
// the left one's, nothing while the mouse only hovers.
void PlayerInterface::selectObject(RootObject*, bool) { ++fake::selections; }
bool PlayerInterface::buildingSelected(Building* b, const Ogre::Vector3&, bool)
{
    if (mRightUp)
        ++fake::orders;
    else if (mLeftUp)
        fake::hooked<fake::SelectFn>(fake::addressOf(&PlayerInterface::selectObject))(this, b, false);
    return true;
}

hand::hand() : type((itemType)11), container(0), containerSerial(0), index(0), serial(0) {}
hand::hand(const hand& h) : type(h.type), container(h.container), containerSerial(h.containerSerial), index(h.index), serial(h.serial) {}
hand& hand::operator=(const hand& h)
{
    type = h.type; container = h.container; containerSerial = h.containerSerial; index = h.index; serial = h.serial;
    return *this;
}
bool hand::isNull() const { return index == 0; }
bool hand::operator==(const hand& h) const
{
    return type == h.type && container == h.container && containerSerial == h.containerSerial && index == h.index
        && serial == h.serial;
}
bool hand::operator!=(const hand& h) const { return !operator==(h); }
bool hand::operator==(bool b) const { return isNull() != b; }
void hand::setNull() { type = (itemType)11; container = containerSerial = index = serial = 0; }
std::string hand::toString() const
{
    char b[80];
    sprintf_s(b, "%d-%u-%u-%u-%u", (int)type, container, containerSerial, index, serial);
    return b;
}
Building* hand::getBuilding() const
{
    return (int)type == 0 && fake::buildings.count(index) ? fake::buildings[index] : 0;
}
Item* hand::getItem() const { return (int)type == 4 && fake::items.count(index) ? fake::items[index] : 0; }
Character* hand::getCharacter() const
{
    return (int)type == 1 && fake::characters.count(index) ? fake::characters[index] : 0;
}
TownBase* Building::getTown() const { return static_cast<TownBase*>(fake::objects[this].town); }
void GameWorld::getObjectsWithinSphere(lektor<RootObject*>& out, const Ogre::Vector3& at, float radius,
                                       itemType type, int, RootObject* skip)
{
    static std::vector<RootObject*> buffer;
    buffer.clear();
    for (std::map<unsigned, Building*>::iterator it = fake::buildings.begin(); it != fake::buildings.end(); ++it)
    {
        const Ogre::Vector3 p = fake::objects[it->second].pos;
        if ((int)type == 0 && it->second != skip
            && (p.x - at.x) * (p.x - at.x) + (p.z - at.z) * (p.z - at.z) <= radius * radius)
            buffer.push_back(it->second);
    }
    out.stuff = buffer.empty() ? 0 : &buffer[0];
    out.count = out.maxSize = (uint32_t)buffer.size();
}

TimeOfDay::TimeOfDay(double h) : time(h) {}
TimeOfDay GameWorld::getTimeStamp_inGameHours()
{
    if (fake::noClock) // before the game runs
        throw 1;
    return TimeOfDay(12.5);
}
const hand& RootObjectBase::getHandle() const { return handle; }
AI* Character::getAI() { return fake::objects[this].ai; }
bool Character::isPlayerCharacter() const { return fake::objects[this].player; }
int Inventory::countItems(GameData* d) const
{
    return (*reinterpret_cast<const fake::Stock*>(this)).count.count(d)
        ? reinterpret_cast<const fake::Stock*>(this)->count.find(d)->second : 0;
}
bool StorageBuilding::limitedByType() const { return (int)specialItemTypesOnly != 0; }
int OrdersReceiver::getPermajobCount() const
{
    if (void* detour = fake::hookOf(fake::addressOf(&OrdersReceiver::getPermajobCount)))
        return ((fake::CountFn)detour)(this);
    return fake::countBody(this);
}
TaskType OrdersReceiver::getPermajob(int i) const { return (TaskType)fake::jobs[me][i]->type; }
const Tasker* OrdersReceiver::getPermajobData(int i) const
{
    if (void* detour = fake::hookOf(fake::addressOf(&OrdersReceiver::getPermajobData)))
        return ((fake::DataFn)detour)(this, i);
    return fake::dataBody(this, i);
}
ContainerItem* Character::hasABackpackOn() const { return fake::objects[this].backpack; }
TaskMatch::TaskMatch(Tasker* t) : taskData(0)
{
    if (fake::badMatch)
        throw 1;
    const fake::Task* task = reinterpret_cast<fake::Task*>(t);
    static std::map<int, int> records; // the game's TaskData: it outlives the tasks
    int& record = records[task->type];
    record = task->type;
    taskData = reinterpret_cast<const TaskData*>(&record);
    subject = task->subject;
}
TaskType TaskMatch::key() const { return (TaskType)*reinterpret_cast<const int*>(taskData); }

// ---- saving ----
int SaveManager::saveGame(const std::string&, const std::string&) { ++fake::saveCalls; return fake::saveResult; }
int SaveManager::loadGame(const std::string&, const std::string&) { return fake::loadResult; }
int SaveManager::importGame(const std::string&, const std::string&, int) { return 0; }
void SaveManager::newGame(const std::string&) { ++fake::newCalls; }
void SaveManager::execute() { ++fake::executeCalls; }
SaveFileSystem* SaveFileSystem::getSingleton()
{
    static char memory[sizeof(SaveFileSystem)];
    return reinterpret_cast<SaveFileSystem*>(memory);
}
bool SaveFileSystem::busy() const { return fake::filesBusy; }

// ---- the game's own searches ----
void AI::getAllLocalMachines(lektor<Building*>& out, unsigned int)
{
    static std::map<const void*, std::vector<Building*> > buffers;
    std::vector<Building*>& buffer = buffers[&out];
    buffer = fake::local;
    out.stuff = buffer.empty() ? 0 : &buffer[0];
    out.count = out.maxSize = (uint32_t)buffer.size();
    ++fake::listings;
}

namespace fake
{
    float distance(Character* from, Building* to)
    {
        const Ogre::Vector3 a = objects[from].pos, b = objects[to].pos;
        return (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z);
    }

    // As the game: the nearest listed building that passes, leaving out the record of `skip`.
    Building* nearest(AI* ai, GameData* item, StorageBuilding* skip, bool source)
    {
        lektor<Building*> list;
        hooked<LocalFn>(addressOf(&AI::getAllLocalMachines))(ai, list, 0x4002436);
        Building* best = 0;
        for (uint32_t i = 0; i < list.count; ++i)
        {
            Building* b = list.stuff[i];
            Obj& o = objects[b];
            if (!o.storage || o.unreachable)
                continue;
            if (skip && (static_cast<Building*>(skip) == b || objects[static_cast<Building*>(skip)].data == o.data))
                continue;
            bool ok;
            if (source)
                ok = o.stock.count[item] > 0 && (!o.production || o.output == item);
            else
            {
                ok = !o.full;
                if (o.production)
                {
                    bool input = false;
                    for (size_t k = 0; k < o.inputs.size(); ++k)
                        input = input || o.inputs[k]->item == item;
                    ok = ok && input;
                }
                else if (!o.inputs.empty())
                    ok = ok && o.inputs[0]->item == item;
            }
            if (ok && (!best || distance(ai->me, b) < distance(ai->me, best)))
                best = b;
        }
        return best;
    }
}

// As the game does (1.0.65, 0x59C570): a failed search leaves `found` as it was, caches "nowhere" and returns 0.
float AI::AIResultsCacher::getResourceSource(hand& found, GameData* item, StorageBuilding* skip)
{
    ++fake::sourceSearches;
    std::map<GameData*, hand>::const_iterator it = resourceSourceCache.find(item);
    if (it != resourceSourceCache.end())
    {
        found = it->second;
        return it->second.isNull() ? 0.0f : 1.0f;
    }
    hand best;
    for (size_t i = 0; i < fake::ground.size() && best.isNull(); ++i)
        if (fake::objects[fake::ground[i]].data == item
            && fake::hooked<fake::GroundFn>(fake::addressOf(&AI::itemOnGroundStealingCheckIsSafe))(ai, fake::ground[i]))
            best = static_cast<RootObjectBase*>(fake::ground[i])->getHandle();
    if (best.isNull())
        if (Building* b = fake::nearest(ai, item, skip, true))
            best = static_cast<RootObjectBase*>(b)->getHandle();
    if (fake::stash && fake::objects[fake::stash].data == item) // found by a road the mod does not narrow
        best = static_cast<RootObjectBase*>(fake::stash)->getHandle();
    resourceSourceCache[item] = best;
    if (best.isNull())
        return 0.0f;
    found = best;
    return 1.0f;
}

namespace fake
{
    GameData* wanted; // the item the fake finder looks for
}

float AI::findResourceSourceForMe(const hand& in, hand& out, bool)
{
    // The game's caller hands over the job's target in `found` (the session log of 25.12).
    out = fake::preset ? *fake::preset : in;
    return fake::hooked<fake::GetFn>(fake::addressOf(&AI::AIResultsCacher::getResourceSource))(
        &resultsCache, out, fake::wanted, static_cast<StorageBuilding*>(in.getBuilding()));
}
float AI::findResourceDestinationForMe(const hand& in, hand& out, bool)
{
    out.setNull();
    return findResourceDestinationFor(in, out, true) ? 1.0f : 0.0f;
}
bool AI::findResourceDestinationFor(const hand& forwhat, hand& out, bool includeHands)
{
    if (void* detour = fake::hookOf(fake::addressOf(&AI::findResourceDestinationFor)))
        return ((fake::ForFn)detour)(this, forwhat, out, includeHands);
    return fake::forBody(this, forwhat, out, includeHands);
}
float AITaskSytem::runGOAP(Tasker* task, bool a2, bool playerOrder)
{
    if (void* detour = fake::hookOf(fake::addressOf(&AITaskSytem::runGOAP)))
        return ((fake::GoapFn)detour)(this, task, a2, playerOrder);
    return fake::goapBody(this, task, a2, playerOrder);
}

namespace fake
{
    int countBody(const OrdersReceiver* self) { return (int)jobs[self->me].size(); }
    const Tasker* dataBody(const OrdersReceiver* self, int slot)
    {
        const std::vector<Task*>& list = jobs[self->me];
        return slot >= 0 && slot < (int)list.size() ? reinterpret_cast<const Tasker*>(list[slot]) : 0;
    }
    float goapBody(AITaskSytem* self, Tasker*, bool, bool)
    {
        if (inPlan)
            inPlan(self);
        return 1.0f;
    }
    void* bodyOf(void* target)
    {
        if (target == addressOf(&OrdersReceiver::getPermajobCount))
            return (void*)&countBody;
        if (target == addressOf(&OrdersReceiver::getPermajobData))
            return (void*)&dataBody;
        if (target == addressOf(&AI::findResourceDestinationFor))
            return (void*)&forBody;
        if (target == addressOf(&AITaskSytem::runGOAP))
            return (void*)&goapBody;
        return target;
    }

    void inStock(const void* of, std::vector<GameData*>& items)
    {
        std::map<GameData*, int>& stock = objects[of].stock.count;
        for (std::map<GameData*, int>::iterator it = stock.begin(); it != stock.end(); ++it)
            if (it->second > 0 && std::find(items.begin(), items.end(), it->first) == items.end())
                items.push_back(it->first);
    }

    // As the game (1.0.65, 0x5A4F10): the request is what the hero carries, when asked for, and what the building
    // gives; the machines of the job list, and that building, take out of it what they have an input for;
    // storage is sought for the rest only; the nearest candidate wins, and `out` is written only then.
    // With `wanted` set the request is that one item.
    bool forBody(AI* self, const hand& forwhat, hand& out, bool includeHands)
    {
        Building* about = forwhat.getBuilding();
        std::vector<GameData*> items;
        if (wanted)
            items.push_back(wanted);
        else
        {
            if (includeHands)
            {
                inStock(self->me, items);
                if (objects[self->me].backpack)
                    inStock(objects[self->me].backpack, items);
            }
            if (about && !objects[about].production)
                inStock(about, items);
            else if (about && objects[about].stock.count[objects[about].output] > 0)
                items.push_back(objects[about].output);
        }

        std::vector<Building*> machines, candidates;
        AITaskSytem* tasks = self->taskSystemAI;
        for (int i = 0; i < tasks->getPermajobCount(); ++i)
        {
            const char* data = reinterpret_cast<const char*>(tasks->getPermajobData(i));
            if (Building* b = reinterpret_cast<const hand*>(data + 0x10)->getBuilding()) // no null check there
                machines.push_back(b);
        }
        if (about)
            machines.push_back(about);
        if (inSearch)
            inSearch(self);

        for (size_t m = 0; m < machines.size(); ++m)
        {
            Obj& o = objects[machines[m]];
            for (size_t i = items.size(); i-- > 0;)
                for (size_t k = 0; o.production && !o.full && k < o.inputs.size(); ++k)
                    if (o.inputs[k]->item == items[i])
                    {
                        candidates.push_back(machines[m]);
                        items.erase(items.begin() + i);
                        break;
                    }
        }
        for (size_t i = 0; i < items.size(); ++i)
            if (StorageBuilding* store = hooked<StoreFn>(addressOf(&AI::findResourceStorageBulidingFor))(
                    self, items[i], static_cast<StorageBuilding*>(about)))
                candidates.push_back(static_cast<Building*>(store));

        Building* best = 0;
        for (size_t i = 0; i < candidates.size(); ++i)
            if (!best || distance(self->me, candidates[i]) < distance(self->me, best))
                best = candidates[i];
        if (best)
            out = static_cast<RootObjectBase*>(best)->getHandle();
        return best != 0;
    }
}
StorageBuilding* AI::findResourceStorageBulidingFor(GameData* needed, StorageBuilding* skip)
{
    return static_cast<StorageBuilding*>(fake::nearest(this, needed, skip, false));
}
bool AI::itemOnGroundStealingCheckIsSafe(Item*)
{
    ++fake::groundChecks;
    return true;
}
void AITaskSytem::_NV_setCurrentGoal(Tasker* t, float, taskPriority)
{
    TaskMatch match(t);
    currentGoal.taskData = match.taskData;
    currentGoal.subject = match.subject;
}
// As the game (1.0.65, 0x5C6430): a task that is the same as the running one but another object is deleted at
// once, and the call says no.
bool CharBody::_NV_setCurrentAction(Tasker* t)
{
    ++fake::actions;
    fake::Task* task = reinterpret_cast<fake::Task*>(t);
    fake::Task*& running = fake::running[this];
    if (running && running != task && running->type == task->type && running->subject == task->subject)
    {
        memset(task, 0xDD, sizeof *task);
        return false;
    }
    running = task;
    return true;
}

// ---- virtual methods of the fake objects ----
namespace fake
{
    std::string* vName(const void* self, std::string* ret)
    {
        if (objects[self].brokenName)
            *(volatile int*)0 = 1; // a deliberate access violation inside the mod's own code
        return new (ret) std::string(objects[self].name);
    }
    GameData* vData(const void* self) { return objects[self].data; }
    Ogre::Vector3* vPos(const void* self, Ogre::Vector3* ret) { return new (ret) Ogre::Vector3(objects[self].pos); }
    Inventory* vInventory(const void* self) { return reinterpret_cast<Inventory*>(&objects[self].stock); }
    void* vStorage(const void* self) { return objects[self].storage ? const_cast<void*>(self) : 0; }
    void* vProduction(const void* self) { return objects[self].production ? const_cast<void*>(self) : 0; }
    bool vDestroyed(const void* self) { return objects[self].destroyed; }
    Faction* vFaction(const void* self) { return static_cast<Faction*>(objects[self].faction); }
    bool vCanHave(const void* self, GameData*) { return !objects[self].full; }
    void vHeld(const void* self, lektor<GameData*>& out, bool)
    {
        static GameData* buffer[64];
        uint32_t n = 0;
        for (std::map<GameData*, int>::iterator it = objects[self].stock.count.begin();
             it != objects[self].stock.count.end(); ++it)
            if (it->second > 0)
                buffer[n++] = it->first;
        for (size_t i = 0; i < objects[self].alsoHeld.size(); ++i)
            buffer[n++] = objects[self].alsoHeld[i];
        out.stuff = buffer;
        out.count = n;
        out.maxSize = 64;
    }
    GameData* vOutput(const void* self) { return objects[self].output; }
    int vInputCount(const void* self) { return (int)objects[self].inputs.size(); }
    StorageBuilding::ConsumptionItem* vInput(const void* self, int i) { return objects[self].inputs[i]; }

    template <class T> T* blank() { return static_cast<T*>(calloc(1, sizeof(T))); }

    template <class T> T* object(const char* name, itemType type, size_t bytes, Ogre::Vector3 pos, GameData* data)
    {
        static void* table[0x800 / 8];
        table[0x8 / 8] = (void*)&vName;
        table[0x18 / 8] = (void*)&vData;
        table[0x40 / 8] = (void*)&vPos;
        table[0x58 / 8] = (void*)&vFaction;
        table[0x160 / 8] = (void*)&vInventory;
        table[0x2F8 / 8] = (void*)&vStorage;
        table[0x330 / 8] = (void*)&vDestroyed;
        table[0x3B0 / 8] = (void*)&vProduction;
        table[0x4A0 / 8] = (void*)&vCanHave;
        table[0x548 / 8] = (void*)&vHeld;
        table[0x550 / 8] = (void*)&vOutput;
        table[0x588 / 8] = (void*)&vInputCount;
        table[0x590 / 8] = (void*)&vInput;
        T* o = static_cast<T*>(calloc(1, bytes));
        *(void***)o = table;
        RootObjectBase* base = o;
        new (&base->handle) hand();
        base->handle.type = type;
        base->handle.container = 7;
        base->handle.containerSerial = 1;
        base->handle.index = ++nextIndex;
        base->handle.serial = 3;
        Obj& f = objects[o];
        f.name = name;
        f.pos = pos;
        f.data = data;
        return o;
    }

    GameData* record(const char* name, const char* id)
    {
        GameData* d = blank<GameData>();
        new (&d->name) std::string(name);
        new (&d->stringID) std::string(id);
        d->type = (itemType)4;
        return d;
    }

    Building* building(const char* name, float x, GameData* data)
    {
        Building* b = object<Building>(name, (itemType)0, sizeof(ProductionBuilding), Ogre::Vector3(x, 0, 0), data);
        buildings[b->handle.index] = b;
        objects[b].storage = true;
        b->_buildState.isComplete = true;
        local.push_back(b);
        return b;
    }

    StorageBuilding::ConsumptionItem* slot(GameData* item)
    {
        StorageBuilding::ConsumptionItem* c = blank<StorageBuilding::ConsumptionItem>();
        c->item = item;
        return c;
    }

    // A storage for one item.
    Building* box(const char* name, float x, GameData* data, GameData* item, int units)
    {
        Building* b = building(name, x, data);
        objects[b].inputs.push_back(slot(item));
        static_cast<StorageBuilding*>(static_cast<UseableStuff*>(b))->productionItem = objects[b].inputs[0];
        objects[b].stock.count[item] = units;
        return b;
    }

    // A machine that makes `output` from `input` (0: from nothing).
    Building* machine(const char* name, float x, GameData* data, GameData* input, GameData* output, int units)
    {
        Building* b = building(name, x, data);
        objects[b].production = true;
        objects[b].output = output;
        if (input)
            objects[b].inputs.push_back(slot(input));
        objects[b].stock.count[output] = units;
        return b;
    }

    Item* loose(GameData* data)
    {
        Item* item = object<Item>("loose", (itemType)4, 0x400, Ogre::Vector3(0, 0, 0), data);
        items[item->handle.index] = item;
        ground.push_back(item);
        return item;
    }

    Character* character(const char* name, bool player)
    {
        Character* c = object<Character>(name, (itemType)1, sizeof(Character), Ogre::Vector3(0, 0, 0), 0);
        AI* ai = blank<AI>();
        ai->me = c;
        ai->resultsCache.ai = ai;
        new (&ai->resultsCache.resourceSourceCache) std::map<GameData*, hand>();
        ai->taskSystemAI = blank<AITaskSytem>();
        ai->taskSystemAI->me = c;
        objects[c].ai = ai;
        objects[c].player = player;
        characters[c->handle.index] = c;
        return c;
    }

    hand of(RootObjectBase* o) { return o->getHandle(); }

    Task* job(Character* c, int type, Building* target)
    {
        Task* t = new Task;
        t->subject = of(target);
        t->type = type;
        jobs[c].push_back(t);
        return t;
    }
}
