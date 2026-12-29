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

#ifndef EDITOR_ENTITY_TEMPLATES_H_
#define EDITOR_ENTITY_TEMPLATES_H_

#include <cstdint>
#include <vector>

namespace rs_win_editor {

enum class EntityKind {
    Actor,
    Vehicle,
    Static,
    Weapon
};

//! Type of the template that places a whole train
inline constexpr int kFullTrainType = 0xFE;

//! Something that can be placed on the map
struct EntityTemplate {
    EntityKind kind;
    const char *name;
    //! For the places where the name is too long
    const char *shortLabel;
    //! Type of ped, vehicle, static or weapon
    int typeId;
    uint16_t baseAnim;
    int defaultHealth;
};

//! Returns the templates of a kind, in the order of the palette. They are never destroyed.
const std::vector<EntityTemplate> &entityTemplates(EntityKind kind);

//! Returns true for the statics that look the same in all directions
bool isFixedDirectionStatic(uint8_t subType, uint16_t baseAnim);

} // namespace rs_win_editor

#endif // EDITOR_ENTITY_TEMPLATES_H_
