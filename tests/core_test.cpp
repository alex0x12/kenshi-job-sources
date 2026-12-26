// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The rules of the design (numbered 1-12) and the save file, without the game.
#include "check.h"
#include "../src/core.h"
#include "../src/layout.h"
#include "../src/saveformat.h"

#include <string.h>

using namespace js;

namespace
{
    const std::string WATER = "1-base", RICE = "2-base", VEG = "3-base", IRON = "4-base";

    Id id(unsigned n) { return Id(3, 100, 1, n, 7); }

    Place place(unsigned n, const char* record = "tank")
    {
        Place p;
        p.id = id(n);
        p.record = record;
        p.x = (float)n * 10;
        p.y = 1;
        p.z = -5;
        return p;
    }

    Resources res() { return Resources(); }
    Resources res(const std::string& a) { return Resources(1, a); }
    Resources res(const std::string& a, const std::string& b)
    {
        Resources r = res(a);
        r.push_back(b);
        return r;
    }

    Mark mark(unsigned n, const Resources& r)
    {
        Mark m;
        m.place = place(n);
        m.resources = r;
        return m;
    }

    Job job(unsigned hero, const char* name, unsigned target, bool storage = false, const Resources& outputs = Resources())
    {
        Job j;
        j.hero = id(hero);
        j.heroName = name;
        j.bound = true;
        j.target = place(target);
        j.storageTarget = storage;
        j.outputs = outputs;
        return j;
    }

    const Id ANN = id(1), BOB = id(2);

    bool has(const std::vector<Mark>& marks, unsigned n)
    {
        for (size_t i = 0; i < marks.size(); ++i)
            if (marks[i].place.id == id(n))
                return true;
        return false;
    }

    bool take(Store& s, const Id& hero, const char* name, unsigned target, const std::string& item, std::vector<Mark>& out)
    {
        out.clear();
        return takeLimit(s.jobsOf(hero, name), place(target), item, out);
    }

    // subject 0: the search leaves nothing out.
    bool put(const Jobs& jobs, unsigned subject, bool own, bool destination, const std::string& item, std::vector<Mark>& out)
    {
        out.clear();
        Place p = place(subject);
        StoreAsk ask;
        ask.subject = subject ? &p : 0;
        ask.ownMachine = own;
        ask.destination = destination;
        return storeLimit(jobs, ask, item, out);
    }

    void rules()
    {
        std::vector<Mark> m;

        { // 9: nothing marked, nothing limited
            Store s;
            check(!take(s, ANN, "Ann", 50, WATER, m), "9: no marks, take not limited");
            check(!put(s.jobsOf(ANN, "Ann"), 50, true, true, RICE, m), "9: no marks, store not limited");
            check(s.all().empty(), "9: empty store has no records");
        }
        { // 1: the setting belongs to hero and target
            Store s;
            s.setMark(job(1, "Ann", 50), TAKE, mark(10, res(WATER)), true);
            s.setMark(job(2, "Bob", 50), TAKE, mark(11, res(WATER)), true);
            check(take(s, ANN, "Ann", 50, WATER, m) && m.size() == 1 && has(m, 10), "1: Ann gets her own box");
            check(take(s, BOB, "Bob", 50, WATER, m) && m.size() == 1 && has(m, 11), "1: Bob gets his own box");
            check(!take(s, ANN, "Ann", 51, WATER, m), "1: another target of the same hero is not limited");
        }
        { // 2: a machine target limits only what the marked buildings give
            Store s;
            s.setMark(job(1, "Ann", 50), TAKE, mark(10, res(WATER)), true);
            check(take(s, ANN, "Ann", 50, WATER, m) && m.size() == 1, "2: kitchen, water is limited");
            check(!take(s, ANN, "Ann", 50, VEG, m), "2: kitchen, vegetables are as in the game");
            s.setMark(job(1, "Ann", 50), TAKE, mark(11, res()), true);
            check(take(s, ANN, "Ann", 50, VEG, m) && m.size() == 1 && has(m, 11), "2: a box that takes anything gives anything");
            check(take(s, ANN, "Ann", 50, WATER, m) && m.size() == 2, "2: both marked sources give water");
        }
        { // 2: a storage target takes only from the marked ones
            Store s;
            s.setMark(job(1, "Ann", 60, true), TAKE, mark(10, res(WATER)), true);
            check(take(s, ANN, "Ann", 60, WATER, m) && m.size() == 1, "2: storage target, marked item");
            check(take(s, ANN, "Ann", 60, VEG, m) && m.empty(), "2: storage target, anything else has no source");
        }
        { // toggling
            Store s;
            s.setMark(job(1, "Ann", 50), TAKE, mark(10, res(WATER)), true);
            s.setMark(job(1, "Ann", 50), TAKE, mark(10, res(WATER)), true);
            Job j;
            check(s.find(ANN, place(50), j) && j.take.size() == 1, "a building is marked once");
            s.setMark(job(1, "Ann", 50), TAKE, mark(10, res(WATER)), false);
            check(!s.find(ANN, place(50), j) && s.all().empty(), "a job without marks has no record");
            s.setMark(job(1, "Ann", 50), TAKE, mark(10, res(WATER)), true);
            s.setMark(job(1, "Ann", 50), STORE, mark(11, res(RICE)), true);
            s.clearMarks(ANN, place(50), TAKE);
            check(s.find(ANN, place(50), j) && j.take.empty() && j.store.size() == 1, "Clear removes one side only");
        }
    }

    void storing()
    {
        std::vector<Mark> m;
        Store s;
        Job farm = job(1, "Ann", 50, false, res(RICE));   // machine with marks
        Job other = job(1, "Ann", 70, false, res(RICE));  // same product, other marks
        Job mine = job(1, "Ann", 80, false, res(IRON));   // other product
        s.setMark(farm, STORE, mark(10, res()), true);
        s.setMark(mine, STORE, mark(12, res()), true);
        Jobs live = s.jobsOf(ANN, "Ann");

        check(put(live, 50, true, true, RICE, m) && m.size() == 1 && has(m, 10), "6: output of the farm goes to its own marks");
        check(put(live, 50, true, false, RICE, m) && has(m, 10) && m.size() == 1,
              "7: asking whether the output can be carried also sees only the marks");
        check(put(live, 90, true, true, RICE, m) && m.size() == 1 && has(m, 10),
              "8: an unmarked farm of the same product uses the marked job's places");
        check(put(live, 90, true, false, RICE, m) && has(m, 10), "8: and so does the check before carrying");
        check(put(live, 0, false, true, RICE, m) && m.size() == 1 && has(m, 10), "8: ditching rice goes to the rice marks");
        check(put(live, 0, false, true, IRON, m) && m.size() == 1 && has(m, 12), "8: ditching iron goes to the iron marks");
        check(put(live, 0, false, false, RICE, m), "8: ditch check without a subject is limited too");
        check(!put(live, 0, false, true, WATER, m), "8: an item no job produces is not limited");

        check(!put(live, 30, false, false, RICE, m),
              "a fetch from somebody else's building is not limited: its place is the job target");
        check(put(live, 30, false, true, RICE, m), "but choosing a destination is");

        s.setMark(other, STORE, mark(11, res()), true);
        live = s.jobsOf(ANN, "Ann");
        check(put(live, 50, true, true, RICE, m) && m.size() == 1 && has(m, 10), "6: own marks win over the other job's");
        check(put(live, 90, true, true, RICE, m) && m.size() == 2, "8: an unmarked job takes the marks of all");

        Jobs gone = liveJobs(live, std::vector<Place>(1, place(70)));
        check(gone.size() == 1 && put(gone, 0, false, true, RICE, m) && m.size() == 1 && has(m, 11),
              "10: marks act only while the hero has a job with that target");

        Store bench;
        bench.setMark(job(1, "Ann", 55), STORE, mark(13, res()), true); // outputs unknown
        Jobs b = bench.jobsOf(ANN, "Ann");
        check(put(b, 55, true, true, WATER, m) && has(m, 13), "unknown product: the job's marks apply to its own output");
        check(!put(b, 0, false, true, WATER, m), "unknown product: they are not borrowed by others");
    }

    int first(const std::vector<size_t>& o) { return o.empty() ? -1 : (int)o[0]; }

    void choosing()
    {
        int c1[] = { 3, 20, 0, 11 };
        std::vector<int> counts(c1, c1 + 4);
        std::vector<size_t> o = order(counts, -1);
        check(o.size() == 3 && o[0] == 1 && o[1] == 3 && o[2] == 0, "3: fullest first, empty ones dropped");
        o = order(counts, 3);
        check(o.size() == 3 && o[0] == 3 && o[1] == 1, "3: held while it has at least half of the fullest");
        counts[3] = 9;
        o = order(counts, 3);
        check(first(o) == 1, "3: released below half");
        counts[3] = 10;
        check(first(order(counts, 3)) == 3, "3: exactly half still holds");
        check(order(std::vector<int>(2, 0), 1).empty(), "4: nothing anywhere, no source");

        Store s;
        check(s.heldSource(ANN, place(50), WATER).none(), "3: nothing held at first");
        s.hold(ANN, place(50), WATER, id(10));
        check(s.heldSource(ANN, place(50), WATER) == id(10), "3: held per hero, target and item");
        check(s.heldSource(ANN, place(51), WATER).none() && s.heldSource(ANN, place(50), RICE).none()
              && s.heldSource(BOB, place(50), WATER).none(), "3: and only for that triple");
        s.reset();
        check(s.heldSource(ANN, place(50), WATER).none(), "new game forgets the held source");
    }

    void places()
    {
        Place a = place(10, "tank"), b = a;
        check(samePlace(a, b), "same building");
        Place unloaded; // a building that is not loaded: only its handle is known
        unloaded.id = a.id;
        check(samePlace(a, unloaded) && samePlace(unloaded, a), "not loaded: the handle alone identifies it");
        unloaded.id = id(99);
        check(!samePlace(a, unloaded), "not loaded and another handle: not the same");
        b.record = "box";
        check(!samePlace(a, b), "the handle now points to another record: not the same");
        b = a;
        b.id = id(99);
        check(samePlace(a, b), "another handle, same record and position: the same (after import)");
        b.x += 30;
        check(!samePlace(a, b), "another handle and position: not the same");
        std::vector<Mark> marks(1, mark(10, res(WATER)));
        check(marked(marks, place(10)) && !marked(marks, place(11)), "4: a demolished mark matches no candidate");
    }

    void forgetting()
    {
        Absences a;
        check(!a.gone("j", true, 0), "10: present");
        check(!a.gone("j", false, 1000), "10: first miss");
        check(!a.gone("j", false, 1500), "10: second miss too soon");
        check(a.gone("j", false, 2100), "10: missed twice a second apart: forget");
        check(!a.gone("k", false, 0), "10: first miss of another");
        check(!a.gone("k", true, 1200), "10: it came back (reorder)");
        check(!a.gone("k", false, 2000), "10: so the count starts over");

        Store s;
        s.setMark(job(1, "Ann", 50), TAKE, mark(10, res(WATER)), true);
        s.forget(ANN, place(50));
        check(s.all().empty(), "10: forgotten");
    }

    Member member(unsigned n, const char* name)
    {
        Member m;
        m.id = id(n);
        m.name = name;
        return m;
    }

    void heroes()
    {
        std::vector<Member> squad;
        squad.push_back(member(1, "Ann"));
        squad.push_back(member(2, "Bob"));
        check(findHero(id(1), "Ann", false, squad) == 0, "hero by handle and name");
        check(findHero(id(9), "Bob", false, squad) == 1, "handle leads nowhere: the one with that name");
        check(findHero(id(1), "Bob", false, squad) == 1, "handle leads to somebody else: by name");
        squad.push_back(member(3, "Bob"));
        check(findHero(id(9), "Bob", false, squad) == -1, "two with that name: the marks wait");
        check(findHero(id(2), "Bob", false, squad) == 1, "handle and name still identify among namesakes");
        check(findHero(id(9), "Eve", false, squad) == -1, "nobody: the marks wait");
        check(findHero(id(1), "Old name", false, squad) == -1, "fresh from a save, a handle alone is not trusted");
        check(findHero(id(1), "Old name", true, squad) == 0, "a hero already recognised was renamed");

        Store s;
        Job j = job(1, "Ann", 50);
        s.setMark(j, TAKE, mark(10, res(WATER)), true);
        Jobs loaded = s.all();
        check(loaded.size() == 1, "one record");
        if (loaded.empty())
            return;
        loaded[0].bound = false;
        s.replace(loaded);
        check(s.jobsOf(ANN, "Imposter").empty(), "an unrecognised record does not act on another name");
        check(s.jobsOf(ANN, "Ann").size() == 1, "the AI thread recognises handle and name at once");
        s.rebind(ANN, "Ann", BOB, "Ann");
        check(s.jobsOf(ANN, "Ann").empty() && s.jobsOf(BOB, "Ann").size() == 1, "rebound to the new handle");
    }

    JobInfo info(unsigned target, bool storage, const Resources& inputs, const Resources& outputs, bool any = false)
    {
        JobInfo i;
        i.target = place(target);
        i.storageTarget = storage;
        i.inputs = inputs;
        i.outputs = outputs;
        i.anyInput = any;
        return i;
    }

    // A mark on a building of another type than the job targets.
    Mark other(unsigned n, const Resources& r)
    {
        Mark m = mark(n, r);
        m.place.record = "source";
        return m;
    }

    // What the mark on building n lists; "no mark" when there is none (an empty list means any resource).
    Resources resourcesOf(const std::vector<Mark>& marks, unsigned n)
    {
        for (size_t i = 0; i < marks.size(); ++i)
            if (marks[i].place.id == id(n))
                return marks[i].resources;
        return res("no mark");
    }

    // Rule 12 replaces the shared resources only, also inside a mark that stands for any resource.
    void applyingOverAnyMarks()
    {
        Job j;

        Store s;
        s.setMark(job(1, "Ann", 70), TAKE, other(30, res()), true);       // a kitchen: everything from the chest
        s.setMark(job(1, "Ann", 71), TAKE, other(30, res()), true);       // a job that takes water only
        s.setMark(job(1, "Ann", 50), TAKE, other(10, res(WATER)), true);  // the farm: water from the collector
        std::vector<JobInfo> others;
        others.push_back(info(70, false, res(WATER, VEG), res()));
        others.push_back(info(71, false, res(WATER), res()));
        s.applyToAll(ANN, TAKE, info(50, false, res(WATER), res(RICE)), others);
        check(s.find(ANN, place(70), j) && j.take.size() == 2 && has(j.take, 10) && resourcesOf(j.take, 30) == res(VEG),
              "12: an any-resource mark keeps what is not shared");
        check(s.find(ANN, place(71), j) && j.take.size() == 1 && has(j.take, 10),
              "12: an any-resource mark with nothing left is removed");

        Store same; // the chest is also the farm's water source
        same.setMark(job(1, "Ann", 70), TAKE, other(30, res()), true);
        same.setMark(job(1, "Ann", 50), TAKE, other(30, res()), true);
        same.applyToAll(ANN, TAKE, info(50, false, res(WATER), res(RICE)),
            std::vector<JobInfo>(1, info(70, false, res(WATER, VEG), res())));
        check(same.find(ANN, place(70), j) && j.take.size() == 1 && resourcesOf(j.take, 30) == res(VEG, WATER),
              "12: the copied mark is on the same building: the lists join");

        Store st;
        st.setMark(job(1, "Ann", 55, false, res(RICE, IRON)), STORE, other(30, res()), true); // a box for anything
        st.setMark(job(1, "Ann", 50, false, res(RICE)), STORE, other(31, res(RICE)), true);
        st.applyToAll(ANN, STORE, info(50, false, res(WATER), res(RICE)),
            std::vector<JobInfo>(1, info(55, false, res(), res(RICE, IRON))));
        check(st.find(ANN, place(55), j) && j.store.size() == 2 && has(j.store, 31) && resourcesOf(j.store, 30) == res(IRON),
              "12: an any-resource store mark keeps the other products");
    }

    void applying()
    {
        Store s;
        Job kitchen = job(1, "Ann", 50);
        s.setMark(kitchen, TAKE, other(10, res(WATER)), true);
        s.setMark(job(1, "Ann", 51), TAKE, other(20, res(WATER)), true); // other water mark, to be replaced
        s.setMark(job(1, "Ann", 51), TAKE, other(21, res(VEG)), true);   // other resource, stays

        JobInfo current = info(50, false, res(WATER), res(RICE));
        std::vector<JobInfo> others;
        others.push_back(info(51, false, res(WATER, VEG), res()));
        others.push_back(info(52, false, res(IRON), res()));                 // no shared resource
        others.push_back(info(60, true, res(WATER), res()));                 // water tank
        others.push_back(info(61, true, res(WATER, VEG), res()));            // takes other things too
        others.push_back(info(62, true, res(), res(), true));                // takes everything
        others.push_back(current);                                           // itself
        s.applyToAll(ANN, TAKE, current, others);

        Job j;
        check(s.find(ANN, place(51), j) && has(j.take, 10) && has(j.take, 21) && !has(j.take, 20) && j.take.size() == 2,
              "12: the shared resource is replaced, the rest stays");
        check(!s.find(ANN, place(52), j), "12: a job without that resource is untouched");
        check(s.find(ANN, place(60), j) && has(j.take, 10) && j.storageTarget, "12: a tank of that resource follows");
        check(!s.find(ANN, place(61), j) && !s.find(ANN, place(62), j),
              "12: a storage that accepts other resources is skipped");
        check(s.find(ANN, place(50), j) && j.take.size() == 1, "12: the current job is unchanged");

        Store st;
        st.setMark(job(1, "Ann", 50, false, res(RICE)), STORE, other(30, res()), true); // a box for anything
        std::vector<JobInfo> farms;
        farms.push_back(info(53, false, res(WATER), res(RICE)));
        farms.push_back(info(54, false, res(WATER), res(IRON)));
        st.applyToAll(ANN, STORE, info(50, false, res(WATER), res(RICE)), farms);
        check(st.find(ANN, place(53), j) && has(j.store, 30) && j.store[0].resources == res(RICE),
              "12: a copied mark covers the shared resource only");
        check(j.outputs == res(RICE), "12: the copy knows what that job produces");
        check(!st.find(ANN, place(54), j), "12: another product is untouched");

        // the game never carries between buildings of one type: such a mark would only stall the job
        Store same;
        Mark barrel = mark(40, res(WATER));
        barrel.place.record = "barrel";
        same.setMark(job(1, "Ann", 50), TAKE, barrel, true);
        std::vector<JobInfo> tanks;
        tanks.push_back(info(63, true, res(WATER), res()));
        tanks[0].target.record = "barrel";
        same.applyToAll(ANN, TAKE, info(50, false, res(WATER), res(RICE)), tanks);
        check(!same.find(ANN, tanks[0].target, j), "12: no mark of the target's own type");
    }

    bool overlap(const Box& a, const Box& b)
    {
        return a.left < b.left + b.width && b.left < a.left + a.width && a.top < b.top + b.height
            && b.top < a.top + a.height;
    }
    // Every button inside the panel, under the title, none over another.
    bool fits(const PanelLayout& l, const std::vector<Size>& buttons)
    {
        for (size_t i = 0; i < l.buttons.size(); ++i)
        {
            const Box& b = l.buttons[i];
            if (b.width != buttons[i].width || b.height != buttons[i].height || b.left < 0 || b.top < 0
                || b.left + b.width > l.panel.width || b.top + b.height > l.panel.height
                || b.top < l.title.top + l.title.height)
                return false;
            for (size_t k = 0; k < i; ++k)
                if (overlap(b, l.buttons[k]))
                    return false;
        }
        return l.buttons.size() == buttons.size();
    }
    bool is(const Box& b, int left, int top, int width, int height)
    {
        return b.left == left && b.top == top && b.width == width && b.height == height;
    }

    void geometry()
    {
        std::vector<Size> buttons;
        buttons.push_back(Size(150, 40));
        buttons.push_back(Size(130, 40));
        buttons.push_back(Size(520, 40));
        buttons.push_back(Size(90, 40));
        buttons.push_back(Size(90, 40));
        PanelLayout l = layoutPanel(Size(400, 32), buttons, 1920);
        check(fits(l, buttons) && l.buttons[4].top == l.buttons[0].top && l.panel.width >= 980
              && l.panel.width < 1060 && l.title.height == 32, "panel: one row as wide as its buttons");
        l = layoutPanel(Size(1500, 32), buttons, 1920);
        check(fits(l, buttons) && l.panel.width >= 1500 && l.title.width >= 1500, "panel: as wide as its title");
        l = layoutPanel(Size(400, 32), buttons, 800);
        check(fits(l, buttons) && l.panel.width <= 800 && l.buttons[4].top > l.buttons[0].top,
              "panel: two rows on a narrow screen");

        const Size screen(1920, 1080);
        std::vector<Point> corners;
        corners.push_back(Point(10, 10));
        corners.push_back(Point(20, 40));
        check(is(around(corners, Size(8, 8)), 10, 10, 10, 30), "frame: around the corners");
        check(is(around(corners, Size(40, 30)), -5, 10, 40, 30), "frame: never smaller than a badge");

        const std::vector<Box> none;
        const Size caption(80, 20);
        check(is(captionAbove(Box(100, 100, 50, 50), caption, screen, none), 85, 78, 80, 20), "caption: above");
        check(is(captionAbove(Box(-500, 300, 50, 50), caption, screen, none), 0, 278, 80, 20),
              "caption: target off the left edge");
        check(is(captionAbove(Box(100, 2000, 50, 50), caption, screen, none), 85, 1060, 80, 20),
              "caption: target below the screen");
        check(is(captionAbove(Box(3000, -90, 50, 50), caption, screen, none), 1840, 0, 80, 20),
              "caption: target past the top right corner");

        std::vector<Box> badges(1, Box(100, 70, 40, 30));
        Box c = captionAbove(Box(100, 100, 50, 50), caption, screen, badges);
        check(!overlap(c, badges[0]) && c.top + c.height <= 70, "caption: steps over a badge");
        badges.assign(1, Box(100, 0, 40, 25));
        c = captionAbove(Box(100, 10, 50, 50), caption, screen, badges);
        check(!overlap(c, badges[0]) && c.top >= 25, "caption: goes under a badge at the top edge");

        const std::vector<Box> sides = frameSides(Box(10, 20, 100, 60), 2);
        check(sides.size() == 4 && is(sides[0], 10, 20, 100, 2) && is(sides[1], 10, 78, 100, 2)
              && is(sides[2], 10, 20, 2, 60) && is(sides[3], 108, 20, 2, 60), "frame: four sides");

        // A job row. Standard layout: the text stops 5 short of the cross at 270; ours is 30 wide, 1 off it.
        check(rowEnd(10, 5, 270, 239, true) == 237, "row: the text makes room");
        check(rowEnd(10, 5, 270, 239, false) == 265, "row: and has its own width back");
        // Dark UI: an unnamed plate reaching 3 under the cross at 254, the text 11 short of it.
        check(rowEnd(0, -3, 254, 228, true) == 228, "row: Dark UI: the plate ends at the button");
        check(rowEnd(10, 11, 254, 228, true) == 226, "row: Dark UI: the text ends before it");
        check(rowEnd(0, -3, 254, 228, false) == 257 && rowEnd(10, 11, 254, 228, false) == 243,
              "row: a cell reused without a button is as the layout made it");
        check(rowEnd(0, 50, 270, 239, true) == 220, "row: what stops short of the button is left alone");
        check(rowEnd(250, -3, 254, 228, true) == 257, "row: what starts beyond the button is left alone");
        check(rowEnd(238, 5, 270, 239, true) == 238, "row: never narrower than nothing");
    }

    void saving()
    {
        Store s;
        Job j = job(1, "\xd0\x90\xd0\xbd\xd1\x8f\tT", 50, true, res(RICE, VEG)); // Russian name with a tab
        j.target.record = "13667-Better Storage, System.mod";
        j.target.x = -71852.5f;
        s.setMark(j, TAKE, mark(10, res(WATER)), true);
        s.setMark(j, TAKE, mark(11, res()), true);
        s.setMark(j, STORE, mark(12, res("5-a,b.mod", RICE)), true);
        std::string text = serialize(s.all());
        check(text.compare(0, 13, "JobSources 1\n") == 0, "version line");

        Jobs back;
        check(parse(text, back) == 0 && back.size() == 1, "round trip");
        if (back.size() != 1)
            return;
        const Job& b = back[0];
        check(b.hero == j.hero && b.heroName == j.heroName && !b.bound, "hero, name and not yet bound");
        check(b.target.id == j.target.id && b.target.record == j.target.record && b.target.x == j.target.x
              && b.storageTarget && b.outputs == j.outputs, "target and facts");
        check(b.take.size() == 2 && b.store.size() == 1 && b.take[0].resources == res(WATER)
              && b.take[1].resources.empty() && b.store[0].resources == res("5-a,b.mod", RICE)
              && b.take[0].place.id == id(10) && b.take[0].place.record == "tank" && b.take[0].place.z == -5,
              "marks");

        std::string broken = text;
        size_t at = broken.find('\n') + 1;
        broken.insert(at, "take\t3-100-1-77-7\ttank\t0\t0\t0\t\n"   // a mark before any job
                          "garbage\n"
                          "job\tbroken\n"
                          "store\t3-100-1-77-7\ttank\t0\t0\t0\t\n"); // belongs to the broken job
        back.clear();
        check(parse(broken, back) == 4 && back.size() == 1 && back[0].take.size() == 2, "broken lines are skipped");
        back.clear();
        check(parse("", back) == 0 && back.empty(), "empty file");
        check(parse("JobSources 9\njob\n", back) > 0 && back.empty(), "another version is not read");
        back.clear();
        std::string crlf;
        for (size_t i = 0; i < text.size(); ++i)
            crlf += text[i] == '\n' ? std::string("\r\n") : std::string(1, text[i]);
        check(parse(crlf, back) == 0 && back.size() == 1 && back[0].take.size() == 2, "windows line ends");

        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        std::wstring dir = std::wstring(temp) + L"js-\x0441\x0435\x0439\x0432"; // a Russian folder
        CreateDirectoryW(dir.c_str(), 0);
        int bytes = WideCharToMultiByte(CP_UTF8, 0, temp, -1, 0, 0, 0, 0);
        std::string location(bytes - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, temp, -1, &location[0], bytes - 1, 0, 0);
        std::wstring path = savePath(location, "js-\xd1\x81\xd0\xb5\xd0\xb9\xd0\xb2");
        check(path == dir + L"\\JobSources.txt", "save path from UTF-8");
        check(savePath("C:\\s", "a") == L"C:\\s\\a\\JobSources.txt" && savePath("C:\\s\\", "a") == L"C:\\s\\a\\JobSources.txt",
              "separator added when missing");

        removeFile(path);
        std::string read = "x";
        check(!readFile(path, read), "no file yet");
        check(writeFile(path, "one") && writeFile(path, text) && readFile(path, read) && read == text,
              "written to a Russian folder, replaced");
        check(GetFileAttributesW((path + L".tmp").c_str()) == INVALID_FILE_ATTRIBUTES, "no temporary file left");
        check(removeFile(path) && !readFile(path, read) && removeFile(path), "removed, and removing nothing is fine");
        check(!writeFile(dir + L"\\none\\JobSources.txt", "x"), "a folder that is not there yet: false, try later");
        RemoveDirectoryW(dir.c_str());

        s.reset();
        check(s.all().empty(), "new game starts without marks");
    }

    Store* g_shared;
    volatile LONG g_stop, g_bad;

    DWORD WINAPI aiThread(void*)
    {
        while (!g_stop)
        {
            Jobs jobs = g_shared->jobsOf(ANN, "Ann");
            std::vector<Mark> m;
            if (takeLimit(jobs, place(50), WATER, m))
                for (size_t i = 0; i < m.size(); ++i)
                    if (m[i].place.record != "tank" || m[i].resources.size() != 1)
                        InterlockedIncrement(&g_bad);
            g_shared->hold(ANN, place(50), WATER, id(10));
        }
        return 0;
    }

    void threads()
    {
        Store s;
        g_shared = &s;
        HANDLE t = CreateThread(0, 0, aiThread, 0, 0, 0);
        DWORD start = GetTickCount();
        for (unsigned i = 0; GetTickCount() - start < 500; ++i)
        {
            s.setMark(job(1, "Ann", 50), TAKE, mark(10 + i % 7, res(WATER)), i % 3 != 0);
            if (i % 100 == 0)
                s.reset();
        }
        g_stop = 1;
        WaitForSingleObject(t, INFINITE);
        CloseHandle(t);
        check(g_bad == 0, "two threads: copies stay whole");
    }

    Given given(const std::string& item, const char* name, bool wanted)
    {
        Given g;
        g.item = item;
        g.name = name;
        g.wanted = wanted;
        return g;
    }
    std::vector<Given> one(const Given& g) { return std::vector<Given>(1, g); }

    bool forMachine(const Store& s, const Id& hero, const std::string& item, unsigned n)
    {
        return samePlace(s.carriedFor(hero, item), place(n));
    }
    bool forNone(const Store& s, const Id& hero, const std::string& item) { return s.carriedFor(hero, item).id.none(); }

    void carrying()
    {
        Store s;
        check(forNone(s, ANN, RICE) && s.carried(ANN) == "-", "nothing carried at first");
        s.took(ANN, one(given(RICE, "Rice", true)), place(5), "Still@5,0");
        check(forMachine(s, ANN, RICE, 5), "a take for a machine is remembered");
        check(forNone(s, BOB, RICE), "for that hero only");
        s.took(ANN, one(given(WATER, "Water", true)), place(5), "Still@5,0");
        check(forMachine(s, ANN, RICE, 5) && forMachine(s, ANN, WATER, 5), "rice, then water: both");
        check(s.carried(ANN) == "Water>Still@5,0; Rice>Still@5,0" && s.carried(BOB) == "-", "as the log shows it");

        std::vector<Given> two = one(given(RICE, "Rice", true));
        two.push_back(given(VEG, "Veg", false));
        s.took(ANN, one(given(VEG, "Veg", true)), place(6), "Kitchen@6,0");
        s.took(ANN, two, place(6), "Kitchen@6,0");
        check(forMachine(s, ANN, RICE, 6), "a later take for another machine moves the item to it");
        check(forNone(s, ANN, VEG), "what the machine does not take in is forgotten");
        check(forMachine(s, ANN, WATER, 5), "what the source does not give is left alone");

        two = one(given(RICE, "Rice", false));
        s.took(ANN, two, Place(), "-");
        check(forNone(s, ANN, RICE) && forMachine(s, ANN, WATER, 5), "a take for no machine forgets its own items");

        s.reset();
        check(forNone(s, ANN, WATER), "a load or a new game forgets it");
        s.took(ANN, one(given(RICE, "Rice", true)), place(5), "Still@5,0");
        s.replace(Jobs());
        check(forNone(s, ANN, RICE), "so does reading a save");
    }

    bool left(const Jobs& jobs, const StoreAsk& ask, const Place& working, const OwnMachine& m, const char* why = "")
    {
        std::string item = "?";
        const bool result = leftOut(jobs, ask, working, m, item);
        return result && (!*why || item == why);
    }

    void machines()
    {
        // A farm (1) with rice sent to box 7; the machine asked about is 5.
        Jobs live(1, job(1, "Ann", 1, false, res(RICE)));
        live[0].store.push_back(mark(7, res(RICE)));
        OwnMachine m;
        m.place = place(5);
        m.items = res(RICE);
        StoreAsk ask;
        ask.destination = true;

        check(left(live, ask, Place(), m, RICE.c_str()), "own machine without the mark: left out");
        check(!left(Jobs(), ask, Place(), m), "no marks: as in the game");
        Jobs marked = live;
        marked[0].store.push_back(mark(5, res(RICE)));
        check(!left(marked, ask, Place(), m), "marked: offered");
        check(!left(live, ask, place(5), m), "what the hero works for: offered");
        check(left(live, ask, place(4), m), "working on another machine does not help");

        m.forIt = res(RICE);
        check(!left(live, ask, Place(), m), "carried for it: offered");
        m.lying = res(RICE);
        check(left(live, ask, Place(), m), "unless the same lies in another own machine being emptied");
        m.lying = res(VEG);
        check(!left(live, ask, Place(), m), "something else lying there does not matter");
        m.forIt = m.lying = res();

        m.items = res(WATER);
        check(!left(live, ask, Place(), m), "an item without marks limits nothing");
        m.items = res(WATER, RICE);
        check(left(live, ask, Place(), m, RICE.c_str()), "one marked item leaves the whole machine out");
        m.forIt = res(WATER);
        check(left(live, ask, Place(), m, RICE.c_str()), "carried water does not excuse the rice");
        m.forIt = res();

        // Asking about a building that is not the hero's machine, without choosing a place.
        const Place box = place(8);
        ask.subject = &box;
        ask.destination = false;
        check(!left(live, ask, Place(), m), "the check before fetching from a storage hides nothing");
        ask.destination = true;
        check(left(live, ask, Place(), m), "choosing where to carry does");
        const Place farm = place(1);
        ask.subject = &farm;
        ask.ownMachine = true;
        ask.destination = false;
        check(left(live, ask, Place(), m), "so does the check before emptying an own machine");
    }
}

int main()
{
    rules();
    storing();
    choosing();
    places();
    forgetting();
    heroes();
    applying();
    applyingOverAnyMarks();
    geometry();
    saving();
    threads();
    carrying();
    machines();
    return report("core");
}
