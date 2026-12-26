// Job Sources. SPDX-License-Identifier: GPL-3.0-only
#include "plugin.h"

#include <map>

namespace js
{
    Store g_store;
    volatile LONG g_errors;

    namespace
    {
        const LONGLONG MAX_LOG = 50 * 1024 * 1024;
        const DWORD REPEAT_MS = 60000;

        CRITICAL_SECTION g_lock; // the file and the table of repeats; the game is never called under it
        HANDLE g_file = INVALID_HANDLE_VALUE;
        LONGLONG g_size;
        DWORD g_tls = TLS_OUT_OF_INDEXES;

        struct Last
        {
            std::string value;
            DWORD at;
        };
        std::map<std::string, Last> g_last;
        std::map<std::string, std::string> g_steps; // the last step of each hero

        struct Lock
        {
            Lock() { EnterCriticalSection(&g_lock); }
            ~Lock() { LeaveCriticalSection(&g_lock); }
        };

        unsigned __int64 nowMs()
        {
            FILETIME ft;
            GetSystemTimeAsFileTime(&ft);
            ULARGE_INTEGER t;
            t.LowPart = ft.dwLowDateTime;
            t.HighPart = ft.dwHighDateTime;
            return (t.QuadPart - 116444736000000000ULL) / 10000;
        }

        std::string clean(std::string s)
        {
            for (size_t i = 0; i < s.size(); ++i)
                if (s[i] == '\t' || s[i] == '\r' || s[i] == '\n')
                    s[i] = ' ';
            return s;
        }

        struct InitLock
        {
            InitLock() { InitializeCriticalSection(&g_lock); }
        } g_initLock;
    }

    void logOpen(const std::wstring& dir, bool enabled)
    {
        if (!enabled)
            return;
        g_file = CreateFileW((dir + L"JobSources.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        LARGE_INTEGER size;
        if (g_file != INVALID_HANDLE_VALUE && GetFileSizeEx(g_file, &size))
            g_size = size.QuadPart;
    }

    void logLine(const std::string& line)
    {
        Lock lock;
        if (g_file == INVALID_HANDLE_VALUE || g_size + (LONGLONG)line.size() > MAX_LOG)
            return;
        DWORD written = 0;
        WriteFile(g_file, line.data(), (DWORD)line.size(), &written, NULL);
        g_size += written;
    }

    void fail(const char* where)
    {
        if (InterlockedIncrement(&g_errors) > 20)
            return;
        std::ostringstream s;
        s << nowMs() << "\t0\t" << GetCurrentThreadId() << "\tERR\t-\t-\twhere=" << where << '\n';
        logLine(s.str());
    }

    bool changed(const std::string& key, const std::string& value)
    {
        Lock lock;
        const DWORD now = GetTickCount();
        std::map<std::string, Last>::iterator it = g_last.find(key);
        if (it != g_last.end() && it->second.value == value && now - it->second.at < REPEAT_MS)
            return false;
        Last last = { value, now };
        g_last[key] = last;
        return true;
    }

    void forgetChanges()
    {
        Lock lock;
        g_last.clear();
        g_steps.clear();
    }

    bool logging() { return g_file != INVALID_HANDLE_VALUE; }

    bool stepped(const std::string& hero, const std::string& step)
    {
        Lock lock;
        std::string& last = g_steps[hero];
        if (last == step)
            return false;
        last = step;
        return true;
    }

    Line::Line(const char* event, Character* hero, bool clock)
    {
        s.setf(std::ios::fixed);
        s.precision(3);
        s << nowMs() << '\t' << (clock && ou ? ou->getTimeStamp_inGameHours().time : 0.0) << '\t' << GetCurrentThreadId() << '\t'
          << event << '\t' << (hero ? clean(hero->getName()) : std::string("-")) << '\t'
          << (hero ? hero->getHandle().toString() : std::string("-"));
    }

    Line& Line::f(const char* key, const std::string& value)
    {
        s << '\t' << key << '=' << clean(value);
        return *this;
    }

    void Line::write()
    {
        s << '\n';
        logLine(s.str());
    }

    std::string label(Building* b)
    {
        if (!b)
            return "-";
        const Ogre::Vector3 p = b->getPosition();
        std::ostringstream s;
        s << b->getName() << '@' << (int)p.x << ',' << (int)p.z;
        return s.str();
    }

    bool ctxInit()
    {
        if (g_tls == TLS_OUT_OF_INDEXES)
            g_tls = TlsAlloc();
        return g_tls != TLS_OUT_OF_INDEXES;
    }

    Ctx& ctx()
    {
        Ctx* c = static_cast<Ctx*>(TlsGetValue(g_tls));
        if (!c)
        {
            c = new Ctx; // lives as long as the thread: the game's threads are few and permanent
            TlsSetValue(g_tls, c);
        }
        return *c;
    }

    lektor<GameData*>& scratchItems() { return ctx().items; }

    bool installAt(std::string& report, const char* name, intptr_t address, void* detour, void** original)
    {
        const bool ok = address && KenshiLib::AddHook((void*)address, detour, original) == KenshiLib::SUCCESS;
        report += std::string(report.empty() ? "" : ",") + name + (ok ? "=ok" : "=FAIL");
        if (!ok)
            ErrorLog(std::string("JobSources: hook failed: ") + name);
        return ok;
    }
}
