// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// What the parts of the plugin share: the marks, the log, per-thread state and hook installation.
#pragma once

#include "game.h"

#include <sstream>
#include <string.h>

namespace js
{
    extern Store g_store;
    extern volatile LONG g_errors;
    // After a hundred caught faults the mod stops interfering.
    inline bool healthy() { return g_errors < 100; }

    // ---- log: time_ms, game_hours, thread, event, hero, hero_hand, key=value... ----

    void logOpen(const std::wstring& dir, bool enabled);
    void fail(const char* where); // ERR, the first twenty
    // False while the same value was reported for this key less than a minute ago.
    bool changed(const std::string& key, const std::string& value);
    void forgetChanges();
    bool logging(); // false: lines that are only for the log are not put together
    bool stepped(const std::string& hero, const std::string& step); // false: the same step as this hero's last
    void logLine(const std::string& line);

    class Line
    {
        std::ostringstream s;
    public:
        // `clock` false: without the game time, which cannot be asked for before the game runs.
        Line(const char* event, Character* hero, bool clock = true);
        template <class T> Line& f(const char* key, const T& value)
        {
            s << '\t' << key << '=' << value;
            return *this;
        }
        Line& f(const char* key, const std::string& value); // tabs and line ends removed
        void write();
    };

    std::string label(Building* b); // name@x,z

    // ---- per thread ----

    struct Ctx
    {
        lektor<GameData*> items;     // buffers for the game's lists, see scratchItems
        lektor<Building*> machines;
        Character* sourceHero;       // inside findResourceSourceForMe
        hand sourceTarget;
        int destinations;            // depth of findResourceDestinationForMe
        hand destinationOf;
        const std::vector<Building*>* only; // getAllLocalMachines is narrowed to these
        const std::vector<Mark>* marks;     // or to the marked ones
        std::vector<Building*> kept;        // what passed `marks`
        bool banGround;              // a limited item is being searched for
        bool ownQuery;               // our own getAllLocalMachines
        const OrdersReceiver* planner; // inside runGOAP of a player's hero: whose plan is built...
        hand plannedFor;               // ...for the job on this
        const OrdersReceiver* listOf;  // inside findResourceDestinationFor: this job list is answered...
        const std::vector<int>* shown; // ...as if it held these slots only
        struct NoJob                   // what a slot reads as when it has gone under the search: no target
        {
            char head[0x10];
            hand subject;
        } noJob;
        Ctx() : sourceHero(0), destinations(0), only(0), marks(0), banGround(false), ownQuery(false), planner(0),
                listOf(0), shown(0)
        {
            memset(noJob.head, 0, sizeof noJob.head);
        }
    };
    static_assert(offsetof(Ctx::NoJob, subject) == 0x10, "the target of a job");
    bool ctxInit();
    Ctx& ctx();

    // ---- hooks ----

    bool installAt(std::string& report, const char* name, intptr_t address, void* detour, void** original);
    template <class F, class O>
    bool install(std::string& report, const char* name, F function, O detour, O* original)
    {
        return installAt(report, name, KenshiLib::GetRealAddress(function), (void*)detour, (void**)original);
    }

    void installAi(std::string& report);
    extern bool g_takeRules, g_storeRules; // off unless every hook the rule needs is in place
    extern bool g_hideRules;               // "store in" for the machines of the job list, on top of g_storeRules
}
