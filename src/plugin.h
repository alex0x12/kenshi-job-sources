// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// What the parts of the plugin share: the marks, the log, per-thread state and hook installation.
#pragma once

#include "game.h"

#include <sstream>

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
        Ctx() : sourceHero(0), destinations(0), only(0), marks(0), banGround(false), ownQuery(false) {}
    };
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
}
