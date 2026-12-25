// Job Sources. SPDX-License-Identifier: GPL-3.0-only
#include "jobs.h"

#include <sstream>

namespace js
{
    namespace
    {
        const float BASE_RANGE = 6517.0f; // the game's own search range for a base
        const int MOST = 10000;           // buildings asked from the game at once

        // The job lists of a game just loaded may still be filling up: nothing is forgotten for this long.
        const unsigned __int64 SETTLE_MS = 5000;

        Absences g_absences;
        bool g_loaded;                   // set by a load or a new game until the next check
        unsigned __int64 g_judgeFrom;

        void add(std::vector<GameData*>& list, GameData* item, itemType only)
        {
            if (item && (only == (itemType)0 || item->type == only) && !Facts::in(list, item))
                list.push_back(item);
        }

        // The resources of this side of the job that the building gives (TAKE) or accepts (STORE).
        std::vector<GameData*> relevant(const Facts& facts, const JobView& job, Side side)
        {
            std::vector<GameData*> items;
            if (!facts.usable)
                return items;
            if (side == STORE)
            {
                for (size_t i = 0; i < job.outputs.size(); ++i)
                    if (facts.accepts(job.outputs[i]))
                        items.push_back(job.outputs[i]);
                return items;
            }
            const std::vector<GameData*>& there = facts.production ? facts.outputs : facts.held;
            if (job.anyInput) // hauling to a storage for anything: whatever is there to be had
            {
                for (size_t i = 0; i < there.size(); ++i)
                    add(items, there[i], job.onlyType);
                for (size_t i = 0; !facts.production && i < facts.inputs.size(); ++i)
                    add(items, facts.inputs[i], job.onlyType);
                return items;
            }
            for (size_t i = 0; i < job.inputs.size(); ++i)
                if (Facts::in(there, job.inputs[i]) || (!facts.production && facts.accepts(job.inputs[i])))
                    items.push_back(job.inputs[i]);
            return items;
        }

        // May this building get a badge without being marked already?
        bool suits(Building* b, Building* target, const JobView& job, Side side)
        {
            if (b->getGameData() == target->getGameData()) // the game never carries between buildings of one type
                return false;
            if (!b->_buildState.isComplete || b->isDestroyed())
                return false;
            if (b->getTown() != target->getTown() || b->getFaction() != target->getFaction())
                return false;
            if (side == TAKE && b->isFoliage) // a natural vein is mined, not taken from
                return false;
            return !relevant(Facts(b), job, side).empty();
        }

        // What marking records.
        Mark markOf(Building* b, Side side)
        {
            Mark mark;
            mark.place = placeOf(b);
            const Facts facts(b);
            if (side == TAKE && facts.production)
                mark.resources = sids(facts.outputs);
            else if (!facts.anyInput)
                mark.resources = sids(facts.inputs);
            return mark; // empty: a storage that takes anything
        }

        Job recordOf(Character* hero, const JobView& job, Building* target)
        {
            Job record;
            record.hero = toId(hero->getHandle());
            record.heroName = hero->getName();
            record.bound = true;
            record.target = placeOf(target);
            record.storageTarget = job.type == 124;
            record.outputs = sids(job.outputs);
            return record;
        }

        JobInfo infoOf(const JobView& job, Building* target)
        {
            JobInfo info;
            info.target = placeOf(target);
            info.storageTarget = job.type == 124;
            info.inputs = sids(job.inputs);
            info.anyInput = job.anyInput;
            info.outputs = sids(job.outputs);
            return info;
        }

        std::string marksText(const Id& hero, const Place& target, Side side)
        {
            std::ostringstream s;
            Job job;
            if (g_store.find(hero, target, job))
                for (size_t i = 0; i < job.marks(side).size(); ++i)
                {
                    const Mark& mark = job.marks(side)[i];
                    s << mark.place.id.index << '.' << mark.place.id.serial;
                    for (size_t k = 0; k < mark.resources.size(); ++k)
                        s << ' ' << mark.resources[k];
                    s << ';';
                }
            return s.str();
        }

        const char* sideName(Side side) { return side == TAKE ? "take" : "store"; }
    }

    bool viewJob(int type, const hand& target, JobView& out)
    {
        out = JobView();
        Building* b = usesMarks(type) ? target.getBuilding() : 0;
        if (!b)
            return false;
        const Facts facts(b);
        if (!facts.usable)
            return false;
        out.type = type;
        out.target = target;
        if (type == 124)
        {
            out.inputs = facts.inputs;
            out.anyInput = facts.anyInput;
            out.onlyType = facts.onlyType;
            out.canTake = true;
            return true;
        }
        if (!facts.production)
            return false;
        out.inputs = facts.inputs;
        out.outputs = facts.outputs;
        out.canTake = type == 87 && !facts.inputs.empty();
        out.canStore = !facts.outputs.empty();
        return out.canTake || out.canStore;
    }

    void candidates(Character* hero, const JobView& job, Side side, std::vector<Building*>& out)
    {
        out.clear();
        Building* target = job.target.getBuilding();
        if (!hero || !target || !job.offers(side) || !ou)
            return;
        static lektor<RootObject*> found; // main thread only; lektor has no destructor
        found.clear();
        ou->getObjectsWithinSphere(found, target->getPosition(), BASE_RANGE, (itemType)0, MOST, target);
        Job record;
        const bool known = g_store.find(toId(hero->getHandle()), placeOf(target), record);
        for (uint32_t i = 0; i < found.count; ++i)
        {
            Building* b = static_cast<Building*>(found.stuff[i]);
            if (!b || b == target)
                continue;
            // A marked building always has its badge, so that it can be unmarked.
            if ((known && marked(record.marks(side), placeOf(b))) || suits(b, target, job, side))
                out.push_back(b);
        }
    }

    bool isMarked(Character* hero, const hand& target, Side side, Building* b)
    {
        Job job;
        return hero && b && g_store.find(toId(hero->getHandle()), placeOf(target), job)
            && marked(job.marks(side), placeOf(b));
    }

    bool hasMarks(Character* hero, const hand& target)
    {
        Job job;
        return hero && g_store.find(toId(hero->getHandle()), placeOf(target), job)
            && (!job.take.empty() || !job.store.empty());
    }

    void toggle(Character* hero, const JobView& job, Side side, Building* b)
    {
        Building* target = job.target.getBuilding();
        if (!hero || !target || !b)
            return;
        const bool on = !isMarked(hero, job.target, side, b);
        g_store.setMark(recordOf(hero, job, target), side, markOf(b, side), on);
        Line("MARK", hero).f("side", sideName(side)).f("job", label(target)).f("at", label(b)).f("on", on).write();
        forgetChanges(); // the next decision is worth a line again
    }

    void clearSide(Character* hero, const JobView& job, Side side)
    {
        Building* target = job.target.getBuilding();
        if (!hero || !target)
            return;
        g_store.clearMarks(toId(hero->getHandle()), placeOf(target), side);
        Line("MARK", hero).f("side", sideName(side)).f("job", label(target)).f("at", "all").f("on", false).write();
        forgetChanges();
    }

    int applyAll(Character* hero, const JobView& job, Side side)
    {
        Building* target = job.target.getBuilding();
        if (!hero || !target)
            return 0;
        const Id id = toId(hero->getHandle());
        const std::vector<JobEntry> list = jobList(hero);
        std::vector<JobInfo> others;
        std::vector<std::string> before;
        for (size_t i = 0; i < list.size(); ++i)
        {
            JobView view;
            if (!viewJob(list[i].type, list[i].target, view))
                continue;
            const JobInfo info = infoOf(view, list[i].target.getBuilding());
            bool listed = samePlace(info.target, placeOf(target));
            for (size_t k = 0; k < others.size(); ++k)
                listed = listed || samePlace(others[k].target, info.target);
            if (listed)
                continue;
            others.push_back(info);
            before.push_back(marksText(id, info.target, side));
        }
        g_store.applyToAll(id, side, infoOf(job, target), others);
        int changed = 0;
        for (size_t i = 0; i < others.size(); ++i)
            changed += marksText(id, others[i].target, side) != before[i];
        Line("MARK", hero).f("side", sideName(side)).f("job", label(target)).f("at", "apply to all")
            .f("jobs", changed).write();
        forgetChanges();
        return changed;
    }

    std::string describe(const JobView& job, Side side, Building* b)
    {
        if (!b)
            return std::string();
        std::ostringstream s;
        s << b->getName();
        const std::vector<GameData*> items = relevant(Facts(b), job, side);
        Inventory* inventory = b->getInventory();
        StorageBuilding* store = b->getFunctionStuff();
        for (size_t i = 0; i < items.size(); ++i)
        {
            s << '\n' << nameOf(items[i]) << ": " << (inventory ? inventory->countItems(items[i]) : 0);
            if (side == STORE && store && !store->canHaveSomeOfThese(items[i]))
                s << " (full)";
        }
        return s.str();
    }

    bool startsAs(const unsigned char* at, const unsigned char* head, size_t size)
    {
        // AddHook is MinHook: it writes `jmp rel32` over the first 5 bytes and leaves the rest.
        const size_t hooked = at[0] == 0xE9 ? 5 : 0;
        return memcmp(at + hooked, head + hooked, size - hooked) == 0;
    }

    const void* instanceFor(const unsigned char* code, size_t size, const void* method)
    {
        const unsigned char* found = 0;
        for (size_t i = 0; i + 12 <= size; ++i)
        {
            const unsigned char* p = code + i;
            if (p[0] != 0x48 || p[1] != 0x8D || p[2] != 0x0D || p[7] != 0xE8)
                continue;
            const unsigned char* callee = p + 12 + *reinterpret_cast<const int*>(p + 8);
            if (callee != method && callee >= code && callee + 5 <= code + size && *callee == 0xE9)
                callee += 5 + *reinterpret_cast<const int*>(callee + 1); // through the linker's jump table
            if (callee != method)
                continue;
            const unsigned char* object = p + 7 + *reinterpret_cast<const int*>(p + 3);
            if (found && found != object)
                return 0;
            found = object;
        }
        return found;
    }

    void upkeepReset()
    {
        g_absences.clear();
        g_loaded = true;
    }

    void upkeep(unsigned __int64 nowMs)
    {
        if (g_loaded)
        {
            g_judgeFrom = nowMs + SETTLE_MS;
            g_loaded = false;
        }
        Jobs jobs = g_store.all();
        if (jobs.empty() || !ou || !ou->player)
            return;
        std::vector<Character*> squad;
        std::vector<Member> members;
        const lektor<Character*>& list = ou->player->playerCharacters;
        for (uint32_t i = 0; i < list.count; ++i)
            if (Character* c = list.stuff[i])
            {
                Member member;
                member.id = toId(c->getHandle());
                member.name = c->getName();
                squad.push_back(c);
                members.push_back(member);
            }

        // Records from a save find their hero; a renamed hero keeps theirs.
        for (size_t i = 0; i < jobs.size(); ++i)
        {
            const Job& job = jobs[i];
            int found = -1;
            if (!job.bound)
                found = findHero(job.hero, job.heroName, false, members);
            else
                for (size_t k = 0; k < members.size(); ++k)
                    if (members[k].id == job.hero && members[k].name != job.heroName)
                        found = (int)k;
            if (found >= 0)
                g_store.rebind(job.hero, job.heroName, members[found].id, members[found].name);
        }

        jobs = g_store.all();
        for (size_t i = 0; i < jobs.size(); ++i)
        {
            const Job& job = jobs[i];
            Character* hero = 0;
            for (size_t k = 0; job.bound && k < members.size(); ++k)
                if (members[k].id == job.hero)
                    hero = squad[k];
            if (!hero || !tasksOf(hero))
                continue; // not loaded: nothing can be said about the job list

            const std::vector<JobEntry> entries = jobList(hero);
            Building* target = 0;
            bool present = false, allLoaded = true;
            for (size_t k = 0; k < entries.size(); ++k)
            {
                Building* b = entries[k].target.getBuilding();
                allLoaded = allLoaded && b != 0;
                if (samePlace(placeOf(entries[k].target), job.target))
                {
                    present = true;
                    target = b;
                }
            }
            if (present && target && job.outputs.empty() && !job.storageTarget)
            {
                const Facts facts(target);
                if (facts.production)
                    g_store.learnOutputs(job.hero, job.target, sids(facts.outputs));
            }
            if (!present)
            {
                // After an import a handle may differ: without the target itself or all the others, do not judge.
                Building* own = toHand(job.target.id).getBuilding();
                if (!(own && samePlace(placeOf(own), job.target)) && !allLoaded)
                    present = true;
            }
            if (nowMs >= g_judgeFrom && g_absences.gone(jobKey(job), present, nowMs))
            {
                g_store.forget(job.hero, job.target);
                Building* own = toHand(job.target.id).getBuilding();
                Line("FORGET", hero).f("job", own ? label(own) : job.target.record).write();
            }
        }
    }
}
