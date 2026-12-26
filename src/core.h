// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Marks and the rules that choose among them. Nothing here calls the game, so every rule runs on the test stand.
#pragma once

#include <windows.h>
#include <map>
#include <string>
#include <vector>

namespace js
{
    // Identity of a game object: the fields of the game's `hand`.
    struct Id
    {
        unsigned int type, container, containerSerial, index, serial;
        Id() : type(0), container(0), containerSerial(0), index(0), serial(0) {}
        Id(unsigned int t, unsigned int c, unsigned int cs, unsigned int i, unsigned int s)
            : type(t), container(c), containerSerial(cs), index(i), serial(s) {}
        bool none() const { return index == 0 && serial == 0; }
        bool operator==(const Id& o) const
        {
            return type == o.type && container == o.container && containerSerial == o.containerSerial
                && index == o.index && serial == o.serial;
        }
        bool operator!=(const Id& o) const { return !(*this == o); }
        bool operator<(const Id& o) const;
    };

    // A building: handle, id of its game record, position.
    struct Place
    {
        Id id;
        std::string record;
        float x, y, z;
        Place() : x(0), y(0), z(0) {}
    };

    // By handle; a handle that points elsewhere (after an import) falls back to record id and position.
    bool samePlace(const Place& a, const Place& b);

    typedef std::vector<std::string> Resources; // record ids of items; empty means any item

    bool gives(const Resources& resources, const std::string& item);

    struct Mark
    {
        Place place;
        Resources resources; // what the building gives or accepts, remembered when it was marked
    };

    enum Side { TAKE, STORE };

    // The setting of one job: the pair "hero and target".
    struct Job
    {
        Id hero;
        std::string heroName;
        bool bound; // the handle is known to lead to this hero in the running session; not saved
        Place target;
        bool storageTarget; // the target is a storage, not a machine
        Resources outputs;  // what the target produces; empty when not known
        std::vector<Mark> take, store;

        Job() : bound(false), storageTarget(false) {}
        std::vector<Mark>& marks(Side side) { return side == TAKE ? take : store; }
        const std::vector<Mark>& marks(Side side) const { return side == TAKE ? take : store; }
    };
    typedef std::vector<Job> Jobs;

    bool marked(const std::vector<Mark>& marks, const Place& candidate);

    // Only the jobs whose target is in the hero's job list right now.
    Jobs liveJobs(const Jobs& jobs, const std::vector<Place>& jobTargets);

    // "Take from". True when the search is limited to `allowed`, which may be empty: then there is no source.
    bool takeLimit(const Jobs& live, const Place& target, const std::string& item, std::vector<Mark>& allowed);

    // One search for a place to put items.
    struct StoreAsk
    {
        const Place* subject; // the building the search leaves out, where the items come from; 0 when none
        bool ownMachine;      // the hero has a job on `subject` and it is a machine: its output is being carried away
        bool destination;     // the game is choosing the place itself, not only asking whether one exists
        StoreAsk() : subject(0), ownMachine(false), destination(false) {}
    };

    // "Store in". True when the search is limited to `allowed`.
    bool storeLimit(const Jobs& live, const StoreAsk& ask, const std::string& item, std::vector<Mark>& allowed);

    // One of the hero's machines, as a search for a place is about to offer it.
    struct OwnMachine
    {
        Place place;
        Resources items; // what the search is about and the machine takes in
        Resources forIt; // of those, what the hero carries for this machine
        Resources lying; // of those, what lies in another machine of the hero's that the search is emptying
    };

    // "Store in" for the machines of the job list, which the game offers before any storage: true when this one
    // is left out of the search, `why` being the item that does it. `working`: what the hero is working for.
    bool leftOut(const Jobs& live, const StoreAsk& ask, const Place& working, const OwnMachine& machine, std::string& why);

    // One item a building gives at the moment the hero takes from it.
    struct Given
    {
        std::string item, name; // record id; the name is for the log
        bool wanted;            // the machine being worked takes it in, and is not the building taken from
        Given() : wanted(false) {}
    };

    // Indices of the sources to try, fullest first; `held` stays first while it has at least half of the fullest.
    std::vector<size_t> order(const std::vector<int>& counts, int held);

    // Rule 10: a job is forgotten when two checks at least a second apart both miss it.
    class Absences
    {
        std::map<std::string, unsigned __int64> since;
    public:
        bool gone(const std::string& key, bool present, unsigned __int64 nowMs);
        void clear() { since.clear(); }
    };

    std::string jobKey(const Job& job);

    // The squad member a stored hero is: by handle, else the single one with that name. -1: the marks wait.
    struct Member
    {
        Id id;
        std::string name;
    };
    int findHero(const Id& hero, const std::string& name, bool bound, const std::vector<Member>& squad);

    // A job of the hero as the interface sees it, for "Apply to all".
    struct JobInfo
    {
        Place target;
        bool storageTarget;
        Resources inputs;  // empty with anyInput: a storage that accepts everything
        bool anyInput;
        Resources outputs;
        JobInfo() : storageTarget(false), anyInput(false) {}
    };

    // All marks. The AI thread and the main thread both use it: every method locks and hands out copies.
    class Store
    {
        mutable CRITICAL_SECTION lock;
        Jobs jobs;
        std::map<std::string, Id> held; // hero, target and item: the source chosen last
        struct Cargo
        {
            Place target;
            std::string note; // item and machine, for the log
        };
        std::map<std::pair<Id, std::string>, Cargo> cargo; // hero and item: what is carried for a machine; not saved
        Store(const Store&);
        Store& operator=(const Store&);
    public:
        Store();
        ~Store();

        void reset();                   // new game, load
        void replace(const Jobs& all);  // what was read from a save
        Jobs all() const;
        // For the AI thread: the jobs of this hero. An unbound record with this handle and name becomes bound.
        Jobs jobsOf(const Id& hero, const std::string& name);
        bool find(const Id& hero, const Place& target, Job& out) const;

        // `job` supplies identity and facts about the target; its mark lists are ignored.
        void setMark(const Job& job, Side side, const Mark& mark, bool on);
        void clearMarks(const Id& hero, const Place& target, Side side);
        void applyToAll(const Id& hero, Side side, const JobInfo& current, const std::vector<JobInfo>& others);
        void forget(const Id& hero, const Place& target);
        void learnOutputs(const Id& hero, const Place& target, const Resources& outputs);
        void rebind(const Id& oldHero, const std::string& oldName, const Id& hero, const std::string& name);

        // A take by the hero. `target` (`label` in the log) is the machine being worked: the wanted items are
        // carried for it from now on, and the others of this take for none.
        void took(const Id& hero, const std::vector<Given>& given, const Place& target, const std::string& label);
        Place carriedFor(const Id& hero, const std::string& item) const; // an empty place: for no machine
        std::string carried(const Id& hero) const;                       // "item>machine; ..." or "-"

        Id heldSource(const Id& hero, const Place& target, const std::string& item) const;
        void hold(const Id& hero, const Place& target, const std::string& item, const Id& source);
    };
}
