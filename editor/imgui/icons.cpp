/*
 *  ReSyndicated - a modernized game engine and full map/mission editor for the
 *  classic Bullfrog game, Syndicate. ReSyndicated is forked off the open source
 *  project, FreeSynd.
 *
 *   Copyright (C) 2026  mork009 <mork009resynd@gmail.com>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "icons.h"

#include <algorithm>
#include <initializer_list>

namespace rs_imgui_editor {

namespace {

constexpr float kPi = 3.14159265f;

//! Draws on a grid of 16 x 16, whatever the size of the icon
class Pen {
public:
    Pen(ImDrawList &drawList, const ImVec2 &position, float size, ImU32 color)
        : drawList_(drawList), position_(position), unit_(size / 16.0f), color_(color) {}

    void line(std::initializer_list<ImVec2> points, bool isClosed = false) {
        for (const ImVec2 &p : points) drawList_.PathLineTo(at(p));
        drawList_.PathStroke(color_, thickness(), isClosed ? ImDrawFlags_Closed : ImDrawFlags_None);
    }
    //! Only for a convex shape, in clockwise order
    void fill(std::initializer_list<ImVec2> points) {
        for (const ImVec2 &p : points) drawList_.PathLineTo(at(p));
        drawList_.PathFillConvex(color_);
    }
    void arc(const ImVec2 &center, float radius, float from, float to) {
        drawList_.PathArcTo(at(center), radius * unit_, from * kPi, to * kPi);
        drawList_.PathStroke(color_, thickness());
    }
    void circle(const ImVec2 &center, float radius) { drawList_.AddCircle(at(center), radius * unit_, color_, 0, thickness()); }

private:
    ImVec2 at(const ImVec2 &p) const { return ImVec2(position_.x + p.x * unit_, position_.y + p.y * unit_); }
    float thickness() const { return std::max(1.4f * unit_, 1.0f); }

    ImDrawList &drawList_;
    ImVec2 position_;
    float unit_;
    ImU32 color_;
};

} // namespace

void drawIcon(ImDrawList &drawList, Icon icon, const ImVec2 &position, float size, ImU32 color) {
    Pen pen(drawList, position, size, color);
    switch (icon) {
    case Icon::Open:
        pen.line({ { 2, 13 }, { 2, 3 }, { 6, 3 }, { 8, 5 }, { 14, 5 }, { 14, 13 } }, true);
        break;
    case Icon::Save:
        pen.line({ { 2, 2 }, { 11, 2 }, { 14, 5 }, { 14, 14 }, { 2, 14 } }, true);
        pen.line({ { 5, 2 }, { 5, 6 }, { 10, 6 }, { 10, 2 } });
        pen.line({ { 5, 14 }, { 5, 10 }, { 11, 10 }, { 11, 14 } });
        break;
    case Icon::Undo:
        pen.line({ { 6, 2 }, { 2.5f, 5.5f }, { 6, 9 } });
        pen.line({ { 2.5f, 5.5f }, { 9.5f, 5.5f } });
        pen.arc({ 9.5f, 9.5f }, 4.0f, -0.5f, 0.5f);
        pen.line({ { 9.5f, 13.5f }, { 6, 13.5f } });
        break;
    case Icon::Redo:
        pen.line({ { 10, 2 }, { 13.5f, 5.5f }, { 10, 9 } });
        pen.line({ { 13.5f, 5.5f }, { 6.5f, 5.5f } });
        pen.arc({ 6.5f, 9.5f }, 4.0f, 0.5f, 1.5f);
        pen.line({ { 6.5f, 13.5f }, { 10, 13.5f } });
        break;
    case Icon::Entity:
        pen.line({ { 3, 2 }, { 13, 8 }, { 8.5f, 9 }, { 6.5f, 13.5f } }, true);
        break;
    case Icon::Tile:
        pen.line({ { 8, 4 }, { 15, 8 }, { 8, 12 }, { 1, 8 } }, true);
        break;
    case Icon::Pencil:
        pen.line({ { 2, 14 }, { 3, 10 }, { 11, 2 }, { 14, 5 }, { 6, 13 } }, true);
        pen.line({ { 9, 4 }, { 12, 7 } });
        break;
    case Icon::BoxFill:
        pen.line({ { 2, 2 }, { 14, 2 }, { 14, 14 }, { 2, 14 } }, true);
        pen.fill({ { 5, 5 }, { 11, 5 }, { 11, 11 }, { 5, 11 } });
        break;
    case Icon::Place:
        pen.circle({ 6, 4.5f }, 2.5f);
        pen.line({ { 1.5f, 14 }, { 1.5f, 11 }, { 3.5f, 9 }, { 8, 9 } });
        pen.line({ { 12, 8 }, { 12, 14 } });
        pen.line({ { 9, 11 }, { 15, 11 } });
        break;
    case Icon::Slice:
        pen.line({ { 8, 2 }, { 14, 5 }, { 8, 8 }, { 2, 5 } }, true);
        pen.line({ { 2, 8 }, { 8, 11 }, { 14, 8 } });
        pen.line({ { 2, 11 }, { 8, 14 }, { 14, 11 } });
        break;
    case Icon::Center:
        pen.circle({ 8, 8 }, 4.5f);
        pen.line({ { 8, 1 }, { 8, 5 } });
        pen.line({ { 8, 11 }, { 8, 15 } });
        pen.line({ { 1, 8 }, { 5, 8 } });
        pen.line({ { 11, 8 }, { 15, 8 } });
        break;
    case Icon::ZoomIn:
        pen.line({ { 8, 3.5f }, { 8, 12.5f } });
        [[fallthrough]];
    case Icon::ZoomOut:
        pen.line({ { 3.5f, 8 }, { 12.5f, 8 } });
        break;
    case Icon::Play:
        pen.fill({ { 4, 2 }, { 14, 8 }, { 4, 14 } });
        break;
    }
}

} // namespace rs_imgui_editor
