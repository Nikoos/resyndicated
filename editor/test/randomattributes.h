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

#ifndef EDITOR_TEST_RANDOM_ATTRIBUTES_H_
#define EDITOR_TEST_RANDOM_ATTRIBUTES_H_

#include <random>

#include "entity_attributes.h"

//! Changes at random some of the attributes of an entity, like the user does with the form of the editor
inline rs_win_editor::EntityAttributes randomAttributes(rs_knl::Mission &mission, rs_knl::ShootableMapObject &entity,
                                                        std::mt19937 &random) {
    using namespace rs_win_editor;
    auto pick = [&random](size_t count) { return static_cast<size_t>(random() % count); };
    constexpr uint8_t kIpa[] = { 0x00, 0x32, 0x50, 0x6E };
    const AttributeFields fields = attributeFields(entity);
    EntityAttributes attributes = readAttributes(entity);
    if (!fields.directions.empty() && pick(2) == 0) attributes.direction = fields.directions[pick(fields.directions.size())].value;
    if (fields.health && pick(2) == 0) attributes.health = pick(3) == 0 ? kNoHealth : kMinHealth + static_cast<int>(pick(kMaxHealth));
    if (fields.movement && pick(2) == 0) setWalking(attributes, pick(2) == 0);
    if (fields.faction && pick(2) == 0) attributes.factionId = 1 + static_cast<int>(pick(7));
    if (fields.ipa) {
        if (pick(2) == 0) attributes.ipaAdrenaline = kIpa[pick(4)];
        if (pick(2) == 0) attributes.ipaIntelligence = kIpa[pick(4)];
        if (pick(2) == 0) attributes.ipaPerception = kIpa[pick(4)];
    }
    if (fields.weapons) {
        for (const EntityTemplate &weapon : entityTemplates(EntityKind::Weapon)) {
            const auto type = static_cast<rs_knl::Weapon::WeaponType>(weapon.typeId);
            if (pick(6) == 0 && !rs_knl::Weapon::isAmericanRevoltOnly(type)) setWeapon(attributes, type, !hasWeapon(attributes, type));
        }
    }
    if (fields.driver && pick(2) == 0) {
        const auto drivers = driverChoices(mission, dynamic_cast<rs_knl::Vehicle &>(entity));
        attributes.driverChoice = static_cast<int>(pick(drivers.empty() ? 2 : 3));
        attributes.pDriver = attributes.driverChoice == ModifyEntityAttributesCommand::kExistingDriver ? drivers[pick(drivers.size())] : nullptr;
    }
    return attributes;
}

#endif // EDITOR_TEST_RANDOM_ATTRIBUTES_H_
