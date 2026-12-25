// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The AI thread. The game keeps doing its own search; we narrow the list of buildings it searches.
// Without marks every hook only calls the original.
#include "plugin.h"

#include <string.h>

namespace js
{
    bool g_takeRules, g_storeRules;

    namespace
    {
        typedef float (*FindForMeFn)(AI*, const hand&, hand&, bool);
        typedef float (*GetSourceFn)(AI::AIResultsCacher*, hand&, GameData*, StorageBuilding*);
        typedef StorageBuilding* (*FindStorageFn)(AI*, GameData*, StorageBuilding*);
        typedef void (*LocalMachinesFn)(AI*, lektor<Building*>&, unsigned int);
        typedef bool (*GroundFn)(AI*, Item*);
        typedef void (*SetGoalFn)(AITaskSytem*, Tasker*, float, int);
        typedef bool (*SetActionFn)(CharBody*, Tasker*);

        FindForMeFn o_source, o_destination;
        GetSourceFn o_getSource;
        FindStorageFn o_storage;
        LocalMachinesFn o_localMachines;
        GroundFn o_ground;
        SetGoalFn o_setGoal;
        SetActionFn o_setAction;

        // The player's hero this call is about, or 0: everything else goes straight to the game.
        Character* player(Character* c)
        {
            try
            {
                if (c && healthy() && c->isPlayerCharacter())
                    return c;
            }
            catch (...) { fail("hero"); }
            return 0;
        }

        // The hero's marked jobs that are still in the job list; `list` is filled when there are any.
        Jobs marksOf(Character* hero, std::vector<JobEntry>& list)
        {
            Jobs jobs = g_store.jobsOf(toId(hero->getHandle()), hero->getName());
            if (jobs.empty())
                return jobs;
            list = jobList(hero);
            return liveJobs(jobs, targetsOf(list));
        }

        template <class T> struct Restore
        {
            T& value;
            const T old;
            Restore(T& v, const T& now) : value(v), old(v) { value = now; }
            ~Restore() { value = old; }
        private:
            Restore& operator=(const Restore&);
        };

        // ---- take from ----

        float h_source(AI* self, const hand& in, hand& out, bool justAsking)
        {
            Character* hero = g_takeRules && self ? player(self->me) : 0;
            if (!hero)
                return o_source(self, in, out, justAsking);
            Ctx& c = ctx();
            const hand target(in); // `out` may be the same variable
            Restore<Character*> who(c.sourceHero, hero);
            Restore<hand> what(c.sourceTarget, target);
            return o_source(self, in, out, justAsking);
        }

        struct SourcePlan
        {
            Character* hero;
            Place target;
            std::string item;
            std::vector<Mark> allowed;
            std::vector<Building*> buildings; // the marked ones the game would search
            std::vector<int> counts;
            std::vector<size_t> order;
        };

        // True when this search is limited by marks.
        bool planSource(AI::AIResultsCacher* self, GameData* item, SourcePlan& p)
        {
            Ctx& c = ctx();
            AI* ai = self ? self->ai : 0;
            if (!c.sourceHero || !ai || ai->me != c.sourceHero || !item)
                return false;
            p.hero = c.sourceHero;
            std::vector<JobEntry> list;
            const Jobs jobs = marksOf(p.hero, list);
            if (jobs.empty())
                return false;
            p.target = placeOf(c.sourceTarget);
            p.item = sidOf(item);
            if (!takeLimit(jobs, p.target, p.item, p.allowed))
                return false;

            c.machines.clear();
            {
                Restore<bool> own(c.ownQuery, true);
                ai->getAllLocalMachines(c.machines, MACHINE_MASK);
            }
            for (uint32_t i = 0; i < c.machines.size(); ++i)
            {
                Building* b = c.machines.stuff[i];
                if (!b || !marked(p.allowed, placeOf(b)))
                    continue;
                Inventory* inventory = b->getInventory();
                p.buildings.push_back(b);
                p.counts.push_back(inventory ? inventory->countItems(item) : 0);
            }
            const Id held = g_store.heldSource(toId(p.hero->getHandle()), p.target, p.item);
            int heldIndex = -1;
            for (size_t i = 0; i < p.buildings.size(); ++i)
                if (toId(p.buildings[i]->getHandle()) == held)
                    heldIndex = (int)i;
            p.order = order(p.counts, heldIndex);
            return true;
        }

        std::string listed(const std::vector<Building*>& buildings, const std::vector<int>& counts)
        {
            std::ostringstream s;
            for (size_t i = 0; i < buildings.size(); ++i)
                s << (i ? "; " : "") << label(buildings[i]) << ':' << counts[i];
            return s.str().empty() ? "-" : s.str();
        }

        void reportSource(const SourcePlan& p, GameData* item, Building* chosen)
        {
            const std::string at = label(toHand(p.target.id).getBuilding());
            std::string names;
            for (size_t i = 0; i < p.buildings.size(); ++i)
                names += label(p.buildings[i]) + ';';
            const std::string key = p.hero->getHandle().toString() + " SOURCE " + at + ' ' + p.item;
            if (!changed(key, label(chosen) + ' ' + names))
                return;
            Line line(chosen ? "SOURCE" : "NONE", p.hero);
            line.f("side", "take").f("job", at).f("item", nameOf(item)).f("marks", p.allowed.size())
                .f("seen", listed(p.buildings, p.counts)).f("chosen", label(chosen)).write();
        }

        float h_getSource(AI::AIResultsCacher* self, hand& found, GameData* item, StorageBuilding* skip)
        {
            SourcePlan plan;
            bool limited = false;
            try
            {
                limited = g_takeRules && healthy() && planSource(self, item, plan);
            }
            catch (...) { fail("source plan"); }
            if (!limited)
                return o_getSource(self, found, item, skip);

            Ctx& c = ctx();
            float score = 0;
            Building* chosen = 0;
            // The game leaves `found` as it was when it finds nothing: every call starts from the caller's value,
            // and success is the offered building in `found` with a score (0 on failure).
            const hand before(found);
            try
            {
                std::vector<Building*> one;
                Restore<const std::vector<Building*>*> narrow(c.only, &one);
                Restore<const std::vector<Mark>*> noMarks(c.marks, 0);
                Restore<bool> ground(c.banGround, true);
                // Fullest first, one building in the list at a time, until the game accepts one.
                for (size_t k = 0; k < plan.order.size() && !chosen; ++k)
                {
                    one.assign(1, plan.buildings[plan.order[k]]);
                    self->resourceSourceCache.erase(item);
                    found = before;
                    score = o_getSource(self, found, item, skip);
                    if (score > 0 && toId(found) == toId(one[0]->getHandle()))
                        chosen = one[0];
                }
                if (!chosen)
                {
                    // No marked source will do: let the game say so itself, with nothing to search.
                    one.clear();
                    self->resourceSourceCache.erase(item);
                    found = before;
                    score = o_getSource(self, found, item, skip);
                }
                // The entry is per item for the whole AI update: another job must not inherit this answer.
                self->resourceSourceCache.erase(item);
            }
            catch (...)
            {
                fail("source search");
                found = before;
                return o_getSource(self, found, item, skip);
            }
            try
            {
                if (chosen)
                    g_store.hold(toId(plan.hero->getHandle()), plan.target, plan.item, toId(chosen->getHandle()));
                reportSource(plan, item, chosen);
                if (!found.isNull() && toId(found) != toId(before)
                    && (!chosen || toId(found) != toId(chosen->getHandle())))
                    Line("LEAK", plan.hero).f("how", "search").f("found", found.toString()).f("item", nameOf(item)).write();
            }
            catch (...) { fail("source report"); }
            return score;
        }

        bool h_ground(AI* self, Item* item)
        {
            if (ctx().banGround)
                return false;
            return o_ground(self, item);
        }

        // ---- store in ----

        float h_destination(AI* self, const hand& in, hand& out, bool justAsking)
        {
            if (!g_storeRules)
                return o_destination(self, in, out, justAsking);
            Ctx& c = ctx();
            const hand target(in);
            Restore<int> depth(c.destinations, c.destinations + 1);
            Restore<hand> what(c.destinationOf, target);
            return o_destination(self, in, out, justAsking);
        }

        struct StorePlan
        {
            Character* hero;
            std::vector<Mark> allowed;
            Building* from;
            bool destination;
        };

        bool planStore(AI* self, GameData* needed, StorageBuilding* skip, StorePlan& p)
        {
            p.hero = self ? player(self->me) : 0;
            if (!p.hero || !needed)
                return false;
            std::vector<JobEntry> list;
            const Jobs jobs = marksOf(p.hero, list);
            if (jobs.empty())
                return false;
            Ctx& c = ctx();
            p.destination = c.destinations > 0;
            p.from = skip ? static_cast<Building*>(skip) : (p.destination ? c.destinationOf.getBuilding() : 0);
            Place subject;
            StoreAsk ask;
            ask.destination = p.destination;
            if (p.from)
            {
                subject = placeOf(p.from);
                ask.subject = &subject;
                ask.ownMachine = ownMachine(list, p.from);
            }
            return storeLimit(jobs, ask, sidOf(needed), p.allowed);
        }

        void reportStore(const StorePlan& p, GameData* needed, Building* result, const std::vector<Building*>& kept)
        {
            std::string names;
            for (size_t i = 0; i < kept.size(); ++i)
                names += label(kept[i]) + ';';
            const std::string key = p.hero->getHandle().toString() + (p.destination ? " DEST " : " CHECK ")
                + label(p.from) + ' ' + sidOf(needed);
            if (!changed(key, label(result) + ' ' + names))
                return;
            std::ostringstream seen;
            for (size_t i = 0; i < kept.size(); ++i)
            {
                Inventory* inventory = kept[i]->getInventory();
                StorageBuilding* store = kept[i]->getFunctionStuff();
                seen << (i ? "; " : "") << label(kept[i]) << ':' << (inventory ? inventory->countItems(needed) : 0)
                     << (store && !store->canHaveSomeOfThese(needed) ? " full" : "");
            }
            Line line(result ? "DEST" : "NONE", p.hero);
            line.f("side", "store").f("from", label(p.from)).f("ask", p.destination ? "place" : "check")
                .f("item", nameOf(needed)).f("marks", p.allowed.size())
                .f("seen", seen.str().empty() ? std::string("-") : seen.str()).f("chosen", label(result)).write();
        }

        StorageBuilding* h_storage(AI* self, GameData* needed, StorageBuilding* skip)
        {
            StorePlan plan;
            bool limited = false;
            try
            {
                limited = g_storeRules && healthy() && planStore(self, needed, skip, plan);
            }
            catch (...) { fail("store plan"); }
            if (!limited)
                return o_storage(self, needed, skip);

            Ctx& c = ctx();
            StorageBuilding* result = 0;
            {
                c.kept.clear();
                Restore<const std::vector<Mark>*> narrow(c.marks, &plan.allowed);
                Restore<const std::vector<Building*>*> noOnly(c.only, 0);
                result = o_storage(self, needed, skip);
            }
            try
            {
                reportStore(plan, needed, static_cast<Building*>(result), c.kept);
            }
            catch (...) { fail("store report"); }
            return result;
        }

        void h_localMachines(AI* self, lektor<Building*>& out, unsigned int functions)
        {
            o_localMachines(self, out, functions);
            try
            {
                Ctx& c = ctx();
                if (c.ownQuery || functions != MACHINE_MASK || (!c.only && !c.marks))
                    return;
                std::vector<Building*> keep;
                for (uint32_t i = 0; i < out.count; ++i)
                {
                    Building* b = out.stuff[i];
                    bool wanted = false;
                    if (b && c.only)
                        for (size_t k = 0; k < c.only->size(); ++k)
                            wanted = wanted || (*c.only)[k] == b;
                    else if (b)
                        wanted = marked(*c.marks, placeOf(b));
                    if (wanted)
                        keep.push_back(b);
                }
                for (size_t i = 0; i < keep.size(); ++i)
                    out.stuff[i] = keep[i];
                out.count = (uint32_t)keep.size();
                if (c.marks)
                    c.kept.insert(c.kept.end(), keep.begin(), keep.end());
            }
            catch (...) { fail("narrow"); }
        }

        // ---- the hero went past the marks ----

        // `goal`: a new goal of the hero; otherwise the step of the plan the body starts on.
        void leak(Character* hero, bool goal, int task, const hand& subject)
        {
            std::vector<JobEntry> list;
            const Jobs jobs = marksOf(hero, list);
            if (jobs.empty())
                return;
            const bool puts = goal || task == 93 || task == 114 || task == 124 || task == 242;

            // The job being worked: its target is the subject of the hero's current goal.
            AITaskSytem* tasks = tasksOf(hero);
            Jobs considered;
            Place current;
            bool listed = false; // the current goal is a job of the list, with marks or without
            if (tasks)
            {
                current = placeOf(tasks->currentGoal.subject);
                for (size_t i = 0; i < jobs.size(); ++i)
                    if (samePlace(jobs[i].target, current))
                        considered.push_back(jobs[i]);
                for (size_t i = 0; i < list.size(); ++i)
                    listed = listed || samePlace(placeOf(list[i].target), current);
            }
            const bool working = !considered.empty();
            if (!working)
                considered = jobs;
            // Busy with a job that has no marks: nothing limits what it takes. Putting away still follows rule 8.
            const bool unmarked = listed && !working;
            const bool takes = !unmarked && (goal || task == 92 || task == 247 || task == 113 || task == 284);

            std::string dir;
            GameData* what = 0;
            std::string at;
            std::vector<Mark> allowed;
            if (Building* b = subject.getBuilding())
            {
                const Place place = placeOf(b);
                for (size_t i = 0; i < list.size(); ++i) // going to a job's own target is the job itself
                    if ((goal || (listed && samePlace(placeOf(list[i].target), current)))
                        && samePlace(placeOf(list[i].target), place))
                        return;
                const Facts facts(b);
                if (!facts.usable)
                    return;
                const std::vector<GameData*>& there = facts.production ? facts.outputs : facts.held;
                for (size_t i = 0; takes && dir.empty() && i < there.size(); ++i)
                    for (size_t k = 0; dir.empty() && k < considered.size(); ++k)
                        if (takeLimit(Jobs(1, considered[k]), considered[k].target, sidOf(there[i]), allowed)
                            && !marked(allowed, place))
                        {
                            dir = "take";
                            what = there[i];
                        }
                const Resources accepted = sids(facts.inputs);
                for (size_t k = 0; puts && dir.empty() && k < considered.size(); ++k)
                    for (size_t n = 0; dir.empty() && n < considered[k].outputs.size(); ++n)
                    {
                        const std::string& item = considered[k].outputs[n];
                        if (!facts.anyInput && (accepted.empty() || !gives(accepted, item)))
                            continue;
                        StoreAsk ask;
                        ask.subject = &considered[k].target;
                        ask.ownMachine = !considered[k].storageTarget;
                        ask.destination = true;
                        if (storeLimit(jobs, ask, item, allowed) && !marked(allowed, place))
                            dir = "store";
                    }
                at = label(b);
            }
            else if (Item* item = subject.getItem())
            {
                if (item->isInInventory || unmarked)
                    return;
                GameData* data = item->getGameData();
                for (size_t k = 0; dir.empty() && k < considered.size(); ++k)
                    if (takeLimit(Jobs(1, considered[k]), considered[k].target, sidOf(data), allowed))
                    {
                        dir = "ground";
                        what = data;
                    }
                at = "item " + subject.toString();
            }
            if (dir.empty())
                return;
            const std::string key = hero->getHandle().toString() + " LEAK " + at + ' ' + dir;
            if (changed(key, ""))
                Line("LEAK", hero).f("how", goal ? "goal" : "action").f("task", task).f("dir", dir).f("at", at)
                    .f("item", nameOf(what))
                    .f("job", working ? label(toHand(considered[0].target.id).getBuilding()) : std::string("-")).write();
        }

        void h_setGoal(AITaskSytem* self, Tasker* task, float score, int priority)
        {
            o_setGoal(self, task, score, priority);
            try
            {
                Character* hero = self ? player(self->me) : 0;
                if (hero && self->currentGoal.taskData)
                    leak(hero, true, (int)self->currentGoal.key(), self->currentGoal.subject);
            }
            catch (...) { fail("goal"); }
        }

        bool h_setAction(CharBody* self, Tasker* task)
        {
            const bool result = o_setAction(self, task);
            try
            {
                Character* hero = self && task ? player(self->character) : 0;
                if (hero)
                {
                    TaskMatch match(task);
                    if (match.taskData)
                        leak(hero, false, (int)match.key(), match.subject);
                }
            }
            catch (...) { fail("action"); }
            return result;
        }
    }

    void installAi(std::string& report)
    {
        const bool source = install(report, "findResourceSourceForMe", &AI::findResourceSourceForMe, &h_source, &o_source);
        const bool getSource = install(report, "getResourceSource", &AI::AIResultsCacher::getResourceSource,
                                       &h_getSource, &o_getSource);
        const bool destination = install(report, "findResourceDestinationForMe", &AI::findResourceDestinationForMe,
                                         &h_destination, &o_destination);
        const bool storage = install(report, "findResourceStorageBulidingFor", &AI::findResourceStorageBulidingFor,
                                     &h_storage, &o_storage);
        const bool local = install(report, "getAllLocalMachines", &AI::getAllLocalMachines, &h_localMachines,
                                   &o_localMachines);
        const bool ground = install(report, "itemOnGroundStealingCheckIsSafe", &AI::itemOnGroundStealingCheckIsSafe,
                                    &h_ground, &o_ground);
        install(report, "setCurrentGoal", &AITaskSytem::_NV_setCurrentGoal, &h_setGoal, &o_setGoal);
        install(report, "setCurrentAction", static_cast<bool (CharBody::*)(Tasker*)>(&CharBody::_NV_setCurrentAction),
                &h_setAction, &o_setAction);
        // A rule with a hook missing would give a wrong answer, so it is off as a whole.
        g_takeRules = source && getSource && local && ground;
        g_storeRules = destination && storage && local;
    }
}
