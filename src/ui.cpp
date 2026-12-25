// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The button in the job list, the selection panel, the badges over buildings, the frame on a job's target.
// Main thread only.
// Buildings, heroes and jobs are kept as handles and looked up again in every frame.
#include "ui.h"
#include "clicks.h"
#include "jobs.h"
#include "layout.h"

#include <kenshi/gui/OrdersPanel.h>
#include <kenshi/InputHandler.h>
#include <kenshi/util/UtilityT.h>
#include <mygui/MyGUI.h>

#include <math.h>
#include <string.h>

#include <algorithm>

static_assert(offsetof(InputHandler, escape) == 0xE6, "InputHandler::escape");
static_assert(offsetof(PlayerInterface, selectedCharacter) == 0xF0, "selectedCharacter");
static_assert(offsetof(OrderCellView, orderText) == 0xA8, "OrderCellView::orderText");
static_assert(offsetof(OrderCellView, removeButton) == 0xB0, "OrderCellView::removeButton");
static_assert(offsetof(OrderData, text) == 0x10, "OrderData::text");
static_assert(offsetof(OrdersPanel, ordersCharacter) == 0x0, "OrdersPanel::ordersCharacter");

namespace js
{
    namespace
    {
        typedef OrderCellView* (*CellCreateFn)(OrderCellView*, MyGUI::Widget*);
        typedef void (*CellUpdateFn)(OrderCellView*, const MyGUI::IBDrawItemInfo&, OrderData*);
        typedef void (*MainLoopFn)(GameWorld*, float);
        typedef bool (*EscFn)(void*);
        typedef void (*PanelUpdateFn)(OrdersPanel*, Character*);
        typedef void (*PanelDestroyFn)(OrdersPanel*);

        CellCreateFn o_cellCreate;
        CellUpdateFn o_cellUpdate;
        MainLoopFn o_mainLoop;
        EscFn o_esc;
        PanelUpdateFn o_panelUpdate;
        PanelDestroyFn o_panelDestroy;
        // The job list panel, as last seen: the headers give no address for the game's own pointer to it.
        OrdersPanel* g_panel;

        const char* const ROW = "JobSources_Job"; // the button in a job row
        const char* const GAP = "JobSources_Gap"; // on a neighbour of the cross: what the layout left between them
        const char* const PANEL = "JobSources_Panel";
        const char* const TITLE = "JobSources_Title";
        const char* const TAKE_BUTTON = "JobSources_Take";
        const char* const STORE_BUTTON = "JobSources_Store";
        const char* const ALL_BUTTON = "JobSources_All";
        const char* const CLEAR_BUTTON = "JobSources_Clear";
        const char* const DONE_BUTTON = "JobSources_Done";
        const char* const TIP = "JobSources_Tip";
        const char* const TIP_TEXT = "JobSources_TipText";
        const char* const MARKED = "#80ff80ON";
        const char* const FRAME = "JobSources_Frame"; // and 0..3: the sides around a job's target
        const char* const LABEL = "JobSources_Label";
        const char* const LABEL_TEXT = "JobSources_LabelText";

        // As last measured from the badge's text; the frame is never smaller.
        Size g_badge(34, 24);
        UtilityT* g_projection;
        bool g_escHooked, g_buttonWanted, g_frameBroken;
        ULONGLONG g_upkept;

        struct Row
        {
            hand hero, target;
            int type;
            std::string text;
        };
        // By button. Only looked up with a button that has just been clicked, so stale entries do no harm.
        std::map<MyGUI::Widget*, Row> g_rows;

        struct Mode
        {
            bool active, closing;
            hand hero, selected, target;
            int type;
            Side side;
            std::string title, note, tip;
            std::vector<hand> badges;        // the buildings that have a badge
            std::vector<MyGUI::Button*> pool; // the badge widgets; valid while the panel exists
            ULONGLONG listed;
            Mode() : active(false), closing(false), type(0), side(TAKE), listed(0) {}
        } g_mode;

        ULONGLONG now() { return GetTickCount64(); }

        MyGUI::Widget* rootWidget(const std::string& name)
        {
            MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
            return gui ? gui->findWidgetT(name, false) : 0;
        }

        void destroy(const std::string& name)
        {
            if (MyGUI::Widget* w = rootWidget(name))
                MyGUI::Gui::getInstance().destroyWidget(w);
        }

        std::string number(int n)
        {
            std::ostringstream s;
            s << n;
            return s.str();
        }

        std::string badgeName(size_t i) { return "JobSources_Badge" + number((int)i); }

        // A name shown in a caption: '#' starts a colour there.
        std::string plain(const std::string& text)
        {
            std::string out;
            for (size_t i = 0; i < text.size(); ++i)
                out += text[i] == '#' ? std::string("##") : std::string(1, text[i]);
            return out;
        }

        std::string size(int width, int height) { return number(width) + 'x' + number(height); }

        MyGUI::IntSize screen() { return MyGUI::RenderManager::getInstance().getViewSize(); }

        // What a widget needs to show this caption: the text, what its skin keeps around the text, a margin.
        // The font is the player's setting, so nothing is sized by constants. Leaves the widget screen-sized:
        // the caller places it.
        Size needed(MyGUI::TextBox* w, const std::string& caption, int marginX, int marginY)
        {
            const MyGUI::IntSize view = screen();
            w->setCaption(caption);
            w->setSize(view.width, view.height);
            const MyGUI::IntCoord region = w->getTextRegion();
            const MyGUI::IntSize text = w->getTextSize();
            const int around = region.width > 0 && region.width < view.width ? view.width - region.width : 0;
            const int above = region.height > 0 && region.height < view.height ? view.height - region.height : 0;
            return Size(text.width + around + marginX, text.height + above + marginY);
        }

        // What a skin takes of a container's size before its children start.
        Size border(MyGUI::Widget* w)
        {
            const MyGUI::IntSize outer = w->getSize();
            const MyGUI::IntCoord client = w->getClientCoord();
            return Size(std::max(0, outer.width - client.width), std::max(0, outer.height - client.height));
        }

        Character* heroOf(const hand& h)
        {
            Character* c = h.getCharacter();
            return c && c->isPlayerCharacter() ? c : 0;
        }

        // What the row offers, with a side left out while its rule is off.
        bool offered(int type, const hand& target, JobView& job)
        {
            if (!viewJob(type, target, job))
                return false;
            job.canTake = job.canTake && g_takeRules;
            job.canStore = job.canStore && g_storeRules;
            return job.canTake || job.canStore;
        }

        // Is it a job in the hero's list, not a one-off order that the panel also shows?
        bool inJobList(Character* hero, int type, const hand& target)
        {
            const std::vector<JobEntry> list = jobList(hero);
            for (size_t i = 0; i < list.size(); ++i)
                if (list[i].type == type && toId(list[i].target) == toId(target))
                    return true;
            return false;
        }

        // The hero, the job and its offer as they are now; false when the mode has nothing left to show.
        bool current(Character*& hero, JobView& job)
        {
            hero = heroOf(g_mode.hero);
            return hero && offered(g_mode.type, g_mode.target, job) && inJobList(hero, g_mode.type, g_mode.target);
        }

        void refreshRows()
        {
            if (g_panel)
                g_panel->refreshOrders();
        }

        void close()
        {
            if (!g_mode.active)
                return;
            const size_t badges = g_mode.pool.size();
            destroy(PANEL);
            destroy(TIP);
            for (size_t i = 0; i < badges; ++i)
                destroy(badgeName(i));
            g_mode.active = false;
            g_mode.pool.clear();
            g_mode.badges.clear();
            refreshRows();
        }

        // ---- badges ----

        void relist(Character* hero, const JobView& job);

        void toggleBadge(size_t i)
        {
            Character* hero;
            JobView job;
            Building* b = i < g_mode.badges.size() ? g_mode.badges[i].getBuilding() : 0;
            if (!b || !current(hero, job) || !job.offers(g_mode.side))
                return;
            toggle(hero, job, g_mode.side, b);
            g_mode.note.clear();
            relist(hero, job);
            refreshRows();
        }

        void onBadge(MyGUI::Widget* sender)
        {
            try
            {
                for (size_t i = 0; g_mode.active && i < g_mode.pool.size(); ++i)
                    if (g_mode.pool[i] == sender)
                    {
                        toggleBadge(i);
                        return;
                    }
            }
            catch (...) { fail("badge"); }
        }

        // The buttons that fit the job, and everything sized for the text it now shows.
        void updatePanel(const JobView& job)
        {
            MyGUI::Widget* panel = rootWidget(PANEL);
            MyGUI::Widget* titled = panel ? panel->findWidget(TITLE) : 0;
            if (!titled)
                return;
            const char* const names[] = { TAKE_BUTTON, STORE_BUTTON, ALL_BUTTON, CLEAR_BUTTON, DONE_BUTTON };
            const char* const captions[] = { "Take from", "Store in", "Apply to all jobs with this resource",
                                             "Clear", "Done" };
            std::vector<MyGUI::Widget*> shown;
            std::vector<Size> sizes;
            for (int i = 0; i < 5; ++i)
            {
                MyGUI::Widget* w = panel->findWidget(names[i]);
                if (!w)
                    continue;
                MyGUI::Button* b = w->castType<MyGUI::Button>();
                const bool wanted = i == 0 ? job.canTake : i == 1 ? job.canStore : true;
                b->setVisible(wanted);
                if (i < 2)
                    b->setStateSelected(g_mode.side == (i == 0 ? TAKE : STORE));
                if (wanted)
                {
                    shown.push_back(b);
                    sizes.push_back(needed(b, captions[i], 16, 4));
                }
            }
            MyGUI::TextBox* title = titled->castType<MyGUI::TextBox>();
            const Size heading = needed(title, g_mode.title + (g_mode.note.empty() ? "" : "  -  " + g_mode.note), 8, 0);
            const MyGUI::IntSize view = screen();
            const Size edge = border(panel);
            const PanelLayout l = layoutPanel(heading, sizes, view.width - edge.width);
            panel->setCoord((view.width - l.panel.width - edge.width) / 2, 50, l.panel.width + edge.width,
                            l.panel.height + edge.height);
            title->setCoord(l.title.left, l.title.top, l.title.width, l.title.height);
            for (size_t i = 0; i < shown.size(); ++i)
                shown[i]->setCoord(l.buttons[i].left, l.buttons[i].top, l.buttons[i].width, l.buttons[i].height);
        }

        // One size for "+" and "ON", so that a badge does not jump when clicked.
        void sizeBadges()
        {
            if (g_mode.pool.empty())
                return;
            const Size plus = needed(g_mode.pool[0], "+", 12, 2), on = needed(g_mode.pool[0], MARKED, 12, 2);
            g_badge.height = std::max(plus.height, on.height);
            g_badge.width = std::max(std::max(plus.width, on.width), g_badge.height);
            for (size_t i = 0; i < g_mode.pool.size(); ++i)
                g_mode.pool[i]->setSize(g_badge.width, g_badge.height);
        }

        // Which buildings have a badge, and how each badge looks.
        void relist(Character* hero, const JobView& job)
        {
            std::vector<Building*> buildings;
            candidates(hero, job, g_mode.side, buildings);
            MyGUI::Gui& gui = MyGUI::Gui::getInstance();
            while (g_mode.pool.size() < buildings.size())
            {
                MyGUI::Button* b = gui.createWidget<MyGUI::Button>("Kenshi_Button1",
                                                                  MyGUI::IntCoord(0, 0, g_badge.width, g_badge.height),
                                                                  MyGUI::Align::Default, "Back",
                                                                  badgeName(g_mode.pool.size()));
                b->eventMouseButtonClick += MyGUI::newDelegate(onBadge);
                b->setVisible(false);
                g_mode.pool.push_back(b);
            }
            sizeBadges();
            g_mode.badges.clear();
            for (size_t i = 0; i < buildings.size(); ++i)
            {
                g_mode.badges.push_back(buildings[i]->getHandle());
                const bool marked = isMarked(hero, job.target, g_mode.side, buildings[i]);
                g_mode.pool[i]->setCaption(marked ? MARKED : "+");
                g_mode.pool[i]->setStateSelected(marked);
            }
            for (size_t i = buildings.size(); i < g_mode.pool.size(); ++i)
                g_mode.pool[i]->setVisible(false);
            g_mode.listed = GetTickCount64();
            updatePanel(job);
        }

        // Are the building's bounds where the building stands, and a building's size?
        bool bounded(const Ogre::Aabb& box, const Ogre::Vector3& at)
        {
            return fabs(box.mCenter.x - at.x) <= 300 && fabs(box.mCenter.z - at.z) <= 300
                && fabs(box.mCenter.y - at.y) <= 500 && box.mHalfSize.x > 0 && box.mHalfSize.x <= 500
                && box.mHalfSize.y > 0 && box.mHalfSize.y <= 500 && box.mHalfSize.z > 0 && box.mHalfSize.z <= 500;
        }

        // Above the building's roof.
        Ogre::Vector3 top(Building* b)
        {
            const Ogre::Vector3 at = b->getPosition();
            const Ogre::Aabb& box = b->getAABB();
            // Copy and set the fields: the game's maths library is not linked, only its inline parts.
            Ogre::Vector3 roof(box.mCenter);
            roof.y += box.mHalfSize.y + 3.0f;
            if (!bounded(box, at))
            {
                roof.x = at.x;
                roof.y = at.y + 30.0f;
                roof.z = at.z;
            }
            return roof;
        }

        void placeBadges()
        {
            const MyGUI::IntSize view = screen();
            for (size_t i = 0; i < g_mode.badges.size(); ++i)
            {
                Building* b = g_mode.badges[i].getBuilding();
                float x = 0, y = 0;
                const bool seen = b && g_projection->worldToScreenPX(top(b), x, y) && x >= 0 && y >= 0
                    && x < view.width && y < view.height;
                if (seen)
                    g_mode.pool[i]->setPosition((int)x - g_badge.width / 2, (int)y - g_badge.height / 2);
                g_mode.pool[i]->setVisible(seen);
            }
        }

        void showTip(const JobView& job)
        {
            MyGUI::InputManager& input = MyGUI::InputManager::getInstance();
            MyGUI::Widget* focus = input.getMouseFocusWidget();
            Building* b = 0;
            for (size_t i = 0; focus && i < g_mode.badges.size(); ++i)
                if (g_mode.pool[i] == focus)
                    b = g_mode.badges[i].getBuilding();
            MyGUI::Widget* tip = rootWidget(TIP);
            if (!b)
            {
                if (tip)
                    tip->setVisible(false);
                return;
            }
            if (!tip)
            {
                tip = MyGUI::Gui::getInstance().createWidgetT("Widget", "Kenshi_FloatingPanelSkin",
                                                              MyGUI::IntCoord(0, 0, 100, 40), MyGUI::Align::Default,
                                                              "ToolTip", TIP);
                tip->createWidget<MyGUI::TextBox>("Kenshi_TextboxStandardText", MyGUI::IntCoord(8, 6, 100, 40),
                                                  MyGUI::Align::Default, TIP_TEXT);
                g_mode.tip.clear();
            }
            MyGUI::Widget* found = tip->findWidget(TIP_TEXT);
            if (!found)
                return;
            const std::string text = plain(describe(job, g_mode.side, b));
            if (text != g_mode.tip)
            {
                MyGUI::TextBox* box = found->castType<MyGUI::TextBox>();
                box->setTextAlign(MyGUI::Align::Left | MyGUI::Align::Top);
                box->setSize(screen().width, screen().height); // no wrapping while measuring
                box->setCaption(text);
                const MyGUI::IntSize size = box->getTextSize();
                box->setSize(size.width + 4, size.height + 2);
                const Size edge = border(tip);
                tip->setSize(size.width + 20 + edge.width, size.height + 14 + edge.height);
                g_mode.tip = text;
            }
            const MyGUI::IntSize view = MyGUI::RenderManager::getInstance().getViewSize();
            const MyGUI::IntPoint mouse = input.getMousePosition();
            const MyGUI::IntSize size = tip->getSize();
            int left = mouse.left + 18, upper = mouse.top + 18;
            if (left + size.width > view.width)
                left = mouse.left - size.width - 8;
            if (upper + size.height > view.height)
                upper = mouse.top - size.height - 8;
            tip->setPosition(left, upper);
            tip->setVisible(true);
        }

        // ---- panel ----

        void onPanel(MyGUI::Widget* sender)
        {
            try
            {
                const std::string name = sender->getName();
                if (name == DONE_BUTTON)
                {
                    g_mode.closing = true; // the panel goes in the next frame, not under its own click
                    return;
                }
                Character* hero;
                JobView job;
                if (!g_mode.active || !current(hero, job))
                    return;
                g_mode.note.clear();
                if (name == TAKE_BUTTON && job.canTake)
                    g_mode.side = TAKE;
                else if (name == STORE_BUTTON && job.canStore)
                    g_mode.side = STORE;
                else if (name == ALL_BUTTON)
                {
                    const int changed = applyAll(hero, job, g_mode.side);
                    g_mode.note = "applied to " + number(changed) + (changed == 1 ? " other job" : " other jobs");
                    refreshRows();
                }
                else if (name == CLEAR_BUTTON)
                {
                    clearSide(hero, job, g_mode.side);
                    refreshRows();
                }
                relist(hero, job);
            }
            catch (...) { fail("panel"); }
        }

        void panelButton(MyGUI::Widget* panel, const char* name)
        {
            MyGUI::Button* b = panel->createWidget<MyGUI::Button>("Kenshi_Button1", MyGUI::IntCoord(0, 0, 100, 24),
                                                                 MyGUI::Align::Default, name);
            b->eventMouseButtonClick += MyGUI::newDelegate(onPanel);
        }

        // Empty and unplaced: updatePanel captions and lays out.
        void buildPanel()
        {
            MyGUI::Widget* panel = MyGUI::Gui::getInstance().createWidgetT(
                "Widget", "Kenshi_FloatingPanelSkin", MyGUI::IntCoord(0, 50, 600, 80), MyGUI::Align::Default, "Popup",
                PANEL);
            MyGUI::TextBox* title = panel->createWidget<MyGUI::TextBox>(
                "Kenshi_TextboxStandardText", MyGUI::IntCoord(10, 6, 500, 22), MyGUI::Align::Default, TITLE);
            title->setTextAlign(MyGUI::Align::Center);
            panelButton(panel, TAKE_BUTTON);
            panelButton(panel, STORE_BUTTON);
            panelButton(panel, ALL_BUTTON);
            panelButton(panel, CLEAR_BUTTON);
            panelButton(panel, DONE_BUTTON);
        }

        // One line when the panel opens: what the sizes came out to with the player's font.
        void reportSizes(MyGUI::Widget* row)
        {
            MyGUI::Widget* panel = rootWidget(PANEL);
            MyGUI::Widget* title = panel ? panel->findWidget(TITLE) : 0;
            if (!title)
                return;
            const MyGUI::IntSize view = screen();
            Line("UI", 0).f("screen", size(view.width, view.height))
                .f("text", title->castType<MyGUI::TextBox>()->getTextSize().height)
                .f("panel", size(panel->getWidth(), panel->getHeight()))
                .f("badge", size(g_badge.width, g_badge.height))
                .f("row", size(row->getWidth(), row->getHeight())).write();
        }

        void onRow(MyGUI::Widget* sender)
        {
            try
            {
                std::map<MyGUI::Widget*, Row>::const_iterator it = g_rows.find(sender);
                if (it == g_rows.end() || !ou || !ou->player)
                    return;
                const Row row = it->second;
                Character* hero = heroOf(row.hero);
                JobView job;
                if (!hero || !offered(row.type, row.target, job))
                    return;
                const bool same = g_mode.active && g_mode.type == row.type && toId(g_mode.hero) == toId(row.hero)
                    && toId(g_mode.target) == toId(row.target);
                if (same)
                {
                    g_mode.closing = true; // the same button again
                    return;
                }
                close();
                g_mode.active = true;
                g_mode.closing = false;
                g_mode.hero = row.hero;
                g_mode.selected = ou->player->selectedCharacter;
                g_mode.target = row.target;
                g_mode.type = row.type;
                g_mode.side = job.canTake ? TAKE : STORE;
                g_mode.title = plain(hero->getName()) + " - " + row.text;
                g_mode.note.clear();
                buildPanel();
                relist(hero, job);
                reportSizes(sender);
            }
            catch (...) { fail("open"); }
        }

        // ---- the button in a job row ----

        MyGUI::Button* rowButton(OrderCellView* cell)
        {
            MyGUI::Widget* parent = cell && cell->removeButton ? cell->removeButton->getParent() : 0;
            if (!parent)
                return 0;
            if (MyGUI::Widget* found = parent->findWidget(ROW))
                return found->castType<MyGUI::Button>(false);
            // Beside the cross, wherever the layout or a mod of it has put that.
            const MyGUI::IntCoord cross = cell->removeButton->getCoord();
            for (size_t i = 0; i < parent->getChildCount(); ++i) // before ours is one of them
            {
                MyGUI::Widget* other = parent->getChildAt(i);
                if (other != cell->removeButton)
                    other->setUserString(GAP, number(cross.left - other->getCoord().right()));
            }
            MyGUI::Button* button = parent->createWidget<MyGUI::Button>(
                "Kenshi_Button1", MyGUI::IntCoord(cross.left - cross.width - 1, cross.top, cross.width, cross.height),
                MyGUI::Align::Right | MyGUI::Align::VStretch, ROW);
            button->setCaption("I/O");
            button->eventMouseButtonClick += MyGUI::newDelegate(onRow);
            button->setVisible(false);
            return button;
        }

        // As high as the row the game made, as wide as its text in the font of the cross.
        void sizeRowButton(OrderCellView* cell, MyGUI::Button* button, const std::string& caption)
        {
            const MyGUI::IntCoord cross = cell->removeButton->getCoord();
            // A cross that is only a picture (Dark UI) has no font to share: then that of the row's text.
            MyGUI::TextBox* model = !cell->removeButton->getCaption().empty() ? cell->removeButton : cell->orderText;
            if (model && !model->getFontName().empty())
                button->setFontName(model->getFontName());
            button->setCaption(caption);
            if (button->getTextSize().height > cross.height)
                button->setFontHeight(cross.height);
            const int width = std::max(cross.width, needed(button, caption, 6, 0).width);
            button->setCoord(cross.left - width - 1, cross.top, width, cross.height);
        }

        // Cells are reused: everything about the button follows the row that is in the cell now.
        void bindRow(OrderCellView* cell, OrderData* data)
        {
            MyGUI::Button* button = rowButton(cell);
            if (!button)
                return;
            bool show = false;
            Row row;
            Character* hero = 0;
            OrdersPanel* panel = g_panel;
            if (healthy() && data && data->task && panel)
            {
                TaskMatch match(const_cast<Tasker*>(data->task));
                if (match.taskData && usesMarks((int)match.key()))
                {
                    row.hero = panel->ordersCharacter;
                    row.type = (int)match.key();
                    row.target = match.subject;
                    row.text = data->text;
                    hero = heroOf(row.hero);
                    JobView job;
                    show = hero && offered(row.type, row.target, job) && inJobList(hero, row.type, row.target);
                }
            }
            button->setVisible(show);
            if (show)
            {
                g_rows[button] = row;
                const bool marked = hasMarks(hero, row.target);
                button->setStateSelected(marked);
                sizeRowButton(cell, button, marked ? "#ffcc33I/O" : "I/O");
            }
            // The text, and in Dark UI a plate behind it, make room for the button and take it back.
            MyGUI::Widget* parent = button->getParent();
            for (size_t i = 0; i < parent->getChildCount(); ++i)
            {
                MyGUI::Widget* other = parent->getChildAt(i);
                const std::string& gap = other->getUserString(GAP);
                if (gap.empty())
                    continue;
                const int right = rowEnd(other->getLeft(), atoi(gap.c_str()), cell->removeButton->getLeft(),
                                         button->getLeft(), show);
                other->setSize(right - other->getLeft(), other->getHeight());
            }
        }

        void h_panelUpdate(OrdersPanel* self, Character* character)
        {
            g_panel = self; // before the original: it fills the cells
            o_panelUpdate(self, character);
        }

        void h_panelDestroy(OrdersPanel* self)
        {
            if (g_panel == self)
                g_panel = 0;
            o_panelDestroy(self);
        }

        OrderCellView* h_cellCreate(OrderCellView* self, MyGUI::Widget* parent)
        {
            OrderCellView* result = o_cellCreate(self, parent);
            try
            {
                if (g_buttonWanted)
                    rowButton(result);
            }
            catch (...) { fail("cell"); }
            return result;
        }

        void h_cellUpdate(OrderCellView* self, const MyGUI::IBDrawItemInfo& info, OrderData* data)
        {
            o_cellUpdate(self, info, data);
            try
            {
                if (g_buttonWanted)
                    bindRow(self, data);
            }
            catch (...) { fail("row"); }
        }

        // ---- the frame around a job's target ----

        std::string sideName(int i) { return FRAME + number(i); }

        // Lines on the lowest layer, so that they lie under the badges; the caption above the game's own panels.
        // None of them takes the mouse.
        void ensureFrame()
        {
            if (rootWidget(LABEL))
                return;
            MyGUI::Gui& gui = MyGUI::Gui::getInstance();
            const MyGUI::Colour yellow(1.0f, 0.8f, 0.2f); // #ffcc33, as the lit button
            for (int i = 0; i < 4; ++i)
            {
                destroy(sideName(i));
                MyGUI::Widget* side = gui.createWidgetT("Widget", "WhiteSkin", MyGUI::IntCoord(0, 0, 2, 2),
                                                        MyGUI::Align::Default, "Wallpaper", sideName(i));
                side->setColour(yellow);
                side->setNeedMouseFocus(false);
                side->setVisible(false);
            }
            MyGUI::Widget* label = gui.createWidgetT("Widget", "Kenshi_FloatingPanelSkin", MyGUI::IntCoord(0, 0, 100, 40),
                                                     MyGUI::Align::Default, "Window", LABEL);
            label->setNeedMouseFocus(false);
            MyGUI::TextBox* text = label->createWidget<MyGUI::TextBox>(
                "Kenshi_TextboxStandardText", MyGUI::IntCoord(4, 2, 90, 30), MyGUI::Align::Default, LABEL_TEXT);
            text->setNeedMouseFocus(false);
            text->setTextColour(yellow);
            label->setVisible(false);
        }

        void hideFrame()
        {
            for (int i = 0; i < 4; ++i)
                if (MyGUI::Widget* side = rootWidget(sideName(i)))
                    side->setVisible(false);
            if (MyGUI::Widget* label = rootWidget(LABEL))
                label->setVisible(false);
        }

        void destroyFrame()
        {
            for (int i = 0; i < 4; ++i)
                destroy(sideName(i));
            destroy(LABEL);
        }

        // A projected coordinate, which near the camera can be anything.
        int pixel(float v) { return !(v > -20000.0f) ? -20000 : v > 20000.0f ? 20000 : (int)v; }

        // The target of the job under the cursor, else of the job the panel is open for.
        Building* framed()
        {
            MyGUI::InputManager* input = MyGUI::InputManager::getInstancePtr();
            MyGUI::Widget* focus = input ? input->getMouseFocusWidget() : 0;
            if (focus && focus->getName() == ROW)
            {
                std::map<MyGUI::Widget*, Row>::const_iterator it = g_rows.find(focus);
                JobView job;
                if (it != g_rows.end() && offered(it->second.type, it->second.target, job))
                    return it->second.target.getBuilding();
            }
            return g_mode.active ? g_mode.target.getBuilding() : 0;
        }

        void drawFrame(Building* b)
        {
            if (!b)
            {
                hideFrame();
                return;
            }
            const Ogre::Vector3 at = b->getPosition();
            const Ogre::Aabb& box = b->getAABB();
            const bool bounds = bounded(box, at);
            Ogre::Vector3 middle(box.mCenter);
            if (!bounds)
            {
                middle.x = at.x;
                middle.y = at.y;
                middle.z = at.z;
            }
            float x = 0, y = 0;
            if (!g_projection->worldToScreenPX(middle, x, y))
            {
                hideFrame(); // behind the camera
                return;
            }
            std::vector<Point> corners;
            for (int i = 0; bounds && i < 8; ++i)
            {
                Ogre::Vector3 corner(box.mCenter);
                corner.x += (i & 1 ? 1.0f : -1.0f) * box.mHalfSize.x;
                corner.y += (i & 2 ? 1.0f : -1.0f) * box.mHalfSize.y;
                corner.z += (i & 4 ? 1.0f : -1.0f) * box.mHalfSize.z;
                float cx = 0, cy = 0;
                if (g_projection->worldToScreenPX(corner, cx, cy))
                    corners.push_back(Point(pixel(cx), pixel(cy)));
            }

            ensureFrame();
            MyGUI::Widget* label = rootWidget(LABEL);
            MyGUI::Widget* found = label ? label->findWidget(LABEL_TEXT) : 0;
            if (!found)
                return;
            // Without usable bounds there is nothing to draw around: the caption alone, over the spot.
            const Box frame = corners.empty() ? Box(pixel(x), pixel(y), 0, 0) : around(corners, g_badge);
            const std::vector<Box> sides = frameSides(frame, 2);
            for (int i = 0; i < 4; ++i)
                if (MyGUI::Widget* side = rootWidget(sideName(i)))
                {
                    side->setCoord(sides[i].left, sides[i].top, sides[i].width, sides[i].height);
                    side->setVisible(!corners.empty());
                }

            MyGUI::TextBox* text = found->castType<MyGUI::TextBox>();
            const Size name = needed(text, plain(b->getName()), 4, 2);
            const Size edge = border(label);
            const Size caption(name.width + 8 + edge.width, name.height + 4 + edge.height);
            std::vector<Box> badges;
            for (size_t i = 0; g_mode.active && i < g_mode.badges.size(); ++i)
                if (g_mode.pool[i]->getVisible())
                {
                    const MyGUI::IntCoord c = g_mode.pool[i]->getCoord();
                    badges.push_back(Box(c.left, c.top, c.width, c.height));
                }
            const MyGUI::IntSize view = screen();
            const Box spot = captionAbove(frame, caption, Size(view.width, view.height), badges);
            label->setCoord(spot.left, spot.top, spot.width, spot.height);
            text->setCoord(4, 2, name.width, name.height);
            label->setVisible(true);
        }

        // ---- every frame ----

        // Keeps the open panel and its badges true to the game, or closes it.
        void keepMode(bool loading)
        {
            if (!rootWidget(PANEL))
            {
                close(); // the game removed the panel: clear away what is left, all of it looked up by name
                return;
            }
            Character* hero;
            JobView job;
            if (loading || g_mode.closing || !healthy() || !ou->player
                || toId(ou->player->selectedCharacter) != toId(g_mode.selected) || !current(hero, job)
                || (!g_escHooked && key && key->escape))
            {
                close();
                return;
            }
            if (!job.offers(g_mode.side))
                g_mode.side = job.canTake ? TAKE : STORE;
            if (now() - g_mode.listed >= 1000)
                relist(hero, job);
            placeBadges();
            showTip(job);
        }

        void tick()
        {
            const ULONGLONG at = now();
            const bool loading = ou->isLoadingFromASaveGame();
            if (!loading && at - g_upkept >= 1000)
            {
                g_upkept = at;
                upkeep(at);
            }
            if (!g_buttonWanted)
                return;
            if (g_mode.active)
                keepMode(loading);
            // After the badges: the caption steps aside from them. A fault in this ornament turns it off alone,
            // before repeated faults turn the whole mod off.
            if (!g_frameBroken)
                try
                {
                    drawFrame(!loading && healthy() ? framed() : 0);
                }
                catch (...)
                {
                    g_frameBroken = true;
                    fail("frame marker");
                }
        }

        void h_mainLoop(GameWorld* self, float time)
        {
            o_mainLoop(self, time);
            try
            {
                if (self && self == ou)
                    tick();
            }
            catch (...) { fail("frame"); }
        }

        // ---- the world ----

        // A click on a building that has a badge toggles its mark.
        bool clickedBadge(RootObject* object)
        {
            for (size_t i = 0; g_mode.active && i < g_mode.badges.size(); ++i)
            {
                Building* b = g_mode.badges[i].getBuilding();
                if (b && static_cast<RootObject*>(b) == object)
                {
                    toggleBadge(i);
                    return true;
                }
            }
            return false;
        }

        // EscMenu::openedOtherWindows: true means Escape has been used up and the menu stays shut.
        bool h_esc(void* self)
        {
            try
            {
                if (g_mode.active)
                {
                    close();
                    return true;
                }
            }
            catch (...) { fail("escape"); }
            return o_esc(self);
        }

        // ---- addresses the headers do not give ----

        const unsigned char* moduleBase() { return reinterpret_cast<const unsigned char*>(GetModuleHandleW(0)); }

        UtilityT* findProjection()
        {
            const unsigned char* base = moduleBase();
            const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            const IMAGE_NT_HEADERS64* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
            const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
            const void* method = reinterpret_cast<const void*>(KenshiLib::GetRealAddress(&UtilityT::worldToScreenPX));
            for (unsigned i = 0; method && i < nt->FileHeader.NumberOfSections; ++i)
                if (memcmp(section[i].Name, ".text", 6) == 0)
                    return const_cast<UtilityT*>(static_cast<const UtilityT*>(
                        instanceFor(base + section[i].VirtualAddress, section[i].Misc.VirtualSize, method)));
            return 0;
        }

        // Address from Squad Autonomy (github.com/Au2942/KenshiPlugins), checked against the function's first bytes.
        // That mod hooks the same function too, so its jump may be over the first bytes; AddHook chains the two.
        intptr_t findEsc()
        {
            static const unsigned char head[] = {
                0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE, 0xFF, 0xFF, 0xFF, 0x48,
                0x89, 0x5C, 0x24, 0x40, 0x48, 0x89, 0x74, 0x24, 0x50, 0x48, 0x8B, 0xF1, 0x40, 0x32, 0xFF, 0x33 };
            KenshiLib::BinaryVersion version = KenshiLib::GetKenshiVersion();
            if (version.GetVersion() != "1.0.65")
                return 0;
            const unsigned char* at = moduleBase()
                + (version.GetPlatform() == KenshiLib::BinaryVersion::STEAM ? 0x916250 : 0x915970);
            return startsAs(at, head, sizeof head) ? reinterpret_cast<intptr_t>(at) : 0;
        }
    }

    void closeSelection()
    {
        try
        {
            close();
            destroyFrame();
        }
        catch (...) { fail("close"); }
        g_panel = 0; // a load or a new game follows: wait to be shown the panel again
    }

    void installUi(std::string& report)
    {
        // The frame hook also keeps the marks up to date, so it goes in whatever happens to the interface.
        const bool frame = install(report, "mainLoop", &GameWorld::_NV_mainLoop_GPUSensitiveStuff, &h_mainLoop,
                                   &o_mainLoop);
        g_projection = findProjection();
        report += std::string(",projection") + (g_projection ? "=ok" : "=FAIL");
        if (!frame || !g_projection)
            return; // no badges could be drawn: no button either
        const bool panel = install(report, "OrdersPanel::update", &OrdersPanel::update, &h_panelUpdate, &o_panelUpdate);
        const bool gone = install(report, "OrdersPanel::~OrdersPanel", &OrdersPanel::_DESTRUCTOR, &h_panelDestroy,
                                  &o_panelDestroy);
        g_buttonWanted = panel && gone
            && install(report, "OrderCellView::update", &OrderCellView::update, &h_cellUpdate, &o_cellUpdate);
        if (!g_buttonWanted)
            return;
        install(report, "OrderCellView", &OrderCellView::_CONSTRUCTOR, &h_cellCreate, &o_cellCreate);
        installClicks(report, &clickedBadge);
        const intptr_t esc = findEsc();
        if (esc)
            g_escHooked = installAt(report, "escMenu", esc, (void*)&h_esc, (void**)&o_esc);
        else
            report += ",escMenu=no address"; // Esc then closes the panel, and the game's menu opens too
    }
}
