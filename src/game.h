// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The game side: KenshiLib headers, layout checks and the translation of game objects into the core's types.
#pragma once

#include <Debug.h>
#include <core/Functions.h>
#include <kenshi/Kenshi.h>
#include <kenshi/Globals.h>
#include <kenshi/GameWorld.h>
#include <kenshi/PlayerInterface.h>
#include <kenshi/Faction.h>
#include <kenshi/Character.h>
#include <kenshi/CharBody.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/GameData.h>
// AI.h declares CharacterMessage as a class, Character.h defines it as an enum.
#define CharacterMessage CharacterMessageInAI
#include <kenshi/AI/AI.h>
#undef CharacterMessage
#include <kenshi/AI/AITaskSystem.h>
#include <kenshi/Building/Building.h>
#include <kenshi/Building/StorageBuilding.h>
#include <kenshi/Building/ProductionBuilding.h>

#include "core.h"

#include <stddef.h>
#include <algorithm>
#include <string>
#include <vector>

// The headers and the compiler must lay the fields we read out as the game does.
static_assert(sizeof(hand) == 0x20, "hand");
static_assert(offsetof(AI, me) == 0x2F8, "AI::me");
static_assert(offsetof(AI, taskSystemAI) == 0x20, "AI::taskSystemAI");
static_assert(offsetof(AI, resultsCache) == 0x208, "AI::resultsCache");
static_assert(offsetof(AI::AIResultsCacher, resourceSourceCache) == 0x80, "resourceSourceCache");
static_assert(offsetof(OrdersReceiver, me) == 0x8, "OrdersReceiver::me");
static_assert(offsetof(OrdersReceiver, currentGoal) == 0x1C0, "currentGoal");
static_assert(offsetof(TaskMatch, subject) == 0x8, "TaskMatch::subject");
static_assert(offsetof(CharBody, character) == 0x18, "CharBody::character");
static_assert(offsetof(GameData, name) == 0x28, "GameData::name");
static_assert(offsetof(GameData, stringID) == 0x58, "GameData::stringID");
static_assert(offsetof(GameWorld, player) == 0x580, "GameWorld::player");
static_assert(offsetof(Building, isFoliage) == 0xC0, "Building::isFoliage");
static_assert(offsetof(Building, _buildState) == 0x160, "Building::_buildState");
static_assert(offsetof(StorageBuilding, productionItem) == 0x448, "StorageBuilding::productionItem");
static_assert(offsetof(StorageBuilding, manyLimitItems) == 0x450, "StorageBuilding::manyLimitItems");
static_assert(offsetof(InventoryItemBase, isInInventory) == 0xD8, "isInInventory");
static_assert(sizeof(lektor<Building*>) == 0x18, "lektor");
static_assert(offsetof(lektor<Building*>, count) == 0x8 && offsetof(lektor<Building*>, stuff) == 0x10, "lektor fields");

namespace js
{
    const unsigned int MACHINE_MASK = 0x4002436; // the game's mask for sources and destinations

    inline Id toId(const hand& h) { return Id((unsigned int)h.type, h.container, h.containerSerial, h.index, h.serial); }

    inline hand toHand(const Id& id)
    {
        hand h;
        h.type = (itemType)id.type;
        h.container = id.container;
        h.containerSerial = id.containerSerial;
        h.index = id.index;
        h.serial = id.serial;
        return h;
    }

    inline std::string sidOf(GameData* d) { return d ? d->stringID : std::string(); }
    inline std::string nameOf(GameData* d) { return d ? d->name : std::string("-"); }

    inline Place placeOf(Building* b)
    {
        Place p;
        p.id = toId(b->getHandle());
        p.record = sidOf(b->getGameData());
        const Ogre::Vector3 at = b->getPosition();
        p.x = at.x;
        p.y = at.y;
        p.z = at.z;
        return p;
    }

    // A building that is not loaded is known by its handle only.
    inline Place placeOf(const hand& h)
    {
        if (Building* b = h.getBuilding())
            return placeOf(b);
        Place p;
        p.id = toId(h);
        return p;
    }

    // The job types that have a button and obey marks.
    inline bool usesMarks(int task)
    {
        return task == 87 /* operate machine */ || task == 124 /* haul to */ || task == 152 /* automatic machine */;
    }

    inline AITaskSytem* tasksOf(Character* hero)
    {
        AI* ai = hero ? hero->getAI() : 0;
        return ai ? ai->taskSystemAI : 0;
    }

    // One entry of the hero's job list.
    struct JobEntry
    {
        int type;
        hand target;
    };

    inline std::vector<JobEntry> jobList(Character* hero)
    {
        std::vector<JobEntry> list;
        AITaskSytem* tasks = tasksOf(hero);
        const int count = tasks ? tasks->getPermajobCount() : 0;
        for (int slot = 0; slot < count; ++slot)
        {
            const int type = (int)tasks->getPermajob(slot);
            const Tasker* task = usesMarks(type) ? tasks->getPermajobData(slot) : 0;
            if (!task)
                continue;
            TaskMatch match(const_cast<Tasker*>(task));
            JobEntry entry = { type, match.subject };
            list.push_back(entry);
        }
        return list;
    }

    inline std::vector<Place> targetsOf(const std::vector<JobEntry>& list)
    {
        std::vector<Place> targets;
        for (size_t i = 0; i < list.size(); ++i)
            targets.push_back(placeOf(list[i].target));
        return targets;
    }

    // Has the hero a job on this machine that carries its output away?
    inline bool ownMachine(const std::vector<JobEntry>& list, Building* b)
    {
        if (!b || !b->getProductionBuilding())
            return false;
        const Place place = placeOf(b);
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].type != 124 && samePlace(placeOf(list[i].target), place))
                return true;
        return false;
    }

    // lektor has no destructor, so the game's lists are read into one buffer per thread.
    lektor<GameData*>& scratchItems();

    // The game may name one item in two of its lists.
    inline void once(std::vector<GameData*>& list, GameData* item)
    {
        if (std::find(list.begin(), list.end(), item) == list.end())
            list.push_back(item);
    }

    // What a building gives and takes. Only buildings the AI can use for items have `usable`.
    struct Facts
    {
        bool usable, production, anyInput;
        itemType onlyType; // a storage limited to one type of item; BUILDING (0): no limit
        std::vector<GameData*> inputs, outputs, held;

        explicit Facts(Building* b) : usable(false), production(false), anyInput(false), onlyType((itemType)0)
        {
            StorageBuilding* store = b ? b->getFunctionStuff() : 0;
            if (!store)
                return; // a plain chest: the game never lets workers use it
            usable = true;
            if (b->getProductionBuilding())
            {
                production = true;
                if (GameData* out = store->getProductionItemData())
                    once(outputs, out);
                const int n = store->getNumConsumtionItems();
                for (int i = 0; i < n; ++i)
                {
                    StorageBuilding::ConsumptionItem* c = store->getConsumtionItems(i);
                    if (c && c->item)
                        once(inputs, c->item);
                }
                return;
            }
            if (store->productionItem && store->productionItem->item)
                once(inputs, store->productionItem->item);
            for (uint32_t i = 0; i < store->manyLimitItems.size(); ++i)
                if (store->manyLimitItems.stuff[i] && store->manyLimitItems.stuff[i]->item)
                    once(inputs, store->manyLimitItems.stuff[i]->item);
            if (inputs.empty())
            {
                anyInput = true;
                if (store->limitedByType())
                    onlyType = store->specialItemTypesOnly;
            }
            lektor<GameData*>& rid = scratchItems();
            rid.clear();
            store->getItemsWeWantRidOf(rid, false);
            for (uint32_t i = 0; i < rid.size(); ++i)
                if (rid.stuff[i])
                    once(held, rid.stuff[i]);
        }

        static bool in(const std::vector<GameData*>& list, GameData* item)
        {
            for (size_t i = 0; i < list.size(); ++i)
                if (list[i] == item)
                    return true;
            return false;
        }

        bool gives(GameData* item) const { return production ? in(outputs, item) : in(inputs, item) || in(held, item); }

        bool accepts(GameData* item) const
        {
            if (!anyInput)
                return in(inputs, item);
            return onlyType == (itemType)0 || (item && item->type == onlyType);
        }
    };

    inline Resources sids(const std::vector<GameData*>& list)
    {
        Resources r;
        for (size_t i = 0; i < list.size(); ++i)
            r.push_back(sidOf(list[i]));
        return r;
    }
}
