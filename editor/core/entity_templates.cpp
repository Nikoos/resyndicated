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

#include "entity_templates.h"

#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"

namespace rs_win_editor {

const std::vector<EntityTemplate> &entityTemplates(EntityKind kind) {
    static const std::vector<EntityTemplate> actors = {
        { EntityKind::Actor, "Civilian (Male)", "Civ (M)", rs_knl::PedInstance::kPedTypeCivilian, 1330, 2 },
        { EntityKind::Actor, "Civilian (Female)", "Civ (F)", rs_knl::PedInstance::kPedTypeCivilian, 626, 2 },
        { EntityKind::Actor, "Civilian (Punk)", "Civ (Punk)", rs_knl::PedInstance::kPedTypeCivilian, 1123, 2 },
        { EntityKind::Actor, "Civilian (Suit)", "Civ (Suit)", rs_knl::PedInstance::kPedTypeCivilian, 1537, 2 },
        { EntityKind::Actor, "Criminal (Punk)", "Cri (Punk)", rs_knl::PedInstance::kPedTypeCriminal, 1123, 4 },
        { EntityKind::Actor, "Criminal (Merc)", "Cri (Merc)", rs_knl::PedInstance::kPedTypeCriminal, 1330, 4 },
        { EntityKind::Actor, "Platform Guard", "Guard", rs_knl::PedInstance::kPedTypeGuard, 1744, 8 },
        { EntityKind::Actor, "Police Officer", "Police", rs_knl::PedInstance::kPedTypePolice, 833, 6 },
        { EntityKind::Actor, "Agent", "Agent", rs_knl::PedInstance::kPedTypeAgent, 1, 16 },
    };
    static const std::vector<EntityTemplate> vehicles = {
        { EntityKind::Vehicle, "Regular Car", "Car", rs_knl::Vehicle::kVehicleTypeRegularCar, 446, 30 },
        { EntityKind::Vehicle, "Armored Car", "Armored", rs_knl::Vehicle::kVehicleTypeSmallArmored, 534, 10 },
        { EntityKind::Vehicle, "Large Armored", "Lg Armor", rs_knl::Vehicle::kVehicleTypeLargeArmored, 400, 600 },
        { EntityKind::Vehicle, "Police Car", "Police", rs_knl::Vehicle::kVehicleTypePolice, 470, 120 },
        { EntityKind::Vehicle, "Firetruck", "Fire", rs_knl::Vehicle::kVehicleTypeFireFighter, 518, 40 },
        { EntityKind::Vehicle, "Ambulance", "Ambulance", rs_knl::Vehicle::kVehicleTypeMedics, 494, 115 },
        { EntityKind::Vehicle, "Train Engine", "Train H", rs_knl::Vehicle::kVehicleTypeTrainHead, 416, 100 },
        { EntityKind::Vehicle, "Train Carriage (Windows)", "Train B", rs_knl::Vehicle::kVehicleTypeTrainBody, 428, 80 },
        { EntityKind::Vehicle, "Train Carriage (Door)", "Train Door", rs_knl::Vehicle::kVehicleTypeTrainBody, 434, 80 },
        { EntityKind::Vehicle, "Train Carriage (Raised Roof)", "Train Vent", rs_knl::Vehicle::kVehicleTypeTrainBody, 440, 80 },
        { EntityKind::Vehicle, "Train (Full Group)", "Train Grp", kFullTrainType, 416, 100 },
    };
    static const std::vector<EntityTemplate> statics = {
        { EntityKind::Static, "Sliding Door (Metal)", "Door Met", 0x0C, 1077, 500 },
        { EntityKind::Static, "Sliding Door (Glass)", "Door Gls", 0x0C, 1085, 200 },
        { EntityKind::Static, "Sliding Door (Security)", "Door Sec", 0x0C, 1093, 800 },
        { EntityKind::Static, "Sliding Door (Reinforced)", "Door Rnf", 0x0C, 1101, 1000 },
        { EntityKind::Static, "Sliding Door (Hazard)", "Door Haz", 0x0C, 1109, 1200 },
        { EntityKind::Static, "Large Gate Door", "Gate", 0x26, 395, 2000 },
        { EntityKind::Static, "Window (Closed)", "Win Cls", 0x13, 550, 50 },
        { EntityKind::Static, "Window (Open)", "Win Opn", 0x12, 552, 50 },
        { EntityKind::Static, "Window (Damaged)", "Win Dmg", 0x15, 556, 50 },
        { EntityKind::Static, "Window (Animated)", "Win Anim", 0x20, 1959, 50 },
        { EntityKind::Static, "Tree (Conifer)", "Tree Con", 0x16, 233, 100 },
        { EntityKind::Static, "Tree (Deciduous)", "Tree Dec", 0x16, 230, 100 },
        { EntityKind::Static, "Tree (Palm)", "Tree Plm", 0x16, 558, 100 },
        { EntityKind::Static, "Plant / Bush", "Plant", 0x16, 227, 50 },
        { EntityKind::Static, "Phone Booth", "Booth", 0x01, 618, 100 },
        { EntityKind::Static, "Traffic Light", "Light", 0x05, 1040, 100 },
        { EntityKind::Static, "Mailbox", "Mailbox", 0x19, 561, 50 },
        { EntityKind::Static, "Trash Bin", "Trash", 0x1A, 562, 50 },
        // Wall Advertisements (0x1F)
        { EntityKind::Static, "Billboard (Bullfrog)", "Ad Frog", 0x1F, 572, 50 },
        { EntityKind::Static, "Billboard (Corporate)", "Ad Corp", 0x1F, 574, 50 },
        { EntityKind::Static, "Poster (Woman A)", "Post A", 0x1F, 570, 50 },
        { EntityKind::Static, "Poster (Woman B)", "Post B", 0x1F, 571, 50 },
        // Neon Signs (0x0A) - 16 varieties
        { EntityKind::Static, "Neon Sign 1", "Neon 1", 0x0A, 1045, 50 },
        { EntityKind::Static, "Neon Sign 2", "Neon 2", 0x0A, 1047, 50 },
        { EntityKind::Static, "Neon Sign 3", "Neon 3", 0x0A, 1049, 50 },
        { EntityKind::Static, "Neon Sign 4", "Neon 4", 0x0A, 1051, 50 },
        { EntityKind::Static, "Neon Sign 5", "Neon 5", 0x0A, 1053, 50 },
        { EntityKind::Static, "Neon Sign 6", "Neon 6", 0x0A, 1055, 50 },
        { EntityKind::Static, "Neon Sign 7", "Neon 7", 0x0A, 1057, 50 },
        { EntityKind::Static, "Neon Sign 8", "Neon 8", 0x0A, 1059, 50 },
        { EntityKind::Static, "Neon Sign 9", "Neon 9", 0x0A, 1061, 50 },
        { EntityKind::Static, "Neon Sign 10", "Neon 10", 0x0A, 1063, 50 },
        { EntityKind::Static, "Neon Sign 11", "Neon 11", 0x0A, 1065, 50 },
        { EntityKind::Static, "Neon Sign 12", "Neon 12", 0x0A, 1067, 50 },
        { EntityKind::Static, "Neon Sign 13", "Neon 13", 0x0A, 1069, 50 },
        { EntityKind::Static, "Neon Sign 14", "Neon 14", 0x0A, 1071, 50 },
        { EntityKind::Static, "Neon Sign 15", "Neon 15", 0x0A, 1073, 50 },
        { EntityKind::Static, "Neon Sign 16", "Neon 16", 0x0A, 1075, 50 },
    };
    static const std::vector<EntityTemplate> weapons = {
        { EntityKind::Weapon, "Pistol", "Pistol", rs_knl::Weapon::Pistol, 368, 1 },
        { EntityKind::Weapon, "Shotgun", "Shotgun", rs_knl::Weapon::Shotgun, 370, 1 },
        { EntityKind::Weapon, "Uzi", "Uzi", rs_knl::Weapon::Uzi, 371, 1 },
        { EntityKind::Weapon, "Minigun", "Minigun", rs_knl::Weapon::Minigun, 372, 1 },
        { EntityKind::Weapon, "Laser Gun", "Laser", rs_knl::Weapon::Laser, 373, 1 },
        { EntityKind::Weapon, "Flamer", "Flamer", rs_knl::Weapon::Flamer, 374, 1 },
        { EntityKind::Weapon, "Long Range Sniper", "Sniper", rs_knl::Weapon::LongRange, 375, 1 },
        { EntityKind::Weapon, "Gauss Gun", "Gauss", rs_knl::Weapon::GaussGun, 369, 1 },
        { EntityKind::Weapon, "Scanner", "Scanner", rs_knl::Weapon::Scanner, 376, 1 },
        { EntityKind::Weapon, "Medikit", "Medikit", rs_knl::Weapon::MediKit, 377, 1 },
        { EntityKind::Weapon, "Time Bomb", "Bomb", rs_knl::Weapon::TimeBomb, 378, 1 },
        { EntityKind::Weapon, "Access Card", "Card", rs_knl::Weapon::AccessCard, 379, 1 },
        { EntityKind::Weapon, "Energy Shield", "Shield", rs_knl::Weapon::EnergyShield, 381, 1 },
        { EntityKind::Weapon, "Persuadertron", "Persuader", rs_knl::Weapon::Persuadatron, 367, 1 },
        { EntityKind::Weapon, "Air Raid Com (AR)", "Air Raid", rs_knl::Weapon::AirStrike, 378, 1 },
        { EntityKind::Weapon, "Clone Shield (AR)", "Clone Sh", rs_knl::Weapon::CloneShield, 381, 1 },
    };

    switch (kind) {
    case EntityKind::Actor: return actors;
    case EntityKind::Vehicle: return vehicles;
    case EntityKind::Static: return statics;
    default: return weapons;
    }
}

bool isFixedDirectionStatic(uint8_t subType, uint16_t baseAnim) {
    if (subType == 0x1F) {
        // Wall ads: Billboards (572, 573, 574, 575) have 2 orientations. Posters (570, 571) are fixed.
        return (baseAnim < 572 || baseAnim > 575);
    }
    // Doors (0x0C..0x0F), Windows (0x12, 0x13, 0x15), Gate (0x26) have 2 orientations
    if ((subType >= 0x0C && subType <= 0x0F) ||
        subType == 0x12 || subType == 0x13 || subType == 0x15 ||
        subType == 0x26) {
        return false;
    }
    // All other statics (phone booth 0x01, semaphores 0x05..0x08, neon signs 0x0A,
    // trees 0x16, mailbox 0x19, trash bin 0x1A, anim window 0x20) are fixed direction.
    return true;
}

} // namespace rs_win_editor
