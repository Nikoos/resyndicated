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

#include "entity_attributes.h"

#include <algorithm>
#include <format>
#include <memory>

#include "rs-kernel/mgr/pedmanager.h"
#include "rs-kernel/mgr/vehiclemanager.h"
#include "rs-kernel/model/leveldata.h"
#include "rs-utils/io/file.h"

namespace rs_win_editor {

using rs_knl::PedInstance;
using rs_knl::Static;
using rs_knl::Vehicle;
using rs_knl::Weapon;

namespace {

constexpr int kMaxFactionAgents = 8;

bool isRivalAgent(PedInstance &ped) {
    return ped.type() == PedInstance::kPedTypeAgent && !ped.isOurAgent();
}

//! The train cars follow the engine, which has the driver
bool canHaveDriver(Vehicle &vehicle) {
    return vehicle.getType() != Vehicle::kVehicleTypeTrainBody;
}

EntityTemplate templateOf(EntityKind kind, int typeId, uint16_t baseAnim) {
    return { kind, "", "", typeId, baseAnim, 0 };
}

size_t countWeapons(const std::vector<Weapon::WeaponType> &weapons, Weapon::WeaponType type) {
    return static_cast<size_t>(std::count(weapons.begin(), weapons.end(), type));
}

std::string checkWeapons(rs_knl::Mission &mission, const std::vector<Weapon::WeaponType> &oldWeapons,
                         const std::vector<Weapon::WeaponType> &weapons) {
    if (weapons.size() > rs_knl::WeaponHolder::kMaxHoldedWeapons) {
        return std::format("A character can not have more than {} weapons.", rs_knl::WeaponHolder::kMaxHoldedWeapons);
    }
    if (weapons.size() > oldWeapons.size() && !isRoomForWeapons(mission, weapons.size() - oldWeapons.size())) {
        return "There are already too many weapons in the mission, with the ones on the ground.";
    }
    for (const Weapon::WeaponType type : weapons) {
        if (Weapon::isAmericanRevoltOnly(type) && countWeapons(weapons, type) > countWeapons(oldWeapons, type) &&
            !rs_utl::File::hasAmericanRevoltData()) {
            return "This weapon needs the data of American Revolt.";
        }
    }
    return {};
}

std::string checkDriver(rs_knl::Mission &mission, Vehicle &vehicle, const EntityAttributes &attributes) {
    // When the mission is opened, the first character found in a car becomes its driver
    for (const PedInstance *pPed : vehicle.passengers()) {
        if (pPed != vehicle.getDriver()) return "The driver can not change: there are other characters in the vehicle.";
    }
    if (attributes.driverChoice == ModifyEntityAttributesCommand::kNewDriver) {
        return isRoomForPed(mission) ? "" : "There is no room for the driver: the mission has too many characters.";
    }
    if (!attributes.pDriver) return {};
    const std::vector<PedInstance *> choices = driverChoices(mission, vehicle);
    if (std::find(choices.begin(), choices.end(), attributes.pDriver) == choices.end()) {
        return "This character can not drive the vehicle.";
    }
    return {};
}

} // namespace

bool isInMission(rs_knl::Mission &mission, const rs_knl::MapObject *pObject) {
    // Only compares the pointers
    auto contains = [pObject](size_t count, auto get) {
        for (size_t i = 0; i < count; ++i) {
            if (get(i) == pObject) return true;
        }
        return false;
    };
    return contains(mission.numPeds(), [&](size_t i) { return mission.ped(i); }) ||
           contains(mission.numVehicles(), [&](size_t i) { return mission.vehicle(i); }) ||
           contains(mission.numStatics(), [&](size_t i) { return mission.statics(i); }) ||
           contains(mission.numWeaponsOnGround(), [&](size_t i) { return mission.weaponOnGround(i); });
}

AttributeFields attributeFields(rs_knl::ShootableMapObject &entity) {
    AttributeFields fields;
    if (auto *pPed = dynamic_cast<PedInstance *>(&entity)) {
        const PedInstance::PedType type = pPed->type();
        const bool isAgent = type == PedInstance::kPedTypeAgent;
        // The mission only holds the position and the direction of the player's agents
        fields.health = !pPed->isOurAgent();
        fields.faction = isRivalAgent(*pPed);
        fields.movement = !isAgent && pPed->scriptSteps().empty() && !pPed->inVehicle();
        fields.ipa = !isAgent;
        // The weapons of the agents come from the equipment of the player or from the properties of their faction
        fields.weapons = type == PedInstance::kPedTypePolice || type == PedInstance::kPedTypeGuard ||
                         type == PedInstance::kPedTypeCriminal;
        fields.directions = placementOrientations(templateOf(EntityKind::Actor, type, 0));
    } else if (auto *pVehicle = dynamic_cast<Vehicle *>(&entity)) {
        // This type is always a wreck
        fields.health = pVehicle->getType() != Vehicle::kVehicleTypeLargeArmoredDamaged;
        fields.driver = canHaveDriver(*pVehicle);
        fields.directions = placementOrientations(templateOf(EntityKind::Vehicle, pVehicle->getType(), 0));
        if (pVehicle->getType() == Vehicle::kVehicleTypeTrainBody) {
            // Both ends of a train car are the same
            fields.directions = { { "South-West / North-East", 0 }, { "South-East / North-West", 64 } };
        }
    } else if (auto *pStatic = dynamic_cast<Static *>(&entity)) {
        // Their health is not saved
        fields.directions = placementOrientations(templateOf(EntityKind::Static, pStatic->subType(), pStatic->baseAnim()));
    }
    return fields;
}

EntityAttributes readAttributes(rs_knl::ShootableMapObject &entity) {
    EntityAttributes attributes;
    attributes.health = entity.health();
    if (auto *pPed = dynamic_cast<PedInstance *>(&entity)) {
        attributes.direction = static_cast<uint8_t>(pPed->direction());
        attributes.movementMode = pPed->initialLevelState();
        attributes.ipaAdrenaline = pPed->ipaPresetLock(IPAStim::Adrenaline);
        attributes.ipaIntelligence = pPed->ipaPresetLock(IPAStim::Intelligence);
        attributes.ipaPerception = pPed->ipaPresetLock(IPAStim::Perception);
        if (isRivalAgent(*pPed)) attributes.factionId = pPed->factionId();
        for (size_t i = 0; i < pPed->numWeapons(); ++i) attributes.weapons.push_back(pPed->weapon(i)->type());
    } else if (auto *pVehicle = dynamic_cast<Vehicle *>(&entity)) {
        attributes.direction = static_cast<uint8_t>(pVehicle->direction());
        attributes.pDriver = pVehicle->getDriver();
        attributes.driverChoice = attributes.pDriver ? ModifyEntityAttributesCommand::kExistingDriver
                                                     : ModifyEntityAttributesCommand::kNoDriver;
    } else if (auto *pStatic = dynamic_cast<Static *>(&entity)) {
        attributes.direction = static_cast<uint8_t>(pStatic->orientation());
    }
    return attributes;
}

size_t findDirection(const std::vector<OrientationChoice> &choices, const rs_knl::ShootableMapObject &entity, uint8_t direction) {
    if (choices.empty()) return 0;
    if (dynamic_cast<const Static *>(&entity)) {
        const auto it = std::find_if(choices.begin(), choices.end(),
                                     [direction](const OrientationChoice &choice) { return choice.value == direction; });
        return it != choices.end() ? static_cast<size_t>(it - choices.begin()) : 0;
    }
    // The choices are turns of the same angle, starting at 0
    const size_t step = choices.size() > 1 ? choices[1].value : 256;
    return (direction + step / 2) / step % choices.size();
}

int livingHealth(rs_knl::ShootableMapObject &entity) {
    int health = entity.health() > 0 ? entity.health() : entity.startHealth();
    if (health <= 0) {
        if (auto *pPed = dynamic_cast<PedInstance *>(&entity)) {
            health = rs_knl::PedManager::getStats(pPed->type(), isRivalAgent(*pPed)).health;
        } else if (auto *pVehicle = dynamic_cast<Vehicle *>(&entity)) {
            health = rs_knl::VehicleManager::getStats(pVehicle->getType()).health;
        }
    }
    return std::clamp(health, kMinHealth, kMaxHealth);
}

bool isWalking(const EntityAttributes &attributes) {
    return (attributes.movementMode & LevelData::kPeopleStateWalking) != 0;
}

void setWalking(EntityAttributes &attributes, bool isWalking) {
    attributes.movementMode = isWalking ? LevelData::kPeopleStateWalking : 0;
}

bool hasWeapon(const EntityAttributes &attributes, Weapon::WeaponType type) {
    return countWeapons(attributes.weapons, type) > 0;
}

void setWeapon(EntityAttributes &attributes, Weapon::WeaponType type, bool isPresent) {
    if (!isPresent) {
        std::erase(attributes.weapons, type);
    } else if (!hasWeapon(attributes, type)) {
        attributes.weapons.push_back(type);
    }
}

std::vector<PedInstance *> driverChoices(rs_knl::Mission &mission, Vehicle &vehicle) {
    std::vector<PedInstance *> choices;
    for (size_t i = 0; i < mission.numPeds(); ++i) {
        PedInstance *pPed = mission.ped(i);
        if (!pPed) continue;
        // The agents belong to a squad
        const bool isFree = pPed->type() != PedInstance::kPedTypeAgent && pPed->isAlive() && !pPed->inVehicle();
        if (isFree || pPed == vehicle.getDriver()) choices.push_back(pPed);
    }
    return choices;
}

std::string checkAttributes(rs_knl::Mission &mission, rs_knl::ShootableMapObject &entity, const EntityAttributes &attributes) {
    if (!isInMission(mission, &entity)) return "This entity is not in the mission any more.";

    const AttributeFields fields = attributeFields(entity);
    const EntityAttributes current = readAttributes(entity);
    if (fields.health && attributes.health != current.health && attributes.health != kNoHealth &&
        (attributes.health < kMinHealth || attributes.health > kMaxHealth)) {
        return std::format("The health must be between {} and {}.", kMinHealth, kMaxHealth);
    }
    if (fields.faction && attributes.factionId != current.factionId) {
        if (attributes.factionId < 1 || attributes.factionId > 7) return "This faction does not exist.";
        if (mission.countFactionAgents(attributes.factionId, dynamic_cast<PedInstance *>(&entity)) >= kMaxFactionAgents) {
            return std::format("Faction {} already has {} agents.", attributes.factionId, kMaxFactionAgents);
        }
    }
    if (fields.weapons && attributes.weapons != current.weapons) {
        if (std::string problem = checkWeapons(mission, current.weapons, attributes.weapons); !problem.empty()) return problem;
    }
    if (fields.driver && (attributes.pDriver != current.pDriver || attributes.driverChoice != current.driverChoice)) {
        return checkDriver(mission, dynamic_cast<Vehicle &>(entity), attributes);
    }
    return {};
}

bool applyAttributes(EditorCommandStack &commands, rs_knl::Mission &mission, rs_knl::ShootableMapObject &entity,
                     const EntityAttributes &attributes, std::string &problem) {
    problem = checkAttributes(mission, entity, attributes);
    if (!problem.empty()) return false;

    // What the entity does not have must stay the same
    const AttributeFields fields = attributeFields(entity);
    const EntityAttributes current = readAttributes(entity);
    EntityAttributes changed = current;
    if (fields.health) changed.health = attributes.health;
    if (!fields.directions.empty()) changed.direction = attributes.direction;
    if (fields.movement) changed.movementMode = attributes.movementMode;
    if (fields.faction) changed.factionId = attributes.factionId;
    if (fields.weapons) changed.weapons = attributes.weapons;
    if (fields.ipa) {
        changed.ipaAdrenaline = attributes.ipaAdrenaline;
        changed.ipaIntelligence = attributes.ipaIntelligence;
        changed.ipaPerception = attributes.ipaPerception;
    }
    if (fields.driver) {
        changed.pDriver = attributes.pDriver;
        changed.driverChoice = attributes.driverChoice;
    }
    // This state also means that the character is dead, whatever the health
    if (changed.health > 0 && (changed.movementMode & ~LevelData::kPeopleStateWalking) != 0 && current.health <= 0) {
        setWalking(changed, isWalking(changed));
    }
    if (changed == current) return true;

    if (!commands.pushAndExecute(std::make_unique<ModifyEntityAttributesCommand>(&mission, &entity, current, changed))) {
        problem = "The attributes could not be changed: there is no room left in the mission.";
        return false;
    }
    return true;
}

} // namespace rs_win_editor
