// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The game side of the main thread, without widgets: what a job offers, which buildings can be marked for it,
// and the upkeep of the marks. Buildings and heroes are passed for the current frame only.
#pragma once

#include "plugin.h"

namespace js
{
    // One job row of a hero.
    struct JobView
    {
        int type; // 87, 124, 152
        hand target;
        bool canTake, canStore;
        std::vector<GameData*> inputs, outputs; // what the job takes and what it produces
        bool anyInput;                          // hauling to a storage that accepts everything
        itemType onlyType;                      // ...of this type of item; BUILDING (0): any
        JobView() : type(0), canTake(false), canStore(false), anyInput(false), onlyType((itemType)0) {}
        bool offers(Side side) const { return side == TAKE ? canTake : canStore; }
    };

    // False: the row gets no button (another job type, the target is not loaded or uses no items).
    bool viewJob(int type, const hand& target, JobView& out);

    // Loaded buildings of the job's base that fit the side, and the marked ones.
    void candidates(Character* hero, const JobView& job, Side side, std::vector<Building*>& out);

    bool isMarked(Character* hero, const hand& target, Side side, Building* b);
    bool hasMarks(Character* hero, const hand& target);
    void toggle(Character* hero, const JobView& job, Side side, Building* b);
    void clearSide(Character* hero, const JobView& job, Side side);
    // Copies the marks of this job to the hero's other jobs with the same resources; how many jobs changed.
    int applyAll(Character* hero, const JobView& job, Side side);

    // Tooltip: the building, then the resources of this job with their amounts, "(full)" where storing has no room.
    std::string describe(const JobView& job, Side side, Building* b);

    // The object a method is called on, read from its callers in `code`; 0 when there is none or they disagree.
    const void* instanceFor(const unsigned char* code, size_t size, const void* method);
    // True when the function at `at` begins with `head` (more than 5 bytes), allowing for a hook set before ours.
    bool startsAs(const unsigned char* at, const unsigned char* head, size_t size);

    // Main thread, about once a second: binds heroes read from a save, forgets removed jobs.
    void upkeep(unsigned __int64 nowMs);
    void upkeepReset(); // new game, load
}
