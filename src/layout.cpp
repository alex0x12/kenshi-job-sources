// Job Sources. SPDX-License-Identifier: GPL-3.0-only
#include "layout.h"

#include <algorithm>

namespace js
{
    namespace
    {
        const int SIDE = 10; // inside the panel, left and right
        const int TOP = 6, BOTTOM = 8;
        const int GAP = 5;

        int within(int value, int low, int high) { return std::max(low, std::min(value, high)); }

        bool overlap(const Box& a, const Box& b)
        {
            return a.left < b.left + b.width && b.left < a.left + a.width && a.top < b.top + b.height
                && b.top < a.top + a.height;
        }
    }

    PanelLayout layoutPanel(const Size& title, const std::vector<Size>& buttons, int screenWidth)
    {
        PanelLayout out;
        out.buttons.resize(buttons.size());

        const int room = screenWidth - 2 * SIDE;
        int tall = 0, inner = title.width;
        std::vector<size_t> starts; // the first button of each row
        std::vector<int> widths;
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            tall = std::max(tall, buttons[i].height);
            if (starts.empty() || widths.back() + GAP + buttons[i].width > room)
            {
                starts.push_back(i);
                widths.push_back(buttons[i].width);
            }
            else
                widths.back() += GAP + buttons[i].width;
        }
        for (size_t row = 0; row < widths.size(); ++row)
            inner = std::max(inner, widths[row]);
        inner = std::min(inner, std::max(room, 0));

        out.panel.width = inner + 2 * SIDE;
        out.title = Box(SIDE, TOP, inner, title.height);
        int y = TOP + title.height + GAP;
        for (size_t row = 0; row < starts.size(); ++row)
        {
            const size_t end = row + 1 < starts.size() ? starts[row + 1] : buttons.size();
            int x = SIDE + std::max(0, (inner - widths[row]) / 2);
            for (size_t i = starts[row]; i < end; ++i)
            {
                out.buttons[i] = Box(x, y, buttons[i].width, buttons[i].height);
                x += buttons[i].width + GAP;
            }
            y += tall + GAP;
        }
        out.panel.height = y - GAP + BOTTOM;
        return out;
    }

    Box around(const std::vector<Point>& points, const Size& least)
    {
        if (points.empty())
            return Box();
        int left = points[0].x, right = left, top = points[0].y, bottom = top;
        for (size_t i = 1; i < points.size(); ++i)
        {
            left = std::min(left, points[i].x);
            right = std::max(right, points[i].x);
            top = std::min(top, points[i].y);
            bottom = std::max(bottom, points[i].y);
        }
        Box box(left, top, right - left, bottom - top);
        if (box.width < least.width)
        {
            box.left -= (least.width - box.width) / 2;
            box.width = least.width;
        }
        if (box.height < least.height)
        {
            box.top -= (least.height - box.height) / 2;
            box.height = least.height;
        }
        return box;
    }

    Box captionAbove(const Box& frame, const Size& caption, const Size& screen, const std::vector<Box>& badges)
    {
        Box out(within(frame.left + frame.width / 2 - caption.width / 2, 0, screen.width - caption.width),
                within(frame.top - caption.height - 2, 0, screen.height - caption.height), caption.width,
                caption.height);
        // Each step leaves one badge behind: up over it, or under it when the screen ends there.
        for (size_t step = 0; step <= badges.size(); ++step)
        {
            size_t i = 0;
            while (i < badges.size() && !overlap(out, badges[i]))
                ++i;
            if (i == badges.size())
                break;
            const int over = badges[i].top - caption.height - 1;
            out.top = over >= 0 ? over : badges[i].top + badges[i].height + 1;
        }
        return out;
    }

    std::vector<Box> frameSides(const Box& frame, int thickness)
    {
        std::vector<Box> sides;
        sides.push_back(Box(frame.left, frame.top, frame.width, thickness));
        sides.push_back(Box(frame.left, frame.top + frame.height - thickness, frame.width, thickness));
        sides.push_back(Box(frame.left, frame.top, thickness, frame.height));
        sides.push_back(Box(frame.left + frame.width - thickness, frame.top, thickness, frame.height));
        return sides;
    }

    int rowEnd(int left, int gap, int crossLeft, int buttonLeft, bool button)
    {
        const int own = crossLeft - gap; // as the row's layout made it
        if (!button || own <= buttonLeft || left >= buttonLeft)
            return own;
        // Flush against the button what reached under the cross, a hair short of it what stopped before.
        return std::max(left, buttonLeft - std::max(0, std::min(gap, 2)));
    }
}
