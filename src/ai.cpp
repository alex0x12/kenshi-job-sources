// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The AI thread. The game keeps doing its own search; we narrow the list of buildings it searches.
// Without marks every hook only calls the original.
#include "plugin.h"

#include <string.h>

namespace js
{
    bool g_takeRules, g_storeRules, g_hideRules;

    namespace
    {
        typedef float (*FindForMeFn)(AI*, const hand&, hand&, bool);
        typedef float (*GetSourceFn)(AI::AIResultsCacher*, hand&, GameData*, StorageBuilding*);
        typedef StorageBuilding* (*FindStorageFn)(AI*, GameData*, StorageBuilding*);
        typedef void (*LocalMachinesFn)(AI*, lektor<Building*>&, unsigned int);
        typedef bool (*GroundFn)(AI*, Item*);
        typedef void (*SetGoalFn)(AITaskSytem*, Tasker*, float, int);
        typedef bool (*SetActionFn)(CharBody*, Tasker*);
        typedef bool (*DestinationForFn)(AI*, const hand&, hand&, bool);
        typedef float (*PlanFn)(AITaskSytem*, Tasker*, bool, bool);
        typedef int (*JobCountFn)(const OrdersReceiver*);
        typedef const Tasker* (*JobDataFn)(const OrdersReceiver*, int);

        FindForMeFn o_source, o_destination;
        GetSourceFn o_getSource;
        FindStorageFn o_storage;
        LocalMachinesFn o_localMachines;
        GroundFn o_ground;
        SetGoalFn o_setGoal;
        SetActionFn o_setAction;
        DestinationForFn o_destinationFor;
        PlanFn o_plan;
        JobCountFn o_jobCount;
        JobDataFn o_jobData;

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

        // What the hero is working for: inside runGOAP the target of the job being planned, else the current
        // goal's. The game drops the goal between steps, so that one is often empty.
        hand workingFor(Character* hero)
        {
            AITaskSytem* tasks = tasksOf(hero);
            if (!tasks)
                return hand();
            const Ctx& c = ctx();
            return c.planner == tasks ? c.plannedFor : tasks->currentGoal.subject;
        }

        // The target of every slot of the job list, whatever the type of the job.
        std::vector<hand> slotTargets(Character* hero)
        {
            std::vector<hand> targets;
            AITaskSytem* tasks = tasksOf(hero);
            if (!tasks)
                return targets;
            Restore<const OrdersReceiver*> whole(ctx().listOf, 0);
            const int count = tasks->getPermajobCount();
            for (int slot = 0; slot < count; ++slot)
            {
                hand target;
                if (const Tasker* task = tasks->getPermajobData(slot))
                {
                    TaskMatch match(const_cast<Tasker*>(task));
                    target = match.subject;
                }
                targets.push_back(target);
            }
            return targets;
        }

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

        // ---- store in: the machines of the job list ----

        bool carries(Character* hero, GameData* item)
        {
            Inventory* hands = hero->getInventory();
            if (hands && hands->countItems(item) > 0)
                return true;
            ContainerItem* bag = hero->hasABackpackOn();
            Inventory* back = bag ? bag->getInventory() : 0;
            return back && back->countItems(item) > 0;
        }

        // One search of findResourceDestinationFor, as far as the hero's machines are concerned.
        struct Search
        {
            Character* hero;
            Jobs jobs;
            Building* about; // the building the game asks about, 0 when none
            bool hands;      // what the hero carries is part of the search
            Place subject, working;
            StoreAsk ask;
            Inventory* there; // of `about`: the game takes into the search only what lies in it
        };

        // True when this machine of the job list is to be left out; `why` is the item that does it.
        bool keptOut(const Search& s, const Facts& about, Building* machine, GameData*& why)
        {
            const Facts takes(machine);
            const Id hero = toId(s.hero->getHandle());
            OwnMachine own;
            own.place = placeOf(machine);
            for (size_t i = 0; i < takes.inputs.size(); ++i)
            {
                GameData* item = takes.inputs[i];
                const bool lies = s.there && s.there->countItems(item) > 0 && about.gives(item);
                if (!lies && !(s.hands && carries(s.hero, item)))
                    continue;
                const std::string sid = sidOf(item);
                own.items.push_back(sid);
                if (samePlace(g_store.carriedFor(hero, sid), own.place))
                    own.forIt.push_back(sid);
                if (lies && s.ask.ownMachine)
                    own.lying.push_back(sid);
            }
            std::string sid;
            if (!leftOut(s.jobs, s.ask, s.working, own, sid))
                return false;
            for (size_t i = 0; i < takes.inputs.size(); ++i)
                if (sidOf(takes.inputs[i]) == sid)
                    why = takes.inputs[i];
            return true;
        }

        void reportHidden(const Search& s, Building* machine, GameData* item)
        {
            const std::string from = label(s.about);
            const std::string key = s.hero->getHandle().toString() + " HIDE " + from + (s.hands ? " 1 " : " 0 ")
                + label(machine);
            if (changed(key, sidOf(item)))
                Line("HIDE", s.hero).f("from", from).f("hands", s.hands).f("item", nameOf(item))
                    .f("hidden", label(machine)).write();
        }

        // The slots of the job list the search may see. The game offers the machines of the list before any
        // storage, so an unmarked one would take what "Store in" sends elsewhere. False: none is left out.
        bool planSlots(Character* hero, const hand& forwhat, bool hands, std::vector<int>& shown)
        {
            std::vector<JobEntry> list;
            Search s;
            s.jobs = marksOf(hero, list);
            if (s.jobs.empty())
                return false;
            s.hero = hero;
            s.about = forwhat.getBuilding();
            s.hands = hands;
            s.working = placeOf(workingFor(hero));
            s.ask.destination = hands;
            if (s.about)
            {
                s.subject = placeOf(s.about);
                s.ask.subject = &s.subject;
                s.ask.ownMachine = ownMachine(list, s.about);
            }
            s.there = s.about ? s.about->getInventory() : 0;

            const Facts about(s.about);
            const std::vector<hand> targets = slotTargets(hero);
            for (size_t slot = 0; slot < targets.size(); ++slot)
            {
                Building* b = targets[slot].getBuilding();
                GameData* why = 0;
                // The building asked about is offered by the game itself, whatever the list says.
                if (b && b != s.about && b->getProductionBuilding() && keptOut(s, about, b, why))
                {
                    if (logging())
                        reportHidden(s, b, why);
                }
                else
                    shown.push_back((int)slot);
            }
            return shown.size() < targets.size();
        }

        bool h_destinationFor(AI* self, const hand& forwhat, hand& out, bool includeHands)
        {
            std::vector<int> shown;
            const OrdersReceiver* list = 0;
            try
            {
                Character* hero = g_storeRules && g_hideRules && self ? player(self->me) : 0;
                if (hero && planSlots(hero, forwhat, includeHands, shown))
                    list = self->taskSystemAI;
            }
            catch (...) { fail("hide plan"); }
            if (!list)
                return o_destinationFor(self, forwhat, out, includeHands);
            // The game's own list stays as it is: the main thread reads it. Only this call is answered otherwise.
            Ctx& c = ctx();
            Restore<const std::vector<int>*> slots(c.shown, &shown);
            Restore<const OrdersReceiver*> whose(c.listOf, list);
            return o_destinationFor(self, forwhat, out, includeHands);
        }

        int h_jobCount(const OrdersReceiver* self)
        {
            const Ctx& c = ctx();
            return c.listOf == self ? (int)c.shown->size() : o_jobCount(self);
        }

        const Tasker* h_jobData(const OrdersReceiver* self, int slot)
        {
            Ctx& c = ctx();
            if (c.listOf != self)
                return o_jobData(self, slot);
            const Tasker* task = 0;
            if (slot >= 0 && slot < (int)c.shown->size() && (*c.shown)[slot] < o_jobCount(self))
                task = o_jobData(self, (*c.shown)[slot]);
            // The game adds 0x10 to this without a look: a slot that has gone reads as a job without a target.
            return task ? task : reinterpret_cast<const Tasker*>(&c.noJob);
        }

        float h_plan(AITaskSytem* self, Tasker* task, bool a2, bool playerOrder)
        {
            hand target;
            bool ours = false;
            try
            {
                if (self && task && player(self->me))
                {
                    TaskMatch match(task);
                    target = match.subject;
                    ours = true;
                }
            }
            catch (...) { fail("plan"); }
            if (!ours)
                return o_plan(self, task, a2, playerOrder);
            Ctx& c = ctx();
            Restore<const OrdersReceiver*> who(c.planner, self);
            Restore<hand> what(c.plannedFor, target);
            return o_plan(self, task, a2, playerOrder);
        }

        // ---- what is carried ----

        // A take from a building (actions 92 and 247). The game asks where to put the things again and again on
        // the way, so what was taken for one of the hero's machines is remembered.
        void rememberTake(Character* hero, const hand& from)
        {
            Building* source = from.getBuilding();
            const Facts gives(source);
            if (!gives.usable)
                return;
            std::vector<GameData*> there = gives.production ? gives.outputs : gives.inputs;
            for (size_t i = 0; i < gives.held.size(); ++i)
                once(there, gives.held[i]);

            const hand target = workingFor(hero);
            Building* machine = target.getBuilding();
            bool job = false;
            if (machine && machine != source)
            {
                const std::vector<hand> targets = slotTargets(hero);
                for (size_t i = 0; i < targets.size(); ++i)
                    job = job || targets[i].getBuilding() == machine;
            }
            if (!job)
                machine = 0;
            const Facts takes(machine);
            std::vector<Given> given(there.size());
            for (size_t i = 0; i < there.size(); ++i)
            {
                given[i].item = sidOf(there[i]);
                given[i].name = nameOf(there[i]);
                given[i].wanted = takes.usable && takes.accepts(there[i]);
            }
            g_store.took(toId(hero->getHandle()), given, machine ? placeOf(machine) : Place(), label(machine));
        }

        // One line per new step of a hero with marks: who carries what, and for which machine.
        void reportStep(Character* hero, int task, const hand& subject)
        {
            if (task != 92 && task != 93 && task != 247 && task != 113 && task != 114 && task != 242)
                return;
            std::vector<JobEntry> list;
            if (marksOf(hero, list).empty())
                return;
            std::ostringstream step;
            step << task << ' ' << subject.toString();
            if (!stepped(hero->getHandle().toString(), step.str()))
                return;
            Building* at = subject.getBuilding();
            Line("STEP", hero).f("task", task).f("at", at ? label(at) : subject.toString())
                .f("job", label(workingFor(hero).getBuilding())).f("for", g_store.carried(toId(hero->getHandle())))
                .write();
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

            // The job being worked. A new goal names it itself; for a step of a plan see workingFor.
            AITaskSytem* tasks = tasksOf(hero);
            const Place current = placeOf(goal && tasks ? tasks->currentGoal.subject : workingFor(hero));
            Jobs considered;
            bool listed = false; // it is a job of the list, with marks or without
            for (size_t i = 0; i < jobs.size(); ++i)
                if (samePlace(jobs[i].target, current))
                    considered.push_back(jobs[i]);
            for (size_t i = 0; i < list.size(); ++i)
                listed = listed || samePlace(placeOf(list[i].target), current);
            const bool working = !considered.empty();
            if (!working)
                considered = jobs;
            // Busy with a job that has no marks: nothing limits what it takes. Putting away still follows rule 8.
            const bool unmarked = listed && !working;
            // With no target known there is no telling what a take is for, so it is not judged.
            const bool judged = !unmarked && !current.id.none();
            const bool takes = judged && (goal || task == 92 || task == 247 || task == 113 || task == 284);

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
                        if (storeLimit(jobs, ask, item, allowed) && !marked(allowed, place)
                            && !samePlace(g_store.carriedFor(toId(hero->getHandle()), item), place))
                            dir = "store";
                    }
                at = label(b);
            }
            else if (Item* item = subject.getItem())
            {
                if (item->isInInventory || !judged)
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
            // What the task says is copied first: the game deletes a task that only repeats the running action.
            Character* hero = 0;
            int type = 0;
            hand subject;
            try
            {
                Character* c = self && task ? player(self->character) : 0;
                if (c)
                {
                    TaskMatch match(task);
                    if (match.taskData)
                    {
                        type = (int)match.key();
                        subject = match.subject;
                        hero = c;
                    }
                }
            }
            catch (...) { fail("action"); }
            const bool result = o_setAction(self, task);
            try
            {
                if (hero)
                {
                    if (type == 92 || type == 247)
                        rememberTake(hero, subject);
                    if (logging())
                        reportStep(hero, type, subject);
                    leak(hero, false, type, subject);
                }
            }
            catch (...) { fail("action"); }
            return result;
        }
    }

    std::vector<JobEntry> jobList(Character* hero)
    {
        std::vector<JobEntry> list;
        AITaskSytem* tasks = tasksOf(hero);
        if (!tasks)
            return list;
        Restore<const OrdersReceiver*> whole(ctx().listOf, 0); // also inside a search that sees only a part
        const int count = tasks->getPermajobCount();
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
        const bool action = install(report, "setCurrentAction",
                                    static_cast<bool (CharBody::*)(Tasker*)>(&CharBody::_NV_setCurrentAction),
                                    &h_setAction, &o_setAction);
        const bool offer = install(report, "findResourceDestinationFor", &AI::findResourceDestinationFor,
                                   &h_destinationFor, &o_destinationFor);
        const bool plan = install(report, "runGOAP", &AITaskSytem::runGOAP, &h_plan, &o_plan);
        const bool jobCount = install(report, "getPermajobCount", &OrdersReceiver::getPermajobCount, &h_jobCount,
                                      &o_jobCount);
        const bool jobData = install(report, "getPermajobData", &OrdersReceiver::getPermajobData, &h_jobData,
                                     &o_jobData);
        // A rule with a hook missing would give a wrong answer, so it is off as a whole.
        g_takeRules = source && getSource && local && ground;
        g_storeRules = destination && storage && local;
        // Without the target of a plan, or the memory of what was fetched, leaving a machine out would send a hero
        // back and forth.
        g_hideRules = offer && plan && jobCount && jobData && action;
    }
}
