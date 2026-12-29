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

#ifndef EDITOR_IMGUI_THEME_H_
#define EDITOR_IMGUI_THEME_H_

#include "imgui.h"

#include "icons.h"

namespace rs_imgui_editor {

constexpr ImVec4 kErrorColor(1.00f, 0.45f, 0.45f, 1.0f);
constexpr ImVec4 kWarningColor(0.98f, 0.76f, 0.36f, 1.0f);
constexpr ImVec4 kSuccessColor(0.42f, 0.83f, 0.55f, 1.0f);

//! Sets the font, the colors and the sizes of Dear ImGui, for a scale of the desktop
void applyTheme(float scale);

//! A flat button for a toolbar. The active one shows the current tool or state.
bool iconButton(const char *id, Icon icon, const char *tooltip, bool isActive = false);

//! The main button of a dialog
bool primaryButton(const char *label);
//! The same with an icon before the text
bool primaryButton(const char *label, Icon icon);
//! The width of the button with an icon
float primaryButtonWidth(const char *label);

//! The title of a part of a panel
void showHeading(const char *text);

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_THEME_H_
