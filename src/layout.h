// Job Sources. SPDX-License-Identifier: GPL-3.0-only
// Screen geometry of the panel, the frame and its caption. Pixels; no calls into the game or MyGUI.
#pragma once

#include <vector>

namespace js
{
    struct Point
    {
        int x, y;
        Point(int px = 0, int py = 0) : x(px), y(py) {}
    };
    struct Size
    {
        int width, height;
        Size(int w = 0, int h = 0) : width(w), height(h) {}
    };
    struct Box
    {
        int left, top, width, height;
        Box(int l = 0, int t = 0, int w = 0, int h = 0) : left(l), top(t), width(w), height(h) {}
    };

    struct PanelLayout
    {
        Size panel;
        Box title;
        std::vector<Box> buttons; // in the order given
    };
    // The title over a row of buttons; further rows when the screen is too narrow for one.
    PanelLayout layoutPanel(const Size& title, const std::vector<Size>& buttons, int screenWidth);

    // The box around the points, widened about its centre to at least `least`.
    Box around(const std::vector<Point>& points, const Size& least);
    // The caption of a frame: centred above it, kept on the screen and off the badges.
    Box captionAbove(const Box& frame, const Size& caption, const Size& screen, const std::vector<Box>& badges);
    // Top, bottom, left and right side of a frame.
    std::vector<Box> frameSides(const Box& frame, int thickness);
    // Where a neighbour of the cross ends in a job row, its left edge staying. `gap`: what the row's layout left
    // between it and the cross, negative when it reaches under the cross. `button`: the row shows ours.
    int rowEnd(int left, int gap, int crossLeft, int buttonLeft, bool button);
}
