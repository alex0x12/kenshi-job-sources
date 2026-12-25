// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// The button in the job list, the selection panel, the badges over buildings. Main thread only.
// Buildings, heroes and jobs are kept as handles and looked up again in every frame.
#include "ui.h"
#include "jobs.h"

#include <kenshi/gui/OrdersPanel.h>
#include <kenshi/InputHandler.h>
#include <kenshi/util/UtilityT.h>
#include <mygui/MyGUI.h>

#include <math.h>
#include <string.h>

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
        typedef void (*SelectFn)(PlayerInterface*, RootObject*, bool);
        typedef bool (*OrderFn)(PlayerInterface*, Building*, const Ogre::Vector3&, bool);
        typedef bool (*EscFn)(void*);
        typedef void (*PanelUpdateFn)(OrdersPanel*, Character*);
        typedef void (*PanelDestroyFn)(OrdersPanel*);

        CellCreateFn o_cellCreate;
        CellUpdateFn o_cellUpdate;
        MainLoopFn o_mainLoop;
        SelectFn o_select;
        OrderFn o_order;
        EscFn o_esc;
        PanelUpdateFn o_panelUpdate;
        PanelDestroyFn o_panelDestroy;
        // The job list panel, as last seen: the headers give no address for the game's own pointer to it.
        OrdersPanel* g_panel;

        const char* const ROW = "JobSources_Job"; // the button in a job row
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
        const int BADGE_W = 34, BADGE_H = 24;

        UtilityT* g_projection;
        bool g_escHooked, g_buttonWanted;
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

        void updatePanel(const JobView& job)
        {
            MyGUI::Widget* panel = rootWidget(PANEL);
            if (!panel)
                return;
            if (MyGUI::Widget* w = panel->findWidget(TITLE))
                w->castType<MyGUI::TextBox>()->setCaption(g_mode.title + (g_mode.note.empty() ? "" : "  -  " + g_mode.note));
            if (MyGUI::Widget* w = panel->findWidget(TAKE_BUTTON))
            {
                w->setVisible(job.canTake);
                w->castType<MyGUI::Button>()->setStateSelected(g_mode.side == TAKE);
            }
            if (MyGUI::Widget* w = panel->findWidget(STORE_BUTTON))
            {
                w->setVisible(job.canStore);
                w->castType<MyGUI::Button>()->setStateSelected(g_mode.side == STORE);
            }
        }

        // Which buildings have a badge, and how each badge looks.
        void relist(Character* hero, const JobView& job)
        {
            std::vector<Building*> buildings;
            candidates(hero, job, g_mode.side, buildings);
            MyGUI::Gui& gui = MyGUI::Gui::getInstance();
            while (g_mode.pool.size() < buildings.size())
            {
                MyGUI::Button* b = gui.createWidget<MyGUI::Button>("Kenshi_Button1", MyGUI::IntCoord(0, 0, BADGE_W, BADGE_H),
                                                                  MyGUI::Align::Default, "Back",
                                                                  badgeName(g_mode.pool.size()));
                b->eventMouseButtonClick += MyGUI::newDelegate(onBadge);
                b->setVisible(false);
                g_mode.pool.push_back(b);
            }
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

        // Above the building's roof.
        Ogre::Vector3 top(Building* b)
        {
            const Ogre::Vector3 at = b->getPosition();
            const Ogre::Aabb& box = b->getAABB();
            // Copy and set the fields: the game's maths library is not linked, only its inline parts.
            Ogre::Vector3 roof(box.mCenter);
            roof.y += box.mHalfSize.y + 3.0f;
            if (fabs(roof.x - at.x) > 300 || fabs(roof.z - at.z) > 300 || fabs(roof.y - at.y) > 500)
            {
                // bounds that are not where the building is
                roof.x = at.x;
                roof.y = at.y + 30.0f;
                roof.z = at.z;
            }
            return roof;
        }

        void placeBadges()
        {
            const MyGUI::IntSize view = MyGUI::RenderManager::getInstance().getViewSize();
            for (size_t i = 0; i < g_mode.badges.size(); ++i)
            {
                Building* b = g_mode.badges[i].getBuilding();
                float x = 0, y = 0;
                const bool seen = b && g_projection->worldToScreenPX(top(b), x, y) && x >= 0 && y >= 0
                    && x < view.width && y < view.height;
                if (seen)
                    g_mode.pool[i]->setPosition((int)x - BADGE_W / 2, (int)y - BADGE_H / 2);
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
                tip->createWidget<MyGUI::TextBox>("Kenshi_TextboxStandardText", MyGUI::IntCoord(8, 6, 400, 200),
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
                box->setSize(400, 200);
                box->setCaption(text);
                const MyGUI::IntSize size = box->getTextSize();
                box->setSize(size.width + 4, size.height + 2);
                tip->setSize(size.width + 20, size.height + 14);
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

        void panelButton(MyGUI::Widget* panel, const char* name, const char* caption, int left, int width)
        {
            MyGUI::Button* b = panel->createWidget<MyGUI::Button>("Kenshi_Button1", MyGUI::IntCoord(left, 34, width, 24),
                                                                 MyGUI::Align::Default, name);
            b->setCaption(caption);
            b->eventMouseButtonClick += MyGUI::newDelegate(onPanel);
        }

        void buildPanel()
        {
            const MyGUI::IntSize view = MyGUI::RenderManager::getInstance().getViewSize();
            const int width = 650, height = 66;
            MyGUI::Widget* panel = MyGUI::Gui::getInstance().createWidgetT(
                "Widget", "Kenshi_FloatingPanelSkin", MyGUI::IntCoord((view.width - width) / 2, 50, width, height),
                MyGUI::Align::Default, "Popup", PANEL);
            MyGUI::TextBox* title = panel->createWidget<MyGUI::TextBox>(
                "Kenshi_TextboxStandardText", MyGUI::IntCoord(10, 6, width - 20, 22), MyGUI::Align::Default, TITLE);
            title->setTextAlign(MyGUI::Align::Center);
            panelButton(panel, TAKE_BUTTON, "Take from", 10, 100);
            panelButton(panel, STORE_BUTTON, "Store in", 115, 90);
            panelButton(panel, ALL_BUTTON, "Apply to all jobs with this resource", 215, 290);
            panelButton(panel, CLEAR_BUTTON, "Clear", 515, 60);
            panelButton(panel, DONE_BUTTON, "Done", 580, 60);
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
            MyGUI::Button* button = parent->createWidget<MyGUI::Button>(
                "Kenshi_Button1", MyGUI::IntCoord(cross.left - cross.width - 1, cross.top, cross.width, cross.height),
                MyGUI::Align::Right | MyGUI::Align::VStretch, ROW);
            button->setCaption("I/O");
            button->eventMouseButtonClick += MyGUI::newDelegate(onRow);
            if (cell->orderText && cell->orderText->getParent() == parent)
                button->setUserString("gap", number(cross.left - cell->orderText->getCoord().right()));
            button->setVisible(false);
            return button;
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
                button->setCaption(marked ? "#ffcc33I/O" : "I/O");
            }
            // Take the room from the job's text, and give it back when there is no button.
            MyGUI::TextBox* text = cell->orderText;
            const std::string& gap = button->getUserString("gap");
            if (text && text->getParent() == button->getParent() && !gap.empty())
            {
                const int right = show ? button->getLeft() - 2 : cell->removeButton->getLeft() - atoi(gap.c_str());
                text->setSize(right - text->getLeft(), text->getHeight());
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

        // ---- the frame ----

        void tick()
        {
            const ULONGLONG now = GetTickCount64();
            const bool loading = ou->isLoadingFromASaveGame();
            if (!loading && now - g_upkept >= 1000)
            {
                g_upkept = now;
                upkeep(now);
            }
            if (!g_mode.active)
                return;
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
            if (now - g_mode.listed >= 1000)
                relist(hero, job);
            placeBadges();
            showTip(job);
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

        // In selection mode a click on a building with a badge (either button) marks it instead.
        bool clickedBadged(RootObject* object)
        {
            try
            {
                for (size_t i = 0; g_mode.active && object && i < g_mode.badges.size(); ++i)
                {
                    Building* b = g_mode.badges[i].getBuilding();
                    if (b && static_cast<RootObject*>(b) == object)
                    {
                        toggleBadge(i);
                        return true;
                    }
                }
            }
            catch (...) { fail("click"); }
            return false;
        }

        void h_select(PlayerInterface* self, RootObject* object, bool modifier)
        {
            if (!clickedBadged(object))
                o_select(self, object, modifier);
        }

        bool h_order(PlayerInterface* self, Building* building, const Ogre::Vector3& position, bool interiors)
        {
            if (clickedBadged(building))
                return true;
            return o_order(self, building, position, interiors);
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
            return memcmp(at, head, sizeof head) == 0 ? reinterpret_cast<intptr_t>(at) : 0;
        }
    }

    void closeSelection()
    {
        try
        {
            close();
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
        install(report, "selectObject", &PlayerInterface::selectObject, &h_select, &o_select);
        install(report, "buildingSelected", &PlayerInterface::buildingSelected, &h_order, &o_order);
        const intptr_t esc = findEsc();
        g_escHooked = installAt(report, "escMenu", esc, (void*)&h_esc, (void**)&o_esc);
    }
}
