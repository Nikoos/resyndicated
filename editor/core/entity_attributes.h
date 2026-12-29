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

#ifndef EDITOR_ENTITY_ATTRIBUTES_H_
#define EDITOR_ENTITY_ATTRIBUTES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "editor_commands.h"
#include "entity_placement.h"

namespace rs_win_editor {

//! What can be changed on an entity that is already on the map
using EntityAttributes = ModifyEntityAttributesCommand::Attrs;

inline constexpr int kMinHealth = 1;
//! The game does not keep a higher value
inline constexpr int kMaxHealth = 255;
//! The health of a character who is dead, or of a vehicle which is destroyed, from the start
inline constexpr int kNoHealth = -1;

//! The attributes which have a meaning for an entity, and are saved in the mission file
struct AttributeFields {
    bool health = false;
    //! Walking or waiting. A route decides for the characters who have one.
    bool movement = false;
    bool faction = false;
    bool weapons = false;
    //! Adrenaline, intelligence and perception
    bool ipa = false;
    bool driver = false;
    //! Empty if the entity has only one direction
    std::vector<OrientationChoice> directions;

    bool isEmpty() const { return !health && !movement && !faction && !weapons && !ipa && !driver && directions.empty(); }
};

//! Returns true if the object is on the map. It may be a pointer to an object which does not exist any more.
bool isInMission(rs_knl::Mission &mission, const rs_knl::MapObject *pObject);

AttributeFields attributeFields(rs_knl::ShootableMapObject &entity);
EntityAttributes readAttributes(rs_knl::ShootableMapObject &entity);

//! Returns the index of the choice that shows the same picture as a direction.
//! The original missions also have directions between two choices.
size_t findDirection(const std::vector<OrientationChoice> &choices, const rs_knl::ShootableMapObject &entity, uint8_t direction);

//! The health to give when the entity is neither dead nor destroyed any more
int livingHealth(rs_knl::ShootableMapObject &entity);

bool isWalking(const EntityAttributes &attributes);
void setWalking(EntityAttributes &attributes, bool isWalking);

bool hasWeapon(const EntityAttributes &attributes, rs_knl::Weapon::WeaponType type);
//! Adds one weapon, or removes all the ones of this type
void setWeapon(EntityAttributes &attributes, rs_knl::Weapon::WeaponType type, bool isPresent);

//! Returns the characters who can drive the vehicle, with its current driver
std::vector<rs_knl::PedInstance *> driverChoices(rs_knl::Mission &mission, rs_knl::Vehicle &vehicle);

//! Returns the reason why the entity can not have these attributes, or an empty string
std::string checkAttributes(rs_knl::Mission &mission, rs_knl::ShootableMapObject &entity, const EntityAttributes &attributes);

//! Changes the entity in one step of the history, or does nothing if the attributes are the same.
//! Returns false and gives the reason if it is not possible.
bool applyAttributes(EditorCommandStack &commands, rs_knl::Mission &mission, rs_knl::ShootableMapObject &entity,
                     const EntityAttributes &attributes, std::string &problem);

} // namespace rs_win_editor

#endif // EDITOR_ENTITY_ATTRIBUTES_H_
