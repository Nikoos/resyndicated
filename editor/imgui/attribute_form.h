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

#ifndef EDITOR_IMGUI_ATTRIBUTE_FORM_H_
#define EDITOR_IMGUI_ATTRIBUTE_FORM_H_

#include "attribute_draft.h"

namespace rs_imgui_editor {

//! The first one is the player
inline constexpr const char *kFactions[] = {
    "Player", "1 - Blue", "2 - Orange", "3 - Yellow A", "4 - Yellow B", "5 - Purple", "6 - Grey", "7 - Cyan"
};

const char *describePed(const rs_knl::PedInstance &ped);

//! Shows the fields of the draft, for the entity that it describes
//! \param hasAmericanRevolt some weapons only exist in this expansion
void showAttributeForm(AttributeDraft &draft, rs_knl::Mission &mission, bool hasAmericanRevolt);

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_ATTRIBUTE_FORM_H_
