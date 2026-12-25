// Job Sources. SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdio.h>

static int g_passed, g_failed;

inline void check(bool ok, const char* what)
{
    ok ? ++g_passed : ++g_failed;
    if (!ok)
    {
        printf("FAIL %s\n", what);
        fflush(stdout); // a later crash must not swallow it
    }
}

inline int report(const char* name)
{
    printf("%s: passed %d, failed %d\n", name, g_passed, g_failed);
    return g_failed ? 1 : 0;
}
