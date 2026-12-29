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

#ifndef EDITOR_ENTITY_PLACEMENT_H_
#define EDITOR_ENTITY_PLACEMENT_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "editor_commands.h"
#include "entity_templates.h"

namespace rs_win_editor {

//! What to place on the map, and how
struct EntityPlacement {
    const EntityTemplate *pTemplate = nullptr;
    //! One of the values of placementOrientations()
    uint8_t orientation = 0;
    //! Only for the agents: one of the player, or one of a rival faction (1 to 7)
    bool isPlayerAgent = false;
    int factionId = 1;
    //! Only for the vehicles that canHaveDriver(): the driver to create, or null
    const EntityTemplate *pDriver = nullptr;
};

struct OrientationChoice {
    const char *label;
    uint8_t value;
};

//! Returns the directions that a template can face, or nothing if it has only one
std::vector<OrientationChoice> placementOrientations(const EntityTemplate &entity);

bool isAgent(const EntityTemplate &entity);
bool canHaveDriver(const EntityTemplate &entity);

//! Returns the animation that shows the entity before it is placed
uint16_t placementAnimation(const EntityPlacement &placement);

//! Returns true if an entity can be there. The position is stored in 8 bits, but a map can be bigger.
bool isEntityPosition(const rs_knl::Map &map, int tx, int ty);

//! Return true if the tables of the mission file have room for one more character, or for some weapons
bool isRoomForPed(rs_knl::Mission &mission);
bool isRoomForWeapons(rs_knl::Mission &mission, size_t count);

//! Returns the reason why the entity can not be placed there, or an empty string.
//! A mission file only has room for a limited number of entities.
std::string checkPlacement(rs_knl::Mission &mission, const EntityPlacement &placement, const rs_knl::TilePoint &position);

//! Places the entity in one step of the history, and returns it. If it is not possible, returns
//! null and gives the reason.
rs_knl::ShootableMapObject *placeEntity(EditorCommandStack &commands, rs_knl::Mission &mission,
                                        const EntityPlacement &placement, const rs_knl::TilePoint &position,
                                        std::string &problem);

} // namespace rs_win_editor

#endif // EDITOR_ENTITY_PLACEMENT_H_
