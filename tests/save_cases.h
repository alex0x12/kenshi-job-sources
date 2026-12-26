// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Marks through saving, loading, importing and a new game. Included by hooks_test.cpp.

typedef int (*SaveCall)(SaveManager*, const std::string&, const std::string&);
typedef int (*ImportCall)(SaveManager*, const std::string&, const std::string&, int);
typedef void (*NewCall)(SaveManager*, const std::string&);
typedef void (*ExecuteCall)(SaveManager*);

SaveManager* manager() { return reinterpret_cast<SaveManager*>(16); } // the hooks only pass it on

int saveGame(const std::string& location, const std::string& name)
{
    return hooked<SaveCall>(addressOf(&SaveManager::saveGame))(manager(), location, name);
}
int loadGame(const std::string& location, const std::string& name)
{
    return hooked<SaveCall>(addressOf(&SaveManager::loadGame))(manager(), location, name);
}
int importGame(const std::string& location, const std::string& name)
{
    return hooked<ImportCall>(addressOf(&SaveManager::importGame))(manager(), location, name, 2);
}
void newGame() { hooked<NewCall>(addressOf(&SaveManager::newGame))(manager(), "start"); }
void execute() { hooked<ExecuteCall>(addressOf(&SaveManager::execute))(manager()); }

std::string contents(const std::string& location, const std::string& name)
{
    std::string text;
    return js::readFile(js::savePath(location, name), text) ? text : std::string("<no file>");
}
bool folder(const std::string& path)
{
    return CreateDirectoryW(js::widen(path).c_str(), 0) || GetLastError() == ERROR_ALREADY_EXISTS;
}
size_t records() { return js::g_store.all().size(); }

void saveCases()
{
    std::string report_;
    js::installAi(report_); // the fault cases above left a rule off
    report_.clear();
    js::installSave(report_);
    check(!contains(report_, "FAIL") && js::g_takeRules && js::g_storeRules, "save hooks in place");

    // a folder of this run, with a Cyrillic slot name in UTF-8
    const std::string location = g_dir + "saves-" + objectsTag() + "\\";
    const std::string slot = "\xd0\x97\xd0\xb0\xd0\xbf\xd0\xb8\xd1\x81\xd1\x8c 1";
    check(folder(location) && folder(location + slot), "a save folder");

    Character* sue = character("Sue", true);
    Building* a = box("Box A", 1, record("Box A", "q-first"), record("Ore", "s-ore"), 1);
    Building* b = box("Box B", 2, record("Box B", "q-second"), record("Ore", "s-ore"), 1);
    Building* work = machine("Smelter", 3, record("Smelter", "s-m"), record("Ore", "s-ore"), record("Bar", "s-bar"), 0);

    js::g_store.reset();
    mark(sue, work, js::TAKE, a);
    filesBusy = false;
    fresh();
    check(saveGame(location, slot) == 0 && saveCalls == 1, "the game saves");
    check(contents(location, slot) == "<no file>", "nothing is written while the game is saving");
    filesBusy = true;
    execute();
    check(contents(location, slot) == "<no file>", "nor while its file system is busy");
    mark(sue, work, js::TAKE, b); // after the moment of saving
    filesBusy = false;
    execute();
    const std::string saved = contents(location, slot);
    check(contains(saved, "q-first") && !contains(saved, "q-second"), "the marks as they were when the game saved");
    check(contains(fresh(), "\tSAVE\t"), "SAVE logged");
    check(executeCalls == 2, "the game's own step ran each time");

    // ---- load ----
    js::g_store.reset();
    mark(sue, work, js::STORE, b);
    loadResult = 2; // the game will try again later
    loadGame(location, slot);
    check(records() == 1 && js::g_store.all()[0].take.empty(), "nothing changes while a load is put off");
    loadResult = 1;
    loadGame(location, slot);
    check(records() == 1 && js::g_store.all()[0].take.empty(), "nor when it fails");
    loadResult = 0;
    closes = 0;
    fresh();
    loadGame(location, slot);
    js::Jobs jobs = js::g_store.all();
    check(jobs.size() == 1 && jobs[0].take.size() == 1 && jobs[0].store.empty() && !jobs[0].bound,
          "a load brings the marks of that save, to be bound to heroes");
    check(closes == 1, "selection mode is closed first");
    check(contains(fresh(), "\tLOAD\t"), "LOAD logged");

    newGame();
    check(records() == 0 && newCalls == 1 && closes == 2, "a new game starts without marks");
    check(importGame(location, slot) == 0 && records() == 1 && closes == 3, "import reads the imported save");

    // ---- the file of a slot ----
    js::g_store.reset();
    saveGame(location, slot);
    execute();
    check(contents(location, slot) == "<no file>", "without marks the slot's file is removed");

    const std::string later = "slot 2";
    mark(sue, work, js::TAKE, a);
    saveGame(location, later);
    execute(); // the folder is not there yet, as with an autosave
    check(folder(location + later), "the folder appears");
    execute();
    check(contains(contents(location, later), "q-first"), "and the next step writes the file");

    mark(sue, work, js::TAKE, b);
    saveGame(location, later);
    loadGame(location, later); // before any step of the save manager
    check(records() == 1 && js::g_store.all()[0].take.size() == 2, "a waiting save is written before a load");

    saveResult = 1;
    js::g_store.reset();
    mark(sue, work, js::TAKE, a);
    saveGame(location, slot);
    execute();
    check(contents(location, slot) == "<no file>", "a save the game did not make leaves no file");
    saveResult = 0;

    std::string text = contents(location, later);
    text += "nonsense\tline\n";
    check(js::writeFile(js::savePath(location, later), text), "a damaged file");
    fresh();
    loadGame(location, later);
    check(records() == 1 && contains(fresh(), "broken=1"), "a broken line is skipped and reported");
    loadGame(location, "no such slot");
    check(records() == 0, "a save without the file loads without marks");

    // ---- 17: what is carried belongs to the running game ----
    js::Given rice;
    rice.item = "17-rice";
    rice.wanted = true;
    const js::Id who = js::toId(of(sue));
    const js::Place machineAt = js::placeOf(work);
    js::g_store.took(who, std::vector<js::Given>(1, rice), machineAt, "Smelter");
    check(!js::g_store.carriedFor(who, "17-rice").id.none(), "17: something carried");
    newGame();
    check(js::g_store.carriedFor(who, "17-rice").id.none(), "17: a new game forgets it");
    js::g_store.took(who, std::vector<js::Given>(1, rice), machineAt, "Smelter");
    loadGame(location, later);
    check(js::g_store.carriedFor(who, "17-rice").id.none(), "17: so does a load");
    js::g_store.took(who, std::vector<js::Given>(1, rice), machineAt, "Smelter");
    importGame(location, slot);
    check(js::g_store.carriedFor(who, "17-rice").id.none(), "17: and an import");

    refuse = addressOf(&SaveManager::loadGame);
    report_.clear();
    js::installSave(report_);
    check(!js::g_takeRules && !js::g_storeRules, "without the load hook both rules are off");
    refuse = 0;
    js::g_store.reset();
}
