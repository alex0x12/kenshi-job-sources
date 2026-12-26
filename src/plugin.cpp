// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Entry point. The only setting: Log=0 or 1 in JobSources.ini next to the DLL.
#include "plugin.h"
#include "save.h"
#include "ui.h"

#include <fstream>

namespace
{
    char g_anchor; // any address inside this DLL

    std::wstring moduleDir()
    {
        HMODULE module = NULL;
        wchar_t path[MAX_PATH] = L"";
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&g_anchor), &module);
        GetModuleFileNameW(module, path, MAX_PATH);
        std::wstring dir = path;
        dir.erase(dir.find_last_of(L"\\/") + 1);
        return dir;
    }

    bool logWanted(const std::wstring& dir)
    {
        std::ifstream file((dir + L"JobSources.ini").c_str());
        std::string line;
        while (std::getline(file, line))
            if (line.find("Log=0") != std::string::npos && line.find_first_of(";#") != 0)
                return false;
        return true;
    }
}

__declspec(dllexport) void startPlugin()
{
    const std::wstring dir = moduleDir();
    if (!js::ctxInit())
    {
        ErrorLog("JobSources: no thread storage, nothing installed");
        return;
    }
    js::logOpen(dir, logWanted(dir));

    std::string hooks;
    js::installAi(hooks);
    js::installSave(hooks); // after the rules: it turns them off when it cannot work
    js::installUi(hooks);

    try
    {
        KenshiLib::BinaryVersion version = KenshiLib::GetKenshiVersion();
        js::Line("HOOKS", 0, false).f("game", version.GetVersion() + ' ' + version.GetPlatformStr()).f("hooks", hooks)
            .f("take", js::g_takeRules).f("store", js::g_storeRules)
            .f("machines", js::g_storeRules && js::g_hideRules).write();
    }
    catch (...) { js::fail("start"); }
    DebugLog("JobSources: " + hooks);
}
