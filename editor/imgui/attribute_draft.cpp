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

#include "attribute_draft.h"

#include <algorithm>

namespace rs_imgui_editor {

void AttributeDraft::open(rs_knl::ShootableMapObject *pEntity) {
    pEntity_ = pEntity;
    fields_ = pEntity ? rs_win_editor::attributeFields(*pEntity) : rs_win_editor::AttributeFields{};
    original_ = pEntity ? rs_win_editor::readAttributes(*pEntity) : rs_win_editor::EntityAttributes{};
    attributes_ = original_;
}

void AttributeDraft::update(rs_knl::Mission *pMission) {
    if (!pEntity_) return;
    if (!pMission || !rs_win_editor::isInMission(*pMission, pEntity_)) {
        open(nullptr);
    } else if (rs_win_editor::readAttributes(*pEntity_) != original_) {
        open(pEntity_);
    } else {
        // They also depend on the route of a character
        fields_ = rs_win_editor::attributeFields(*pEntity_);
        // The history may remove, then delete, the character chosen as the driver
        if (attributes_.pDriver && !rs_win_editor::isInMission(*pMission, attributes_.pDriver)) {
            attributes_.pDriver = original_.pDriver;
            attributes_.driverChoice = original_.driverChoice;
        }
    }
}

void AttributeDraft::setWeapon(rs_knl::Weapon::WeaponType type, bool isPresent) {
    rs_win_editor::setWeapon(attributes_, type, isPresent);
    // Some characters have the same weapon twice
    const auto numWeapons = [type](const rs_win_editor::EntityAttributes &attributes) {
        return std::count(attributes.weapons.begin(), attributes.weapons.end(), type);
    };
    while (isPresent && numWeapons(attributes_) < numWeapons(original_)) attributes_.weapons.push_back(type);
    // A weapon removed by mistake and added again is not a change, although it is now the last one
    const auto &weapons = attributes_.weapons;
    if (std::is_permutation(weapons.begin(), weapons.end(), original_.weapons.begin(), original_.weapons.end())) {
        attributes_.weapons = original_.weapons;
    }
}

} // namespace rs_imgui_editor
