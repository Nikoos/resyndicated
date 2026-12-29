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

#ifndef EDITOR_IMGUI_ICONS_H_
#define EDITOR_IMGUI_ICONS_H_

#include "imgui.h"

namespace rs_imgui_editor {

enum class Icon { Open, Save, Undo, Redo, Entity, Tile, Pencil, BoxFill, Place, Slice, Center, ZoomOut, ZoomIn, Play };

//! Draws an icon in a square. The icons are made of lines, so they are sharp at any size.
void drawIcon(ImDrawList &drawList, Icon icon, const ImVec2 &position, float size, ImU32 color);

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_ICONS_H_
