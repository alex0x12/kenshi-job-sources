// Job Sources. SPDX-License-Identifier: GPL-3.0-only
#include "core.h"

#include <algorithm>
#include <math.h>
#include <sstream>

namespace js
{
    namespace
    {
        const unsigned __int64 ABSENT_MS = 1000;
        const float SAME_SPOT = 1.5f; // game units; buildings do not stand closer than this

        struct Lock
        {
            CRITICAL_SECTION& cs;
            explicit Lock(CRITICAL_SECTION& c) : cs(c) { EnterCriticalSection(&cs); }
            ~Lock() { LeaveCriticalSection(&cs); }
        private:
            Lock& operator=(const Lock&);
        };

        bool contains(const Resources& r, const std::string& item)
        {
            return std::find(r.begin(), r.end(), item) != r.end();
        }

        void add(Resources& r, const std::string& item)
        {
            if (!contains(r, item))
                r.push_back(item);
        }

        std::string text(const Id& id)
        {
            std::ostringstream s;
            s << id.type << '-' << id.container << '-' << id.containerSerial << '-' << id.index << '-' << id.serial;
            return s.str();
        }

        std::string holdKey(const Id& hero, const Place& target, const std::string& item)
        {
            return text(hero) + ' ' + text(target.id) + ' ' + item;
        }

        Jobs::iterator locate(Jobs& jobs, const Id& hero, const Place& target)
        {
            for (Jobs::iterator it = jobs.begin(); it != jobs.end(); ++it)
                if (it->hero == hero && samePlace(it->target, target))
                    return it;
            return jobs.end();
        }

        // Keeps one mark per building.
        void put(std::vector<Mark>& marks, const Mark& mark)
        {
            for (size_t i = 0; i < marks.size(); ++i)
                if (samePlace(marks[i].place, mark.place))
                {
                    if (marks[i].resources.empty() || mark.resources.empty())
                        marks[i].resources.clear();
                    else
                        for (size_t k = 0; k < mark.resources.size(); ++k)
                            add(marks[i].resources, mark.resources[k]);
                    marks[i].place = mark.place;
                    return;
                }
            marks.push_back(mark);
        }

        // A set of items that may be "all of them".
        struct Set
        {
            bool any;
            Resources items;
            Set(bool a, const Resources& r) : any(a), items(r) {}
            bool empty() const { return !any && items.empty(); }
            bool within(const Set& other) const
            {
                if (other.any)
                    return true;
                if (any)
                    return false;
                for (size_t i = 0; i < items.size(); ++i)
                    if (!contains(other.items, items[i]))
                        return false;
                return true;
            }
        };

        Set both(const Set& a, const Set& b)
        {
            if (a.any)
                return b;
            if (b.any)
                return a;
            Resources r;
            for (size_t i = 0; i < a.items.size(); ++i)
                if (contains(b.items, a.items[i]))
                    add(r, a.items[i]);
            return Set(false, r);
        }

        // The items a job moves on one side: what it needs, or what it produces.
        Set moved(const JobInfo& job, Side side)
        {
            return side == TAKE ? Set(job.anyInput, job.inputs) : Set(false, job.outputs);
        }

        Job record(const Id& hero, const std::string& name, const JobInfo& info)
        {
            Job j;
            j.hero = hero;
            j.heroName = name;
            j.bound = true;
            j.target = info.target;
            j.storageTarget = info.storageTarget;
            j.outputs = info.outputs;
            return j;
        }

        struct Fuller
        {
            const std::vector<int>& counts;
            explicit Fuller(const std::vector<int>& c) : counts(c) {}
            bool operator()(size_t a, size_t b) const { return counts[a] > counts[b]; }
        private:
            Fuller& operator=(const Fuller&);
        };
    }

    bool Id::operator<(const Id& o) const
    {
        if (type != o.type) return type < o.type;
        if (container != o.container) return container < o.container;
        if (containerSerial != o.containerSerial) return containerSerial < o.containerSerial;
        if (index != o.index) return index < o.index;
        return serial < o.serial;
    }

    bool samePlace(const Place& a, const Place& b)
    {
        if (a.record.empty() || b.record.empty())
            return a.id == b.id && !a.id.none();
        if (a.record != b.record)
            return false;
        if (a.id == b.id && !a.id.none())
            return true;
        return fabs(a.x - b.x) < SAME_SPOT && fabs(a.y - b.y) < SAME_SPOT && fabs(a.z - b.z) < SAME_SPOT;
    }

    bool gives(const Resources& resources, const std::string& item)
    {
        return resources.empty() || contains(resources, item);
    }

    bool marked(const std::vector<Mark>& marks, const Place& candidate)
    {
        for (size_t i = 0; i < marks.size(); ++i)
            if (samePlace(marks[i].place, candidate))
                return true;
        return false;
    }

    Jobs liveJobs(const Jobs& jobs, const std::vector<Place>& jobTargets)
    {
        Jobs live;
        for (size_t i = 0; i < jobs.size(); ++i)
            for (size_t k = 0; k < jobTargets.size(); ++k)
                if (samePlace(jobs[i].target, jobTargets[k]))
                {
                    live.push_back(jobs[i]);
                    break;
                }
        return live;
    }

    bool takeLimit(const Jobs& live, const Place& target, const std::string& item, std::vector<Mark>& allowed)
    {
        allowed.clear();
        for (size_t i = 0; i < live.size(); ++i)
        {
            const Job& job = live[i];
            if (job.take.empty() || !samePlace(job.target, target))
                continue;
            for (size_t k = 0; k < job.take.size(); ++k)
                if (gives(job.take[k].resources, item))
                    allowed.push_back(job.take[k]);
            return job.storageTarget || !allowed.empty();
        }
        return false;
    }

    bool storeLimit(const Jobs& live, const StoreAsk& ask, const std::string& item, std::vector<Mark>& allowed)
    {
        allowed.clear();
        // Fetching from somewhere that is not the hero's own machine: the place for it is the job's target.
        if (ask.subject && !ask.ownMachine && !ask.destination)
            return false;
        if (ask.subject && ask.ownMachine)
            for (size_t i = 0; i < live.size(); ++i)
            {
                const Job& job = live[i];
                if (job.store.empty() || !samePlace(job.target, *ask.subject))
                    continue;
                if (!gives(job.outputs, item))
                    break;
                allowed = job.store;
                return true;
            }
        // Rule 8: items in hand are alike, so the marks of the hero's other jobs that make this one apply.
        for (size_t i = 0; i < live.size(); ++i)
            if (contains(live[i].outputs, item))
                for (size_t k = 0; k < live[i].store.size(); ++k)
                    put(allowed, live[i].store[k]);
        return !allowed.empty();
    }

    bool leftOut(const Jobs& live, const StoreAsk& ask, const Place& working, const OwnMachine& machine, std::string& why)
    {
        if (samePlace(machine.place, working))
            return false;
        std::vector<Mark> allowed;
        for (size_t i = 0; i < machine.items.size(); ++i)
        {
            const std::string& item = machine.items[i];
            if (!storeLimit(live, ask, item, allowed) || marked(allowed, machine.place))
                continue;
            // What was fetched for this machine goes into it, unless it gets mixed with the same from another one.
            if (contains(machine.forIt, item) && !contains(machine.lying, item))
                continue;
            why = item;
            return true;
        }
        return false;
    }

    std::vector<size_t> order(const std::vector<int>& counts, int held)
    {
        std::vector<size_t> result;
        for (size_t i = 0; i < counts.size(); ++i)
            if (counts[i] > 0)
                result.push_back(i);
        std::stable_sort(result.begin(), result.end(), Fuller(counts));
        if (held >= 0 && !result.empty())
        {
            std::vector<size_t>::iterator it = std::find(result.begin(), result.end(), (size_t)held);
            // "At least half", written so that it cannot overflow or round.
            if (it != result.end() && counts[held] >= counts[result[0]] - counts[held])
                std::rotate(result.begin(), it, it + 1);
        }
        return result;
    }

    bool Absences::gone(const std::string& key, bool present, unsigned __int64 nowMs)
    {
        std::map<std::string, unsigned __int64>::iterator it = since.find(key);
        if (present)
        {
            if (it != since.end())
                since.erase(it);
            return false;
        }
        if (it == since.end())
        {
            since[key] = nowMs;
            return false;
        }
        if (nowMs - it->second < ABSENT_MS)
            return false;
        since.erase(it);
        return true;
    }

    std::string jobKey(const Job& job)
    {
        return text(job.hero) + ' ' + text(job.target.id) + ' ' + job.target.record;
    }

    int findHero(const Id& hero, const std::string& name, bool bound, const std::vector<Member>& squad)
    {
        int byId = -1, byName = -1, namesakes = 0;
        for (size_t i = 0; i < squad.size(); ++i)
        {
            if (squad[i].id == hero)
                byId = (int)i;
            if (squad[i].name == name)
            {
                byName = (int)i;
                ++namesakes;
            }
        }
        if (byId >= 0 && (bound || squad[byId].name == name))
            return byId;
        return namesakes == 1 ? byName : -1;
    }

    Store::Store() { InitializeCriticalSection(&lock); }
    Store::~Store() { DeleteCriticalSection(&lock); }

    void Store::reset()
    {
        Lock l(lock);
        jobs.clear();
        held.clear();
        cargo.clear();
    }

    void Store::replace(const Jobs& all)
    {
        Lock l(lock);
        jobs = all;
        held.clear();
        cargo.clear();
    }

    Jobs Store::all() const
    {
        Lock l(lock);
        return jobs;
    }

    Jobs Store::jobsOf(const Id& hero, const std::string& name)
    {
        Lock l(lock);
        Jobs mine;
        for (size_t i = 0; i < jobs.size(); ++i)
        {
            Job& job = jobs[i];
            if (job.hero != hero || (!job.bound && job.heroName != name))
                continue;
            job.bound = true;
            mine.push_back(job);
        }
        return mine;
    }

    bool Store::find(const Id& hero, const Place& target, Job& out) const
    {
        Lock l(lock);
        for (size_t i = 0; i < jobs.size(); ++i)
            if (jobs[i].hero == hero && samePlace(jobs[i].target, target))
            {
                out = jobs[i];
                return true;
            }
        return false;
    }

    void Store::setMark(const Job& job, Side side, const Mark& mark, bool on)
    {
        Lock l(lock);
        Jobs::iterator it = locate(jobs, job.hero, job.target);
        if (it == jobs.end())
        {
            if (!on)
                return;
            Job fresh = job;
            fresh.take.clear();
            fresh.store.clear();
            jobs.push_back(fresh);
            it = jobs.end() - 1;
        }
        it->heroName = job.heroName;
        it->bound = true;
        it->target = job.target;
        it->storageTarget = job.storageTarget;
        for (size_t i = 0; i < job.outputs.size(); ++i)
            add(it->outputs, job.outputs[i]);

        std::vector<Mark>& marks = it->marks(side);
        for (size_t i = marks.size(); i-- > 0;)
            if (samePlace(marks[i].place, mark.place))
                marks.erase(marks.begin() + i);
        if (on)
            marks.push_back(mark);
        if (it->take.empty() && it->store.empty())
            jobs.erase(it);
    }

    void Store::clearMarks(const Id& hero, const Place& target, Side side)
    {
        Lock l(lock);
        Jobs::iterator it = locate(jobs, hero, target);
        if (it == jobs.end())
            return;
        it->marks(side).clear();
        if (it->take.empty() && it->store.empty())
            jobs.erase(it);
    }

    void Store::applyToAll(const Id& hero, Side side, const JobInfo& current, const std::vector<JobInfo>& others)
    {
        Lock l(lock);
        std::vector<Mark> source;
        std::string name;
        for (size_t i = 0; i < jobs.size(); ++i)
        {
            if (jobs[i].hero != hero)
                continue;
            name = jobs[i].heroName;
            if (samePlace(jobs[i].target, current.target))
                source = jobs[i].marks(side);
        }
        if (name.empty())
            return; // the hero has no marks at all: there is nothing to copy and nothing to replace

        const Set mine = moved(current, side);
        for (size_t k = 0; k < others.size(); ++k)
        {
            const JobInfo& other = others[k];
            if (samePlace(other.target, current.target))
                continue;
            const Set theirs = moved(other, side), shared = both(mine, theirs);
            if (shared.empty())
                continue;
            // Rule 2 would cut a storage off from everything else it accepts.
            if (side == TAKE && other.storageTarget && !theirs.within(shared))
                continue;

            Jobs::iterator it = locate(jobs, hero, other.target);
            const bool fresh = it == jobs.end();
            Job job = fresh ? record(hero, name, other) : *it;
            std::vector<Mark>& marks = job.marks(side);
            for (size_t i = marks.size(); i-- > 0;)
            {
                Resources& r = marks[i].resources;
                // An empty list means any resource: narrow it to what this job needs before taking the shared
                // ones out. A job that needs anything leaves nothing to subtract from.
                bool drop = shared.any || (r.empty() && theirs.any);
                if (!drop)
                {
                    if (r.empty())
                        r = theirs.items;
                    for (size_t n = r.size(); n-- > 0;)
                        if (contains(shared.items, r[n]))
                            r.erase(r.begin() + n);
                    drop = r.empty();
                }
                if (drop)
                    marks.erase(marks.begin() + i);
            }
            for (size_t i = 0; i < source.size(); ++i)
            {
                const Set part = both(Set(source[i].resources.empty(), source[i].resources), shared);
                if (part.empty())
                    continue;
                // The game never carries between buildings of one type: that mark would only stall the job.
                if (!other.target.record.empty() && source[i].place.record == other.target.record)
                    continue;
                Mark copy = source[i];
                copy.resources = part.any ? Resources() : part.items;
                put(marks, copy);
            }
            for (size_t i = 0; i < other.outputs.size(); ++i)
                add(job.outputs, other.outputs[i]);

            if (job.take.empty() && job.store.empty())
            {
                if (!fresh)
                    jobs.erase(it);
            }
            else if (fresh)
                jobs.push_back(job);
            else
                *it = job;
        }
    }

    void Store::forget(const Id& hero, const Place& target)
    {
        Lock l(lock);
        Jobs::iterator it = locate(jobs, hero, target);
        if (it != jobs.end())
            jobs.erase(it);
    }

    void Store::learnOutputs(const Id& hero, const Place& target, const Resources& outputs)
    {
        Lock l(lock);
        Jobs::iterator it = locate(jobs, hero, target);
        if (it != jobs.end())
            for (size_t i = 0; i < outputs.size(); ++i)
                add(it->outputs, outputs[i]);
    }

    void Store::rebind(const Id& oldHero, const std::string& oldName, const Id& hero, const std::string& name)
    {
        Lock l(lock);
        for (size_t i = 0; i < jobs.size(); ++i)
            if (jobs[i].hero == oldHero && jobs[i].heroName == oldName)
            {
                jobs[i].hero = hero;
                jobs[i].heroName = name;
                jobs[i].bound = true;
            }
    }

    void Store::took(const Id& hero, const std::vector<Given>& given, const Place& target, const std::string& label)
    {
        Lock l(lock);
        for (size_t i = 0; i < given.size(); ++i)
        {
            const std::pair<Id, std::string> key(hero, given[i].item);
            if (!given[i].wanted)
            {
                cargo.erase(key);
                continue;
            }
            Cargo& c = cargo[key];
            c.target = target;
            c.note = given[i].name + '>' + label;
        }
    }

    Place Store::carriedFor(const Id& hero, const std::string& item) const
    {
        Lock l(lock);
        std::map<std::pair<Id, std::string>, Cargo>::const_iterator it = cargo.find(std::make_pair(hero, item));
        return it == cargo.end() ? Place() : it->second.target;
    }

    std::string Store::carried(const Id& hero) const
    {
        Lock l(lock);
        std::string text;
        std::map<std::pair<Id, std::string>, Cargo>::const_iterator it =
            cargo.lower_bound(std::make_pair(hero, std::string()));
        for (; it != cargo.end() && it->first.first == hero; ++it)
            text += (text.empty() ? "" : "; ") + it->second.note;
        return text.empty() ? "-" : text;
    }

    Id Store::heldSource(const Id& hero, const Place& target, const std::string& item) const
    {
        Lock l(lock);
        std::map<std::string, Id>::const_iterator it = held.find(holdKey(hero, target, item));
        return it == held.end() ? Id() : it->second;
    }

    void Store::hold(const Id& hero, const Place& target, const std::string& item, const Id& source)
    {
        Lock l(lock);
        held[holdKey(hero, target, item)] = source;
    }
}
