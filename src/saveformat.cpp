// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// JobSources.txt, one record per line, tab-separated:
//   JobSources 1
//   job    hero  name  target  record  x  y  z  storage  outputs
//   take   building  record  x  y  z  resources        (belongs to the job above)
//   store  building  record  x  y  z  resources
// A handle is its five numbers joined by '-'; a list of items is joined by '|'.
#include "saveformat.h"

#include <float.h>
#include <sstream>
#include <stdlib.h>

namespace js
{
    namespace
    {
        const char* const VERSION = "JobSources 1";
        const wchar_t* const FILE_NAME = L"JobSources.txt";

        std::string escape(const std::string& s)
        {
            std::string r;
            for (size_t i = 0; i < s.size(); ++i)
                switch (s[i])
                {
                case '\\': r += "\\\\"; break;
                case '\t': r += "\\t"; break;
                case '\n': r += "\\n"; break;
                case '\r': r += "\\r"; break;
                case '|': r += "\\p"; break;
                default: r += s[i];
                }
            return r;
        }

        std::string unescape(const std::string& s)
        {
            std::string r;
            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] != '\\' || i + 1 == s.size())
                {
                    r += s[i];
                    continue;
                }
                char c = s[++i];
                r += c == 't' ? '\t' : c == 'n' ? '\n' : c == 'r' ? '\r' : c == 'p' ? '|' : c;
            }
            return r;
        }

        std::vector<std::string> split(const std::string& s, char by)
        {
            std::vector<std::string> parts;
            size_t from = 0;
            for (;;)
            {
                size_t at = s.find(by, from);
                parts.push_back(s.substr(from, at == std::string::npos ? std::string::npos : at - from));
                if (at == std::string::npos)
                    return parts;
                from = at + 1;
            }
        }

        std::string id(const Id& i)
        {
            std::ostringstream s;
            s << i.type << '-' << i.container << '-' << i.containerSerial << '-' << i.index << '-' << i.serial;
            return s.str();
        }

        bool number(const std::string& s, unsigned int& out)
        {
            if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos)
                return false;
            out = (unsigned int)_strtoui64(s.c_str(), 0, 10);
            return true;
        }

        bool readId(const std::string& s, Id& out)
        {
            std::vector<std::string> p = split(s, '-');
            return p.size() == 5 && number(p[0], out.type) && number(p[1], out.container)
                && number(p[2], out.containerSerial) && number(p[3], out.index) && number(p[4], out.serial);
        }

        bool coordinate(const std::string& s, float& out)
        {
            char* end = 0;
            double v = strtod(s.c_str(), &end);
            if (s.empty() || *end || !_finite(v))
                return false;
            out = (float)v;
            return true;
        }

        std::string list(const Resources& r)
        {
            std::string s;
            for (size_t i = 0; i < r.size(); ++i)
                s += (i ? "|" : "") + escape(r[i]);
            return s;
        }

        Resources readList(const std::string& s)
        {
            Resources r;
            if (s.empty())
                return r;
            std::vector<std::string> parts = split(s, '|');
            for (size_t i = 0; i < parts.size(); ++i)
                r.push_back(unescape(parts[i]));
            return r;
        }

        void writePlace(std::ostringstream& s, const Place& p)
        {
            s << '\t' << id(p.id) << '\t' << escape(p.record) << '\t' << p.x << '\t' << p.y << '\t' << p.z;
        }

        // Fields 0..4 of `f`, starting at `at`.
        bool readPlace(const std::vector<std::string>& f, size_t at, Place& p)
        {
            if (!readId(f[at], p.id))
                return false;
            p.record = unescape(f[at + 1]);
            return coordinate(f[at + 2], p.x) && coordinate(f[at + 3], p.y) && coordinate(f[at + 4], p.z);
        }
    }

    std::string serialize(const Jobs& jobs)
    {
        std::ostringstream s;
        s.precision(9); // a float survives the round trip
        s << VERSION << '\n';
        for (size_t i = 0; i < jobs.size(); ++i)
        {
            const Job& j = jobs[i];
            s << "job\t" << id(j.hero) << '\t' << escape(j.heroName);
            writePlace(s, j.target);
            s << '\t' << (j.storageTarget ? 1 : 0) << '\t' << list(j.outputs) << '\n';
            for (int side = 0; side < 2; ++side)
            {
                const std::vector<Mark>& marks = j.marks(side ? STORE : TAKE);
                for (size_t k = 0; k < marks.size(); ++k)
                {
                    s << (side ? "store" : "take");
                    writePlace(s, marks[k].place);
                    s << '\t' << list(marks[k].resources) << '\n';
                }
            }
        }
        return s.str();
    }

    int parse(const std::string& text, Jobs& jobs)
    {
        std::vector<std::string> lines = split(text, '\n');
        int skipped = 0;
        bool versionRead = false, open = false;
        for (size_t n = 0; n < lines.size(); ++n)
        {
            std::string line = lines[n];
            if (!line.empty() && line[line.size() - 1] == '\r')
                line.erase(line.size() - 1);
            if (line.empty())
                continue;
            if (!versionRead)
            {
                if (line.compare(0, 3, "\xEF\xBB\xBF") == 0)
                    line.erase(0, 3);
                if (line != VERSION)
                    return 1; // not ours, or a later version: none of it is read
                versionRead = true;
                continue;
            }
            std::vector<std::string> f = split(line, '\t');
            if (f[0] == "job")
            {
                Job j;
                open = f.size() == 10 && readId(f[1], j.hero) && readPlace(f, 3, j.target)
                    && (f[8] == "0" || f[8] == "1");
                if (!open)
                {
                    ++skipped;
                    continue;
                }
                j.heroName = unescape(f[2]);
                j.storageTarget = f[8] == "1";
                j.outputs = readList(f[9]);
                jobs.push_back(j);
                continue;
            }
            Mark m;
            if (!open || (f[0] != "take" && f[0] != "store") || f.size() != 7 || !readPlace(f, 1, m.place))
            {
                ++skipped;
                continue;
            }
            m.resources = readList(f[6]);
            jobs.back().marks(f[0] == "take" ? TAKE : STORE).push_back(m);
        }
        return skipped;
    }

    std::wstring widen(const std::string& utf8)
    {
        if (utf8.empty())
            return std::wstring();
        int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), 0, 0);
        std::wstring w(n, L'\0');
        if (n)
            MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), &w[0], n);
        return w;
    }

    std::wstring savePath(const std::string& location, const std::string& name)
    {
        std::wstring path = widen(location);
        if (!path.empty() && path[path.size() - 1] != L'\\' && path[path.size() - 1] != L'/')
            path += L'\\';
        path += widen(name);
        if (!path.empty() && path[path.size() - 1] != L'\\' && path[path.size() - 1] != L'/')
            path += L'\\';
        return path + FILE_NAME;
    }

    bool writeFile(const std::wstring& path, const std::string& text)
    {
        const std::wstring temp = path + L".tmp";
        HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        DWORD written = 0;
        bool ok = WriteFile(file, text.data(), (DWORD)text.size(), &written, 0) && written == text.size();
        ok = CloseHandle(file) && ok;
        ok = ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (!ok)
            DeleteFileW(temp.c_str());
        return ok;
    }

    bool readFile(const std::wstring& path, std::string& text)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        LARGE_INTEGER size;
        bool ok = GetFileSizeEx(file, &size) && size.QuadPart < 16 * 1024 * 1024;
        if (ok)
        {
            text.assign((size_t)size.QuadPart, '\0');
            DWORD read = 0;
            ok = text.empty() || (ReadFile(file, &text[0], (DWORD)text.size(), &read, 0) && read == text.size());
        }
        CloseHandle(file);
        return ok;
    }

    bool removeFile(const std::wstring& path)
    {
        if (DeleteFileW(path.c_str()))
            return true;
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
}
