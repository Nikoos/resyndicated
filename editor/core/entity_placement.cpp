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

#include "entity_placement.h"

#include <algorithm>
#include <format>
#include <memory>

#include "rs-kernel/model/map.h"
#include "rs-utils/io/file.h"

namespace rs_win_editor {

using rs_knl::PedInstance;
using rs_knl::Static;
using rs_knl::TilePoint;
using rs_knl::Vehicle;
using rs_knl::Weapon;

namespace {

// Sizes of the tables of a mission file
// The first 8 places of the 256 characters are only for the player's agents
constexpr size_t kMaxOtherPeds = 248;
constexpr size_t kMaxVehicles = 64;
constexpr size_t kMaxStatics = 400;
constexpr size_t kMaxWeapons = 512;
constexpr int kMaxPlayerAgents = 4;
constexpr int kMaxFactionAgents = 8;
constexpr int kMaxFactionId = 7;

constexpr int kTileSize = 256;
//! The positions of the entities have 8 bits for the tile
constexpr int kMaxEntityTiles = 256;
constexpr size_t kTrainVehicles = 6;

constexpr uint16_t kGateAnim = 395;
constexpr uint16_t kTurnedGateAnim = 392;

//! The weapons on the ground share their table with the ones of the characters, except for the player's agents
size_t countWeapons(rs_knl::Mission &mission) {
    size_t count = mission.numWeaponsOnGround();
    for (size_t i = 0; i < mission.numPeds(); ++i) {
        PedInstance *pPed = mission.ped(i);
        if (pPed && !pPed->isOurAgent()) count += pPed->numWeapons();
    }
    return count;
}

bool isTrain(int vehicleType) {
    return vehicleType == Vehicle::kVehicleTypeTrainHead || vehicleType == Vehicle::kVehicleTypeTrainBody ||
           vehicleType == kFullTrainType;
}

//! Returns a direction from 0 to 3
int quarterTurn(uint8_t orientation) {
    return ((orientation + 32) / 64) % 4;
}

//! Returns true if all the cars of a train, which follow its head, are on the map
bool doesTrainFit(const rs_knl::Map &map, uint8_t orientation, const TilePoint &head) {
    // Distances of the last car in Mission::spawnVehicle()
    constexpr int kLengthTowardsZero = 232 + 768 + 184;
    constexpr int kLengthTowardsEnd = 184 + 768 + 232;
    const int turn = quarterTurn(orientation);
    const bool isAlongX = turn % 2 != 0;
    const int position = isAlongX ? head.tx * kTileSize + head.ox : head.ty * kTileSize + head.oy;
    if (turn < 2) return position >= kLengthTowardsZero;
    return position + kLengthTowardsEnd < std::min(isAlongX ? map.maxTx() : map.maxTy(), kMaxEntityTiles) * kTileSize;
}

std::string checkActor(rs_knl::Mission &mission, const EntityPlacement &placement) {
    if (isAgent(*placement.pTemplate) && placement.isPlayerAgent) {
        if (mission.countPlayerAgents() >= kMaxPlayerAgents || mission.findNextFreePlayerSlot() < 0) {
            return std::format("The player already has {} agents.", kMaxPlayerAgents);
        }
        return {};
    }
    if (!isRoomForPed(mission)) {
        return std::format("A mission can not have more than {} characters besides the player's agents.", kMaxOtherPeds);
    }
    if (!isAgent(*placement.pTemplate)) return {};
    if (placement.factionId < 1 || placement.factionId > kMaxFactionId) return "This faction does not exist.";
    if (mission.countFactionAgents(placement.factionId) >= kMaxFactionAgents) {
        return std::format("Faction {} already has {} agents.", placement.factionId, kMaxFactionAgents);
    }
    return {};
}

std::string checkVehicle(rs_knl::Mission &mission, const EntityPlacement &placement, const TilePoint &position) {
    const bool isFullTrain = placement.pTemplate->typeId == kFullTrainType;
    if (mission.numVehicles() + (isFullTrain ? kTrainVehicles : 1) > kMaxVehicles) {
        return std::format("A mission can not have more than {} vehicles. Each car of a train counts.", kMaxVehicles);
    }
    if (isFullTrain && !doesTrainFit(*mission.map(), placement.orientation, position)) {
        return "The end of the train would be outside of the map.";
    }
    if (placement.pDriver && canHaveDriver(*placement.pTemplate) && !isRoomForPed(mission)) {
        return std::format("There is no room for the driver: a mission can not have more than {} characters.", kMaxOtherPeds);
    }
    return {};
}

} // namespace

bool isRoomForPed(rs_knl::Mission &mission) {
    return mission.numPeds() - static_cast<size_t>(mission.countPlayerAgents()) < kMaxOtherPeds;
}

bool isRoomForWeapons(rs_knl::Mission &mission, size_t count) {
    return countWeapons(mission) + count <= kMaxWeapons;
}

bool isEntityPosition(const rs_knl::Map &map, int tx, int ty) {
    return tx >= 0 && tx < std::min(map.maxTx(), kMaxEntityTiles) && ty >= 0 && ty < std::min(map.maxTy(), kMaxEntityTiles);
}

bool isAgent(const EntityTemplate &entity) {
    return entity.kind == EntityKind::Actor && entity.typeId == PedInstance::kPedTypeAgent;
}

bool canHaveDriver(const EntityTemplate &entity) {
    return entity.kind == EntityKind::Vehicle && entity.typeId != Vehicle::kVehicleTypeTrainBody;
}

std::vector<OrientationChoice> placementOrientations(const EntityTemplate &entity) {
    switch (entity.kind) {
    case EntityKind::Actor:
        return { { "South-West", 0 }, { "South", 32 }, { "South-East", 64 }, { "East", 96 },
                 { "North-East", 128 }, { "North", 160 }, { "North-West", 192 }, { "West", 224 } };
    case EntityKind::Vehicle:
        return { { "South-West", 0 }, { "South-East", 64 }, { "North-East", 128 }, { "North-West", 192 } };
    case EntityKind::Static:
        if (isFixedDirectionStatic(static_cast<uint8_t>(entity.typeId), entity.baseAnim)) return {};
        return { { "North-West / South-East", static_cast<uint8_t>(Static::kStaticOrientationNS) },
                 { "South-West / North-East", static_cast<uint8_t>(Static::kStaticOrientationEW) } };
    default:
        return {};
    }
}

uint16_t placementAnimation(const EntityPlacement &placement) {
    const EntityTemplate &entity = *placement.pTemplate;
    int animation = entity.baseAnim;
    if (entity.kind == EntityKind::Actor) {
        animation += ((placement.orientation + 16) / 32) % 8;
    } else if (entity.kind == EntityKind::Vehicle) {
        const int turn = quarterTurn(placement.orientation);
        if (entity.typeId == Vehicle::kVehicleTypeTrainBody) {
            animation += turn % 2;
        } else {
            animation += isTrain(entity.typeId) ? turn : turn * 2;
        }
    } else if (entity.kind == EntityKind::Static && placement.orientation == Static::kStaticOrientationEW &&
               !isFixedDirectionStatic(static_cast<uint8_t>(entity.typeId), entity.baseAnim)) {
        animation = entity.baseAnim == kGateAnim ? kTurnedGateAnim : animation + 1;
    }
    return static_cast<uint16_t>(animation);
}

std::string checkPlacement(rs_knl::Mission &mission, const EntityPlacement &placement, const TilePoint &position) {
    const rs_knl::Map *pMap = mission.map();
    if (!placement.pTemplate || !pMap) return "There is nothing to place.";
    if (!isEntityPosition(*pMap, position.tx, position.ty) || position.tz < 0 || position.tz >= pMap->maxTz()) {
        return "An entity can not be placed here: it is outside of the map, or beyond its first 256 tiles.";
    }

    switch (placement.pTemplate->kind) {
    case EntityKind::Actor:
        return checkActor(mission, placement);
    case EntityKind::Vehicle:
        return checkVehicle(mission, placement, position);
    case EntityKind::Static:
        if (mission.numStatics() >= kMaxStatics) {
            return std::format("A mission can not have more than {} static objects.", kMaxStatics);
        }
        return {};
    case EntityKind::Weapon:
        if (!isRoomForWeapons(mission, 1)) {
            return std::format("A mission can not have more than {} weapons, with the ones of the characters.", kMaxWeapons);
        }
        if (Weapon::isAmericanRevoltOnly(static_cast<Weapon::WeaponType>(placement.pTemplate->typeId)) &&
            !rs_utl::File::hasAmericanRevoltData()) {
            return "This weapon needs the data of American Revolt.";
        }
        return {};
    }
    return {};
}

rs_knl::ShootableMapObject *placeEntity(EditorCommandStack &commands, rs_knl::Mission &mission,
                                        const EntityPlacement &placement, const TilePoint &position,
                                        std::string &problem) {
    problem = checkPlacement(mission, placement, position);
    if (!problem.empty()) return nullptr;

    // Returns the command as well, because it knows the new entity
    auto run = [&commands]<class Command>(std::unique_ptr<Command> pCommand) -> Command * {
        Command *pResult = pCommand.get();
        return commands.pushAndExecute(std::move(pCommand)) ? pResult : nullptr;
    };

    const EntityTemplate &entity = *placement.pTemplate;
    rs_knl::ShootableMapObject *pPlaced = nullptr;
    switch (entity.kind) {
    case EntityKind::Actor: {
        const auto type = static_cast<PedInstance::PedType>(entity.typeId);
        const bool isPlayerAgent = isAgent(entity) && placement.isPlayerAgent;
        // The agents of the other factions wait for the orders of their squad
        const uint8_t movementMode = isAgent(entity) ? 0 : LevelData::kPeopleStateWalking;
        const int factionId = isAgent(entity) && !isPlayerAgent ? placement.factionId : -1;
        const int slot = isPlayerAgent ? mission.findNextFreePlayerSlot() : -1;
        if (auto *pCommand = run(std::make_unique<SpawnPedCommand>(&mission, type, position, placement.orientation, entity.baseAnim,
                                                                   movementMode, factionId, isPlayerAgent, slot))) {
            pPlaced = pCommand->getSpawnedPed();
        }
        break;
    }
    case EntityKind::Vehicle: {
        const EntityTemplate *pDriver = canHaveDriver(entity) ? placement.pDriver : nullptr;
        if (auto *pCommand = run(std::make_unique<SpawnVehicleCommand>(&mission, static_cast<uint8_t>(entity.typeId), position,
                                                                       placement.orientation, 0, pDriver ? pDriver->typeId : 0,
                                                                       pDriver ? pDriver->baseAnim : uint16_t(0), entity.baseAnim))) {
            pPlaced = pCommand->getSpawnedVehicle();
        }
        break;
    }
    case EntityKind::Static:
        if (auto *pCommand = run(std::make_unique<SpawnStaticCommand>(&mission, static_cast<uint16_t>(entity.typeId), position,
                                                                      entity.baseAnim, placement.orientation))) {
            pPlaced = pCommand->getSpawnedStatic();
        }
        break;
    case EntityKind::Weapon:
        if (auto *pCommand = run(std::make_unique<SpawnWeaponCommand>(&mission, static_cast<Weapon::WeaponType>(entity.typeId), position))) {
            pPlaced = pCommand->getSpawnedWeapon();
        }
        break;
    }
    if (!pPlaced) problem = std::format("{} could not be placed.", entity.name);
    return pPlaced;
}

} // namespace rs_win_editor
