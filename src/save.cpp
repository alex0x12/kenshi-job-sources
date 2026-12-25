// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The marks are taken when the game saves and written once its file system has put the save together.
// The order of events follows Squad Autonomy (github.com/Au2942/KenshiPlugins), which keeps settings this way.
#include "save.h"
#include "jobs.h"
#include "saveformat.h"
#include "ui.h"

#include <kenshi/SaveFileSystem.h>
#include <kenshi/SaveManager.h>

namespace js
{
    namespace
    {
        typedef int (*SaveFn)(SaveManager*, const std::string&, const std::string&);
        typedef int (*ImportFn)(SaveManager*, const std::string&, const std::string&, int);
        typedef void (*NewFn)(SaveManager*, const std::string&);
        typedef void (*ExecuteFn)(SaveManager*);

        SaveFn o_save, o_load;
        ImportFn o_import;
        NewFn o_new;
        ExecuteFn o_execute;

        const DWORD GIVE_UP_MS = 60000;

        // A save the game has made whose marks are not on disk yet. Main thread only.
        struct Pending
        {
            bool active;
            std::wstring path;
            std::string text, slot; // no text: the slot's file is to be removed
            size_t records;
            DWORD failing;          // when writing first failed; 0: it has not
            Pending() : active(false), records(0), failing(0) {}
        } g_pending;

        bool writePending()
        {
            if (!g_pending.active)
                return true;
            const bool done = g_pending.text.empty() ? removeFile(g_pending.path)
                                                     : writeFile(g_pending.path, g_pending.text);
            if (!done)
                return false;
            g_pending.active = false;
            Line("SAVE", 0).f("slot", g_pending.slot).f("records", g_pending.records).write();
            return true;
        }

        // The running game is about to be replaced.
        void leave()
        {
            try
            {
                closeSelection();
                writePending(); // it may well be the save that is about to be loaded
            }
            catch (...) { fail("leave"); }
        }

        void clear()
        {
            g_store.reset();
            upkeepReset();
            forgetChanges();
        }

        // The marks of the save just opened.
        void take(const std::string& location, const std::string& name)
        {
            try
            {
                clear();
                std::string text;
                Jobs jobs;
                int broken = 0;
                if (readFile(savePath(location, name), text))
                {
                    broken = parse(text, jobs);
                    g_store.replace(jobs);
                }
                Line("LOAD", 0).f("slot", name).f("records", jobs.size()).f("broken", broken).write();
            }
            catch (...) { fail("load"); }
        }

        int h_save(SaveManager* self, const std::string& location, const std::string& name)
        {
            try
            {
                writePending(); // an earlier one goes first
                const Jobs jobs = g_store.all();
                g_pending.path = savePath(location, name);
                g_pending.text = jobs.empty() ? std::string() : serialize(jobs);
                g_pending.slot = name;
                g_pending.records = jobs.size();
                g_pending.failing = 0;
                g_pending.active = true;
            }
            catch (...) { fail("save"); }
            const int result = o_save(self, location, name);
            if (result != 0)
                g_pending.active = false; // the game did not save
            return result;
        }

        void h_execute(SaveManager* self)
        {
            o_execute(self);
            try
            {
                if (!g_pending.active)
                    return;
                SaveFileSystem* files = SaveFileSystem::getSingleton();
                if (files && files->busy())
                    return;
                // The folder of an autosave is not there at the first try: try again at the next step.
                if (writePending())
                    return;
                if (!g_pending.failing)
                    g_pending.failing = GetTickCount() | 1;
                else if (GetTickCount() - g_pending.failing > GIVE_UP_MS)
                {
                    g_pending.active = false;
                    fail("save write");
                }
            }
            catch (...) { fail("save step"); }
        }

        int h_load(SaveManager* self, const std::string& location, const std::string& name)
        {
            const std::string at = location, slot = name; // the game may change its own strings while loading
            leave();
            const int result = o_load(self, location, name);
            if (result == 0)
                take(at, slot);
            return result;
        }

        int h_import(SaveManager* self, const std::string& location, const std::string& name, int flags)
        {
            const std::string at = location, slot = name;
            leave();
            const int result = o_import(self, location, name, flags);
            if (result == 0)
                take(at, slot);
            return result;
        }

        void h_new(SaveManager* self, const std::string& startId)
        {
            leave();
            o_new(self, startId);
            try
            {
                clear();
                Line("LOAD", 0).f("slot", "new game").f("records", 0).write();
            }
            catch (...) { fail("new game"); }
        }
    }

    void installSave(std::string& report)
    {
        install(report, "saveGame", &SaveManager::saveGame, &h_save, &o_save);
        const bool load = install(report, "loadGame", &SaveManager::loadGame, &h_load, &o_load);
        const bool imported = install(report, "importGame", &SaveManager::importGame, &h_import, &o_import);
        const bool fresh = install(report, "newGame", &SaveManager::newGame, &h_new, &o_new);
        install(report, "saveExecute", &SaveManager::execute, &h_execute, &o_execute);
        // Without these the marks of one game would act in the next one.
        if (!load || !imported || !fresh)
            g_takeRules = g_storeRules = false;
    }
}
