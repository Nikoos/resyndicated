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

#include "editor_commands.h"
#include "entity_placement.h"
#include "rs-kernel/mgr/missionmanager.h"
#include "rs-kernel/mgr/weaponmanager.h"
#include "rs-kernel/model/leveldata.h"

#include <algorithm>
#include <format>

namespace rs_win_editor {

uint8_t getEmptyTileIdForCell(rs_knl::Map *pMap, int tx, int ty, int tz) {
    if (!pMap || tz <= 0) {
        return 0;
    }
    int dataMaxZ = pMap->maxTz() - 1;
    if (tz + 1 < dataMaxZ) {
        int above = pMap->getTileIdAt(tx, ty, tz + 1);
        if (above >= 0 && above <= 4) {
            return static_cast<uint8_t>(above);
        }
    }
    return 3;
}

// --- PaintTileCommand ---

PaintTileCommand::PaintTileCommand(rs_knl::Map *pMap, int tx, int ty, int tz, uint8_t oldTile, uint8_t newTile)
    : pMap_(pMap), tx_(tx), ty_(ty), tz_(tz), oldTile_(oldTile), newTile_(newTile) {}

bool PaintTileCommand::execute() {
    if (!pMap_) return false;
    return pMap_->setTileAt(tx_, ty_, tz_, newTile_);
}

bool PaintTileCommand::undo() {
    if (!pMap_) return false;
    return pMap_->setTileAt(tx_, ty_, tz_, oldTile_);
}

std::string PaintTileCommand::description() const {
    return std::format("Paint tile at ({}, {}, {}) to {}", tx_, ty_, tz_, newTile_);
}

// --- PaintStrokeCommand ---

PaintStrokeCommand::PaintStrokeCommand(rs_knl::Map *pMap, std::vector<Cell> cells, uint8_t newTile)
    : pMap_(pMap), cells_(std::move(cells)), newTile_(newTile) {}

bool PaintStrokeCommand::execute() {
    if (!pMap_ || cells_.empty()) return false;
    for (const Cell &cell : cells_) {
        pMap_->setTileAt(cell.tx, cell.ty, cell.tz, newTile_);
    }
    return true;
}

bool PaintStrokeCommand::undo() {
    if (!pMap_) return false;
    for (const Cell &cell : cells_) {
        pMap_->setTileAt(cell.tx, cell.ty, cell.tz, cell.oldTile);
    }
    return true;
}

std::string PaintStrokeCommand::description() const {
    return std::format("Paint {} tile(s) with {}", cells_.size(), newTile_);
}

// --- BoxFillTilesCommand ---

BoxFillTilesCommand::BoxFillTilesCommand(rs_knl::Map *pMap, int x1, int y1, int x2, int y2, int tz, uint8_t newTile)
    : pMap_(pMap),
      minX_(std::min(x1, x2)),
      minY_(std::min(y1, y2)),
      maxX_(std::max(x1, x2)),
      maxY_(std::max(y1, y2)),
      tz_(tz),
      newTile_(newTile) {
    if (pMap_) {
        for (int y = minY_; y <= maxY_; ++y) {
            for (int x = minX_; x <= maxX_; ++x) {
                int tileId = pMap_->getTileIdAt(x, y, tz_);
                previousTiles_.push_back({x, y, tz_, static_cast<uint8_t>(tileId >= 0 ? tileId : 0)});
            }
        }
    }
}

bool BoxFillTilesCommand::execute() {
    if (!pMap_) return false;
    for (int y = minY_; y <= maxY_; ++y) {
        for (int x = minX_; x <= maxX_; ++x) {
            pMap_->setTileAt(x, y, tz_, newTile_);
        }
    }
    return true;
}

bool BoxFillTilesCommand::undo() {
    if (!pMap_) return false;
    for (const auto &prev : previousTiles_) {
        pMap_->setTileAt(prev.tx, prev.ty, prev.tz, prev.tileId);
    }
    return true;
}

std::string BoxFillTilesCommand::description() const {
    return std::format("Box fill ({},{})-({},{}) at Z={} with tile {}", minX_, minY_, maxX_, maxY_, tz_, newTile_);
}

// --- MoveTileCommand ---

MoveTileCommand::MoveTileCommand(rs_knl::Map *pMap, int srcX, int srcY, int srcZ, int dstX, int dstY, int dstZ, bool copyOnly)
    : pMap_(pMap), srcX_(srcX), srcY_(srcY), srcZ_(srcZ), dstX_(dstX), dstY_(dstY), dstZ_(dstZ), copyOnly_(copyOnly) {
    if (pMap_) {
        int sId = pMap_->getTileIdAt(srcX_, srcY_, srcZ_);
        srcTileId_ = static_cast<uint8_t>(sId >= 0 ? sId : 0);
        int dId = pMap_->getTileIdAt(dstX_, dstY_, dstZ_);
        dstOldTileId_ = static_cast<uint8_t>(dId >= 0 ? dId : 0);
    }
}

bool MoveTileCommand::execute() {
    if (!pMap_) return false;
    if (!copyOnly_) {
        pMap_->setTileAt(srcX_, srcY_, srcZ_, getEmptyTileIdForCell(pMap_, srcX_, srcY_, srcZ_));
    }
    pMap_->setTileAt(dstX_, dstY_, dstZ_, srcTileId_);
    return true;
}

bool MoveTileCommand::undo() {
    if (!pMap_) return false;
    pMap_->setTileAt(dstX_, dstY_, dstZ_, dstOldTileId_);
    if (!copyOnly_) {
        pMap_->setTileAt(srcX_, srcY_, srcZ_, srcTileId_);
    }
    return true;
}

std::string MoveTileCommand::description() const {
    if (copyOnly_) {
        return std::format("Copy tile from ({}, {}, {}) to ({}, {}, {})", srcX_, srcY_, srcZ_, dstX_, dstY_, dstZ_);
    }
    return std::format("Move tile from ({}, {}, {}) to ({}, {}, {})", srcX_, srcY_, srcZ_, dstX_, dstY_, dstZ_);
}

// --- SpawnPedCommand ---

SpawnPedCommand::SpawnPedCommand(rs_knl::Mission *pMission, rs_knl::PedInstance::PedType type,
                                 const rs_knl::TilePoint &pos, uint8_t orientation, uint16_t baseAnim,
                                 uint8_t movementMode, int factionId,
                                 bool isOurAgent, int squadSlot,
                                 uint8_t ipaAdrenaline, uint8_t ipaIntelligence, uint8_t ipaPerception)
    : pMission_(pMission), type_(type), pos_(pos), orientation_(orientation), baseAnim_(baseAnim),
      movementMode_(movementMode), factionId_(factionId),
      isOurAgent_(isOurAgent), squadSlot_(squadSlot),
      ipaAdrenaline_(ipaAdrenaline), ipaIntelligence_(ipaIntelligence), ipaPerception_(ipaPerception) {}

bool SpawnPedCommand::execute() {
    if (!pMission_) return false;
    if (removal_.holdsObject()) {
        // Redo: put the same ped back, the next commands may refer to it
        numbering_.apply(*pMission_);
        removal_.restore(*pMission_);
        if (isOurAgent_ && squadSlot_ >= 0 && squadSlot_ < 4) {
            pMission_->setSquadSpawnPoint(squadSlot_, pos_, orientation_);
        }
        return true;
    }
    if (isOurAgent_ && squadSlot_ >= 0 && squadSlot_ < 4) {
        pSpawnedPed_ = pMission_->spawnPlayerAgent(squadSlot_, pos_, orientation_);
    } else {
        numbering_.begin(*pMission_);
        pSpawnedPed_ = pMission_->spawnPed(type_, pos_, orientation_, baseAnim_, factionId_);
        numbering_.end(*pMission_);
        if (pSpawnedPed_) {
            pSpawnedPed_->setInitialLevelState(movementMode_);
            if (pSpawnedPed_->type() != rs_knl::PedInstance::kPedTypeAgent) {
                pSpawnedPed_->setIpaPresetLock(IPAStim::Adrenaline, ipaAdrenaline_);
                pSpawnedPed_->setIpaPresetLock(IPAStim::Intelligence, ipaIntelligence_);
                pSpawnedPed_->setIpaPresetLock(IPAStim::Perception, ipaPerception_);
            }
            if (pSpawnedPed_->scriptSteps().empty()) {
                pSpawnedPed_->destroyAllActions(true);
                if (movementMode_ & LevelData::kPeopleStateWalking) {
                    pSpawnedPed_->addToDefaultActions(new rs_knl::WalkToDirectionAction());
                    pSpawnedPed_->addMovementAction(pSpawnedPed_->defaultAction(), false);
                }
            }

            if (pSpawnedPed_->type() == rs_knl::PedInstance::kPedTypeAgent && !pSpawnedPed_->isOurAgent()) {
                if (factionId_ >= 0) {
                    pSpawnedPed_->setFactionId(factionId_);
                }
                if (pMission_->isHeaderControlledEnemyAgent(pSpawnedPed_)) {
                    pSpawnedPed_->applyCyberwareTier(pMission_->techLevel());
                }
            }
        }
    }
    return pSpawnedPed_ != nullptr;
}

bool SpawnPedCommand::undo() {
    if (!pMission_ || !pSpawnedPed_) return false;
    if (!removal_.remove(*pMission_, pSpawnedPed_)) return false;
    numbering_.revert(*pMission_);
    if (isOurAgent_ && squadSlot_ >= 0 && squadSlot_ < 4) {
        pMission_->setSquadSpawnPoint(squadSlot_, rs_knl::TilePoint(-1, -1, 0), 0);
    }
    return true;
}

std::string SpawnPedCommand::description() const {
    if (isOurAgent_) {
        return std::format("Spawn Player's Agent #{} at ({}, {}, {})", squadSlot_ + 1, pos_.tx, pos_.ty, pos_.tz);
    }
    return std::format("Spawn actor at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- DeletePedCommand ---

DeletePedCommand::DeletePedCommand(rs_knl::Mission *pMission, rs_knl::PedInstance *pPed)
    : pMission_(pMission), pPedRef_(pPed) {
    if (pPed) {
        isOurAgent_ = pPed->isOurAgent();
        squadSlot_ = pPed->id();
        pos_ = rs_knl::TilePoint(pPed->tileX(), pPed->tileY(), pPed->tileZ());
        if (pMission && isOurAgent_ && squadSlot_ < 4) {
            spawnPoint_ = pMission->getSquadSpawnPoint(squadSlot_);
            spawnOrientation_ = pMission->getSquadSpawnOrientation(squadSlot_);
        }
    }
}

bool DeletePedCommand::execute() {
    if (!pMission_ || !removal_.remove(*pMission_, pPedRef_)) return false;
    if (isOurAgent_ && squadSlot_ < 4) {
        pMission_->setSquadSpawnPoint(squadSlot_, rs_knl::TilePoint(-1, -1, 0), 0);
    }
    return true;
}

bool DeletePedCommand::undo() {
    if (!pMission_ || !removal_.holdsObject()) return false;
    if (isOurAgent_ && squadSlot_ < 4) {
        // Before the agent is back in the squad, because it moves him
        pMission_->setSquadSpawnPoint(squadSlot_, spawnPoint_, spawnOrientation_);
    }
    return removal_.restore(*pMission_);
}

std::string DeletePedCommand::description() const {
    if (isOurAgent_) {
        return std::format("Delete Player's Agent #{} at ({}, {}, {})", squadSlot_ + 1, pos_.tx, pos_.ty, pos_.tz);
    }
    return std::format("Delete actor at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- MoveEntityCommand ---

MoveEntityCommand::MoveEntityCommand(rs_knl::MapObject *pObj, const rs_knl::TilePoint &oldPos, const rs_knl::TilePoint &newPos, rs_knl::Mission *pMission)
    : pObj_(pObj), oldPos_(oldPos), newPos_(newPos), pMission_(pMission) {}

rs_knl::PedInstance *MoveEntityCommand::pedWithRoute() const {
    if (auto *pVeh = dynamic_cast<rs_knl::Vehicle*>(pObj_)) return pVeh->getDriver();
    return dynamic_cast<rs_knl::PedInstance*>(pObj_);
}

bool MoveEntityCommand::execute() {
    if (!pObj_) return false;
    pObj_->setPosition(newPos_.tx, newPos_.ty, newPos_.tz, newPos_.ox, newPos_.oy, newPos_.oz);
    if (pMission_) {
        if (auto *pPed = dynamic_cast<rs_knl::PedInstance*>(pObj_)) {
            if (pPed->isOurAgent() && pPed->id() < 4) {
                pMission_->setSquadSpawnPoint(pPed->id(), newPos_, static_cast<uint8_t>(pPed->direction()));
            }
        }
        if (rs_knl::PedInstance *pPed = pedWithRoute()) {
            pPed->setPosition(newPos_);
            oldSteps_ = pPed->scriptSteps();
            if (!oldSteps_.empty()) {
                auto steps = oldSteps_;
                steps[0].targetPos = newPos_;
                pPed->setScriptSteps(steps);
                rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, pPed);
            }
        }
    }
    return true;
}

bool MoveEntityCommand::undo() {
    if (!pObj_) return false;
    pObj_->setPosition(oldPos_.tx, oldPos_.ty, oldPos_.tz, oldPos_.ox, oldPos_.oy, oldPos_.oz);
    if (pMission_) {
        if (auto *pPed = dynamic_cast<rs_knl::PedInstance*>(pObj_)) {
            if (pPed->isOurAgent() && pPed->id() < 4) {
                pMission_->setSquadSpawnPoint(pPed->id(), oldPos_, static_cast<uint8_t>(pPed->direction()));
            }
        }
        if (rs_knl::PedInstance *pPed = pedWithRoute()) {
            pPed->setPosition(oldPos_);
            if (!oldSteps_.empty()) {
                pPed->setScriptSteps(oldSteps_);
                rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, pPed);
            }
        }
    }
    return true;
}

std::string MoveEntityCommand::description() const {
    if (auto *pPed = dynamic_cast<rs_knl::PedInstance*>(pObj_)) {
        if (pPed->isOurAgent()) {
            return std::format("Move Player's Agent #{} from ({}, {}) to ({}, {})", pPed->id() + 1, oldPos_.tx, oldPos_.ty, newPos_.tx, newPos_.ty);
        }
    }
    return std::format("Move entity from ({}, {}) to ({}, {})", oldPos_.tx, oldPos_.ty, newPos_.tx, newPos_.ty);
}

// --- SpawnVehicleCommand ---

SpawnVehicleCommand::SpawnVehicleCommand(rs_knl::Mission *pMission, uint8_t type,
                                         const rs_knl::TilePoint &pos, uint8_t orientation,
                                         int health, int driverType, uint16_t driverBaseAnim,
                                         uint16_t baseAnim)
    : pMission_(pMission), type_(type), pos_(pos), orientation_(orientation),
      health_(health), driverType_(driverType), driverBaseAnim_(driverBaseAnim), baseAnim_(baseAnim) {}

bool SpawnVehicleCommand::execute() {
    if (!pMission_) return false;
    if (!vehicleRemovals_.empty()) {
        // Redo: put the same objects back, the next commands may refer to them
        for (auto it = vehicleRemovals_.rbegin(); it != vehicleRemovals_.rend(); ++it) {
            it->restore(*pMission_);
        }
        vehicleRemovals_.clear();
        driverRemoval_.restore(*pMission_);
        return true;
    }
    size_t countBefore = pMission_->numVehicles();
    pSpawnedVehicle_ = pMission_->spawnVehicle(type_, pos_, orientation_, baseAnim_);
    if (!pSpawnedVehicle_) return false;

    size_t countAfter = pMission_->numVehicles();
    spawnedVehicles_.clear();
    for (size_t i = countBefore; i < countAfter; ++i) {
        rs_knl::Vehicle *v = pMission_->vehicle(i);
        if (v) {
            spawnedVehicles_.push_back(v);
            if (health_ > 0) {
                v->setStartHealth(health_);
                v->setHealth(health_);
            } else if (health_ <= 0 && health_ != 0) {
                v->setStartHealth(0);
                v->setHealth(-1);
                v->playAnimation(v->burntAnimation());
            }
        }
    }

    if (driverType_ > 0) {
        if (pSpawnedVehicle_ && (pSpawnedVehicle_->isCar() || pSpawnedVehicle_->getType() == rs_knl::Vehicle::kVehicleTypeTrainHead)) {
            pSpawnedDriver_ = pMission_->spawnPed(
                static_cast<rs_knl::PedInstance::PedType>(driverType_),
                pos_, orientation_, driverBaseAnim_);
            if (pSpawnedDriver_) {
                pSpawnedVehicle_->setDriver(pSpawnedDriver_);
                pSpawnedDriver_->setPosition(pSpawnedVehicle_->position());
            }
        }
    }

    return true;
}

bool SpawnVehicleCommand::undo() {
    if (!pMission_ || !pSpawnedVehicle_) return false;
    if (pSpawnedDriver_) {
        // First, so that he is put back in his vehicle on redo
        driverRemoval_.remove(*pMission_, pSpawnedDriver_);
    }
    bool res = true;
    for (auto it = spawnedVehicles_.rbegin(); it != spawnedVehicles_.rend(); ++it) {
        VehicleRemoval removal;
        if (removal.remove(*pMission_, *it)) {
            vehicleRemovals_.push_back(std::move(removal));
        } else {
            res = false;
        }
    }
    return res;
}

std::string SpawnVehicleCommand::description() const {
    if (type_ == 0xFE) {
        return std::format("Spawn train group at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
    }
    return std::format("Spawn vehicle at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- DeleteVehicleCommand ---

DeleteVehicleCommand::DeleteVehicleCommand(rs_knl::Mission *pMission, rs_knl::Vehicle *pVehicle)
    : pMission_(pMission), pVehicleRef_(pVehicle) {
    if (pVehicle) {
        pos_ = rs_knl::TilePoint(pVehicle->tileX(), pVehicle->tileY(), pVehicle->tileZ());
        origDriver_ = pVehicle->getDriver();
    }
}

bool DeleteVehicleCommand::execute() {
    if (!pMission_ || !pVehicleRef_) return false;

    // Find the current index of the vehicle in pMission_->vehicles_
    origVehicleIndex_ = -1;
    for (size_t i = 0; i < pMission_->numVehicles(); ++i) {
        if (pMission_->vehicle(i) == pVehicleRef_) {
            origVehicleIndex_ = static_cast<int>(i);
            break;
        }
    }

    affectedPedRoutes_.clear();

    // 1. Handle Assigned Driver of this vehicle
    origDriver_ = pVehicleRef_->getDriver();
    if (origDriver_) {
        affectedPedRoutes_.push_back({ origDriver_, origDriver_->scriptSteps() });
        origDriver_->clearScriptSteps();
        rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, origDriver_);
    }

    // 2. Handle all pedestrians with route steps dependent on this vehicle (UseVehicle -> LeaveVehicle)
    if (origVehicleIndex_ >= 0) {
        for (size_t pi = 0; pi < pMission_->numPeds(); ++pi) {
            rs_knl::PedInstance *p = pMission_->ped(pi);
            if (!p || p == origDriver_) continue;

            const auto &steps = p->scriptSteps();
            bool hasRef = false;
            for (const auto &st : steps) {
                if (st.type == LevelData::kScenarioTypeUseVehicle && st.targetEntityId >= origVehicleIndex_) {
                    hasRef = true;
                    break;
                }
            }
            if (!hasRef) continue;

            affectedPedRoutes_.push_back({ p, steps });

            std::vector<rs_knl::ScriptStep> newSteps;
            bool inDeletedVehicle = false;

            for (size_t si = 0; si < steps.size(); ++si) {
                const auto &st = steps[si];

                if (st.type == LevelData::kScenarioTypeUseVehicle) {
                    if (st.targetEntityId == origVehicleIndex_) {
                        inDeletedVehicle = true;
                        continue;
                    } else if (st.targetEntityId > origVehicleIndex_) {
                        auto adjusted = st;
                        adjusted.targetEntityId--;
                        newSteps.push_back(adjusted);
                        inDeletedVehicle = false;
                        continue;
                    } else {
                        newSteps.push_back(st);
                        inDeletedVehicle = false;
                        continue;
                    }
                }

                if (inDeletedVehicle) {
                    if (st.type == LevelData::kScenarioTypeLeaveVehicle) {
                        inDeletedVehicle = false;
                    }
                    continue;
                }

                newSteps.push_back(st);
            }

            // Remove orphaned loop reset if no actionable waypoints remain
            bool hasRealActions = false;
            for (const auto &st : newSteps) {
                if (st.type != LevelData::kScenarioTypeReset) {
                    hasRealActions = true;
                    break;
                }
            }
            if (!hasRealActions) {
                newSteps.clear();
            }

            p->setScriptSteps(newSteps);
            rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, p);
        }
    }

    return removal_.remove(*pMission_, pVehicleRef_);
}

bool DeleteVehicleCommand::undo() {
    if (!pMission_ || !removal_.restore(*pMission_)) return false;

    // Restore all affected pedestrian routes
    for (auto &pair : affectedPedRoutes_) {
        if (pair.first) {
            pair.first->setScriptSteps(pair.second);
            rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, pair.first);
        }
    }

    return true;
}

std::string DeleteVehicleCommand::description() const {
    return std::format("Delete vehicle at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- SpawnStaticCommand ---

SpawnStaticCommand::SpawnStaticCommand(rs_knl::Mission *pMission, uint16_t staticId, const rs_knl::TilePoint &pos, uint16_t baseAnim, uint8_t orientation)
    : pMission_(pMission), staticId_(staticId), pos_(pos), baseAnim_(baseAnim), orientation_(orientation) {}

bool SpawnStaticCommand::execute() {
    if (!pMission_) return false;
    if (removal_.holdsObject()) return removal_.restore(*pMission_);
    pSpawnedStatic_ = pMission_->spawnStatic(staticId_, pos_, baseAnim_, orientation_);
    return pSpawnedStatic_ != nullptr;
}

bool SpawnStaticCommand::undo() {
    if (!pMission_ || !pSpawnedStatic_) return false;
    return removal_.remove(*pMission_, pSpawnedStatic_);
}

std::string SpawnStaticCommand::description() const {
    return std::format("Spawn static prop at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- DeleteStaticCommand ---

DeleteStaticCommand::DeleteStaticCommand(rs_knl::Mission *pMission, rs_knl::Static *pStatic)
    : pMission_(pMission), pStaticRef_(pStatic) {
    if (pStatic) {
        pos_ = rs_knl::TilePoint(pStatic->tileX(), pStatic->tileY(), pStatic->tileZ());
    }
}

bool DeleteStaticCommand::execute() {
    if (!pMission_ || !pStaticRef_) return false;
    return removal_.remove(*pMission_, pStaticRef_);
}

bool DeleteStaticCommand::undo() {
    return pMission_ && removal_.restore(*pMission_);
}

std::string DeleteStaticCommand::description() const {
    return std::format("Delete static prop at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- SpawnWeaponCommand ---

SpawnWeaponCommand::SpawnWeaponCommand(rs_knl::Mission *pMission, rs_knl::Weapon::WeaponType wType, const rs_knl::TilePoint &pos)
    : pMission_(pMission), wType_(wType), pos_(pos) {}

bool SpawnWeaponCommand::execute() {
    if (!pMission_) return false;
    if (removal_.holdsObject()) return removal_.restore(*pMission_);
    pSpawnedWeapon_ = pMission_->spawnGroundWeapon(wType_, pos_);
    return pSpawnedWeapon_ != nullptr;
}

bool SpawnWeaponCommand::undo() {
    if (!pMission_ || !pSpawnedWeapon_) return false;
    return removal_.remove(*pMission_, pSpawnedWeapon_);
}

std::string SpawnWeaponCommand::description() const {
    return std::format("Spawn weapon drop at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- DeleteWeaponCommand ---

DeleteWeaponCommand::DeleteWeaponCommand(rs_knl::Mission *pMission, rs_knl::WeaponInstance *pWeapon)
    : pMission_(pMission), pWeaponRef_(pWeapon) {
    if (pWeapon) {
        pos_ = rs_knl::TilePoint(pWeapon->tileX(), pWeapon->tileY(), pWeapon->tileZ());
    }
}

bool DeleteWeaponCommand::execute() {
    if (!pMission_ || !pWeaponRef_) return false;
    return removal_.remove(*pMission_, pWeaponRef_);
}

bool DeleteWeaponCommand::undo() {
    return pMission_ && removal_.restore(*pMission_);
}

std::string DeleteWeaponCommand::description() const {
    return std::format("Delete weapon at ({}, {}, {})", pos_.tx, pos_.ty, pos_.tz);
}

// --- ModifyPedRouteCommand ---

ModifyPedRouteCommand::ModifyPedRouteCommand(rs_knl::Mission *pMission, rs_knl::PedInstance *pPed,
                                             const std::vector<rs_knl::ScriptStep> &oldSteps,
                                             const std::vector<rs_knl::ScriptStep> &newSteps,
                                             bool oldLoop, bool newLoop)
    : pMission_(pMission), pPed_(pPed),
      oldLoop_(oldLoop), newLoop_(newLoop) {
    oldSteps_.reserve(oldSteps.size());
    for (const auto &st : oldSteps) {
        if (st.type != LevelData::kScenarioTypeReset) {
            oldSteps_.push_back(st);
        }
    }
    newSteps_.reserve(newSteps.size());
    for (const auto &st : newSteps) {
        if (st.type != LevelData::kScenarioTypeReset) {
            newSteps_.push_back(st);
        }
    }
}

bool ModifyPedRouteCommand::execute() {
    if (!pPed_) return false;
    pPed_->setScriptSteps(newSteps_);
    if (!newSteps_.empty()) {
        pPed_->setScriptLooping(newLoop_);
    }
    if (!newSteps_.empty() && !oldSteps_.empty() &&
        (newSteps_[0].targetPos.tx != oldSteps_[0].targetPos.tx ||
         newSteps_[0].targetPos.ty != oldSteps_[0].targetPos.ty ||
         newSteps_[0].targetPos.tz != oldSteps_[0].targetPos.tz)) {
        pPed_->setPosition(newSteps_[0].targetPos);
        if (pMission_ && pPed_->inVehicle()) {
            pPed_->inVehicle()->setPosition(newSteps_[0].targetPos);
        }
    }
    if (pMission_) {
        rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, pPed_);
    }
    return true;
}

bool ModifyPedRouteCommand::undo() {
    if (!pPed_) return false;
    pPed_->setScriptSteps(oldSteps_);
    if (!oldSteps_.empty()) {
        pPed_->setScriptLooping(oldLoop_);
    }
    if (!newSteps_.empty() && !oldSteps_.empty() &&
        (newSteps_[0].targetPos.tx != oldSteps_[0].targetPos.tx ||
         newSteps_[0].targetPos.ty != oldSteps_[0].targetPos.ty ||
         newSteps_[0].targetPos.tz != oldSteps_[0].targetPos.tz)) {
        pPed_->setPosition(oldSteps_[0].targetPos);
        if (pMission_ && pPed_->inVehicle()) {
            pPed_->inVehicle()->setPosition(oldSteps_[0].targetPos);
        }
    }
    if (pMission_) {
        rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, pPed_);
    }
    return true;
}

std::string ModifyPedRouteCommand::description() const {
    int pedId = pPed_ ? pPed_->id() : 0;
    if (oldSteps_.empty() && !newSteps_.empty()) {
        return std::format("Create Route for Ped #{} ({} steps)", pedId, newSteps_.size());
    } else if (!oldSteps_.empty() && newSteps_.empty()) {
        return std::format("Delete Route for Ped #{}", pedId);
    }
    return std::format("Modify Route for Ped #{} ({} steps)", pedId, newSteps_.size());
}

// --- ModifyEntityAttributesCommand ---

ModifyEntityAttributesCommand::ModifyEntityAttributesCommand(
    rs_knl::Mission *pMission, rs_knl::ShootableMapObject *pObj,
    const Attrs &oldAttrs, const Attrs &newAttrs)
    : pMission_(pMission), pObj_(pObj), oldAttrs_(oldAttrs), newAttrs_(newAttrs) {}

bool ModifyEntityAttributesCommand::execute() {
    if (!pObj_) return false;
    if (newAttrs_.driverChoice == kNewDriver && !newAttrs_.pDriver && pMission_ && dynamic_cast<rs_knl::Vehicle *>(pObj_) &&
        !isRoomForPed(*pMission_)) {
        return false;
    }
    if (pMission_) numbering_.begin(*pMission_);
    if (!reserveFactionSlot()) return false;
    apply(newAttrs_, false);
    if (pMission_) numbering_.end(*pMission_);
    return true;
}

bool ModifyEntityAttributesCommand::undo() {
    if (!pObj_) return false;
    if (pMission_) numbering_.revert(*pMission_);
    apply(oldAttrs_, true);
    return true;
}

bool ModifyEntityAttributesCommand::reserveFactionSlot() {
    auto *pPed = dynamic_cast<rs_knl::PedInstance *>(pObj_);
    if (!pMission_ || !pPed || pPed->type() != rs_knl::PedInstance::kPedTypeAgent || pPed->isOurAgent()) return true;

    const int factionId = newAttrs_.factionId;
    if (factionId < 1 || factionId > 7 || factionId == pPed->factionId() || pPed->id() / 8 == factionId) return true;
    return pMission_->allocateFactionSlot(factionId, pPed) >= 0;
}

void ModifyEntityAttributesCommand::setWeapons(rs_knl::PedInstance &ped, const std::vector<rs_knl::Weapon::WeaponType> &types) {
    auto isSameType = [](const auto &pWeapon, rs_knl::Weapon::WeaponType type) { return pWeapon->type() == type; };
    std::vector<rs_knl::WeaponInstance *> current;
    for (size_t i = 0; i < ped.numWeapons(); ++i) current.push_back(ped.weapon(i));
    if (std::equal(current.begin(), current.end(), types.begin(), types.end(), isSameType)) return;

    std::vector<std::unique_ptr<rs_knl::WeaponInstance>> available = std::move(otherWeapons_);
    otherWeapons_.clear();
    while (ped.numWeapons() > 0) available.emplace_back(ped.removeWeaponAtIndex(0));

    for (const rs_knl::Weapon::WeaponType type : types) {
        const auto it = std::find_if(available.begin(), available.end(),
                                     [&](const auto &pWeapon) { return isSameType(pWeapon, type); });
        std::unique_ptr<rs_knl::WeaponInstance> pWeapon;
        if (it != available.end()) {
            pWeapon = std::move(*it);
            available.erase(it);
        } else if (rs_knl::Weapon *pClass = g_weaponMgr.getWeapon(type)) {
            pWeapon.reset(rs_knl::WeaponInstance::createInstance(pClass));
        }
        // The ped ignores the weapons that it can not hold
        if (!pWeapon || ped.numWeapons() >= rs_knl::WeaponHolder::kMaxHoldedWeapons) continue;
        pWeapon->setOwner(&ped);
        ped.addWeapon(pWeapon.release());
    }
    otherWeapons_ = std::move(available);
}

bool ModifyEntityAttributesCommand::isDriverChanged() const {
    return newAttrs_.pDriver != oldAttrs_.pDriver || newAttrs_.driverChoice == kNewDriver;
}

void ModifyEntityAttributesCommand::apply(const Attrs &attrs, bool isUndo) {
    if (!pObj_) return;

    if (auto *pPed = dynamic_cast<rs_knl::PedInstance*>(pObj_)) {
        pPed->setHealth(attrs.health);
        pPed->setDirection(attrs.direction);
        if (attrs.health <= 0) {
            pPed->playDeadAnimation();
        } else {
            pPed->playStandOrWalkAnimation();
        }

        pPed->setInitialLevelState(attrs.movementMode);
        if (pPed->type() != rs_knl::PedInstance::kPedTypeAgent) {
            pPed->setIpaPresetLock(IPAStim::Adrenaline, attrs.ipaAdrenaline);
            pPed->setIpaPresetLock(IPAStim::Intelligence, attrs.ipaIntelligence);
            pPed->setIpaPresetLock(IPAStim::Perception, attrs.ipaPerception);
        }
        if (pPed->type() == rs_knl::PedInstance::kPedTypeAgent && !pPed->isOurAgent()) {
            if (attrs.factionId >= 1 && attrs.factionId <= 7 && attrs.factionId != pPed->factionId()) {
                // After an undo, the agent already has its place in the squad
                if (pMission_ && pPed->id() / 8 != attrs.factionId) {
                    pMission_->allocateFactionSlot(attrs.factionId, pPed);
                }
            }
            pPed->setFactionId(attrs.factionId);
            if (isUndo) {
                static_cast<rs_knl::ModOwner &>(*pPed) = oldMods_;
                pPed->setCyberwareTier(oldCyberwareTier_);
            } else {
                oldMods_ = *pPed;
                oldCyberwareTier_ = pPed->cyberwareTier();
                if (pMission_ && pMission_->isHeaderControlledEnemyAgent(pPed)) {
                    pPed->applyCyberwareTier(pMission_->techLevel());
                }
            }
        }

        if (pMission_ && pPed->scriptSteps().empty()) {
            pPed->destroyAllActions(true);
            if (attrs.movementMode & LevelData::kPeopleStateWalking) {
                pPed->addToDefaultActions(new rs_knl::WalkToDirectionAction());
                pPed->addMovementAction(pPed->defaultAction(), false);
            }
        }

        if (pPed->isOurAgent() && pMission_) {
            size_t slot = (pPed->id() < 4) ? pPed->id() : 0;
            pMission_->setSquadSpawnPoint(slot, pPed->position(), attrs.direction);
        }

        // Sync static weapons for non-agent NPCs (Guards, Police, Criminals, Civilians)
        if (pPed->type() != rs_knl::PedInstance::kPedTypeAgent) {
            setWeapons(*pPed, attrs.weapons);
        }
    } else if (auto *pVeh = dynamic_cast<rs_knl::Vehicle*>(pObj_)) {
        pVeh->setHealth(attrs.health);
        pVeh->setDirection(attrs.direction);
        if (attrs.health <= 0) {
            pVeh->playAnimation(pVeh->burntAnimation());
        } else {
            pVeh->playAnimation(pVeh->regularAnimation());
        }

        if (isDriverChanged() && (pVeh->isCar() || pVeh->getType() == rs_knl::Vehicle::kVehicleTypeTrainHead)) {
            auto findExitPos = [&]() -> rs_knl::TilePoint {
                // Without a free tile around the vehicle, the driver stays where it is
                rs_knl::TilePoint exitPos = pVeh->position();
                static const int dirs[8][2] = {
                    { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 },
                    { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 }
                };
                for (int d = 0; d < 8; ++d) {
                    int tx = pVeh->tileX() + dirs[d][0];
                    int ty = pVeh->tileY() + dirs[d][1];
                    if (pMission_ && pMission_->isTileWalkable(tx, ty, pVeh->tileZ())) {
                        exitPos = rs_knl::TilePoint(tx, ty, pVeh->tileZ(), 128, 128, 0);
                        break;
                    }
                }
                return exitPos;
            };

            if (!isUndo) {
                rs_knl::PedInstance *oldDriver = pVeh->getDriver();
                pPreviousDriver_ = oldDriver;
                oldDriverRoute_.clear();
                if (oldDriver) {
                    oldDriverRoute_ = oldDriver->scriptSteps();
                    oldDriverPosition_ = oldDriver->position();
                }

                if (attrs.pDriver == nullptr && attrs.driverChoice != 1) {
                    if (oldDriver) {
                        oldDriverExitPos_ = findExitPos();
                        pVeh->setDriver(nullptr);
                        oldDriver->setPosition(oldDriverExitPos_);
                        oldDriver->clearScriptSteps();
                        rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, oldDriver);
                    }
                } else if (attrs.driverChoice == 1 && attrs.pDriver == nullptr) {
                    if (oldDriver && oldDriver != pSpawnedDriver_) {
                        oldDriverExitPos_ = findExitPos();
                        oldDriver->setPosition(oldDriverExitPos_);
                        oldDriver->clearScriptSteps();
                        rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, oldDriver);
                    }
                    if (spawnedDriverRemoval_.holdsObject()) {
                        spawnedDriverRemoval_.restore(*pMission_);
                    } else if (!pSpawnedDriver_ && pMission_) {
                        pSpawnedDriver_ = pMission_->spawnPed(
                            rs_knl::PedInstance::kPedTypeCivilian, pVeh->position(), static_cast<uint8_t>(pVeh->direction()));
                    }
                    if (pSpawnedDriver_) {
                        pVeh->setDriver(pSpawnedDriver_, true);
                        // The undo put it on the street before removing it
                        pSpawnedDriver_->setPosition(pVeh->position());
                        if (!oldDriverRoute_.empty() && pSpawnedDriver_->scriptSteps().empty()) {
                            pSpawnedDriver_->setScriptSteps(oldDriverRoute_);
                            rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, pSpawnedDriver_);
                        }
                    }
                } else if (attrs.pDriver != nullptr || attrs.driverChoice >= 2) {
                    if (oldDriver && oldDriver != attrs.pDriver) {
                        oldDriverExitPos_ = findExitPos();
                        oldDriver->setPosition(oldDriverExitPos_);
                        oldDriver->clearScriptSteps();
                        rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, oldDriver);
                    }
                    if (attrs.pDriver) {
                        newDriverPreviousRoute_ = attrs.pDriver->scriptSteps();
                        newDriverPosition_ = attrs.pDriver->position();
                        pVeh->setDriver(attrs.pDriver, true);
                        attrs.pDriver->setPosition(pVeh->position());
                        if (!oldDriverRoute_.empty() && newDriverPreviousRoute_.empty()) {
                            attrs.pDriver->setScriptSteps(oldDriverRoute_);
                            rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, attrs.pDriver);
                        }
                    }
                }
            } else {
                // Undoing back to oldAttrs
                if (pSpawnedDriver_) {
                    pVeh->setDriver(nullptr);
                    if (pMission_) spawnedDriverRemoval_.remove(*pMission_, pSpawnedDriver_);
                }
                if (newAttrs_.pDriver && newAttrs_.pDriver != pPreviousDriver_) {
                    newAttrs_.pDriver->setScriptSteps(newDriverPreviousRoute_);
                    rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, newAttrs_.pDriver);
                }
                if (attrs.pDriver) {
                    pVeh->setDriver(attrs.pDriver, true);
                    attrs.pDriver->setPosition(attrs.pDriver == pPreviousDriver_ ? oldDriverPosition_ : pVeh->position());
                    attrs.pDriver->setScriptSteps(oldDriverRoute_);
                    rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, attrs.pDriver);
                } else {
                    pVeh->setDriver(nullptr);
                    if (pPreviousDriver_) {
                        pPreviousDriver_->setScriptSteps(oldDriverRoute_);
                        rs_knl::MissionManager::buildScriptedActionsForPed(pMission_, pPreviousDriver_);
                    }
                }
                if (newAttrs_.pDriver && newAttrs_.pDriver != pPreviousDriver_) {
                    newAttrs_.pDriver->setPosition(newDriverPosition_);
                }
            }
        }
    } else if (auto *pStatic = dynamic_cast<rs_knl::Static*>(pObj_)) {
        if (!isUndo) oldBaseAnim_ = pStatic->baseAnim();
        pStatic->setHealth(attrs.health);
        pStatic->setOrientation(attrs.direction);
        if (isUndo) pStatic->setBaseAnim(oldBaseAnim_);
    }
}

std::string ModifyEntityAttributesCommand::description() const {
    if (dynamic_cast<rs_knl::PedInstance*>(pObj_)) return "Modify Pedestrian Attributes";
    if (dynamic_cast<rs_knl::Vehicle*>(pObj_)) return "Modify Vehicle Attributes";
    if (dynamic_cast<rs_knl::Static*>(pObj_)) return "Modify Static Attributes";
    return "Modify Entity Attributes";
}

// --- AddObjectiveCommand ---

AddObjectiveCommand::AddObjectiveCommand(rs_knl::Mission *pMission, const ObjectiveDialogData &data)
    : pMission_(pMission), data_(data) {}

bool AddObjectiveCommand::execute() {
    if (!pMission_) return false;
    rs_knl::ObjectiveDesc *obj = createObjectiveFromData(pMission_, data_);
    if (!obj) return false;
    pMission_->addObjective(obj);
    return true;
}

bool AddObjectiveCommand::undo() {
    if (!pMission_ || pMission_->numObjectives() == 0) return false;
    pMission_->removeObjective(pMission_->numObjectives() - 1);
    return true;
}

std::string AddObjectiveCommand::description() const {
    return "Add Objective";
}

// --- EditObjectiveCommand ---

EditObjectiveCommand::EditObjectiveCommand(rs_knl::Mission *pMission, size_t index,
                                           const ObjectiveDialogData &oldData,
                                           const ObjectiveDialogData &newData)
    : pMission_(pMission), index_(index), oldData_(oldData), newData_(newData) {}

bool EditObjectiveCommand::execute() {
    if (!pMission_ || index_ >= pMission_->numObjectives()) return false;
    rs_knl::ObjectiveDesc *newObj = createObjectiveFromData(pMission_, newData_);
    if (!newObj) return false;
    pMission_->replaceObjective(index_, newObj);
    return true;
}

bool EditObjectiveCommand::undo() {
    if (!pMission_ || index_ >= pMission_->numObjectives()) return false;
    rs_knl::ObjectiveDesc *oldObj = createObjectiveFromData(pMission_, oldData_);
    if (!oldObj) return false;
    pMission_->replaceObjective(index_, oldObj);
    return true;
}

std::string EditObjectiveCommand::description() const {
    return "Edit Objective";
}

// --- DeleteObjectiveCommand ---

DeleteObjectiveCommand::DeleteObjectiveCommand(rs_knl::Mission *pMission, size_t index, const ObjectiveDialogData &oldData)
    : pMission_(pMission), index_(index), oldData_(oldData) {}

bool DeleteObjectiveCommand::execute() {
    if (!pMission_ || index_ >= pMission_->numObjectives()) return false;
    pMission_->removeObjective(index_);
    return true;
}

bool DeleteObjectiveCommand::undo() {
    if (!pMission_) return false;
    rs_knl::ObjectiveDesc *oldObj = createObjectiveFromData(pMission_, oldData_);
    if (!oldObj) return false;
    pMission_->insertObjective(index_, oldObj);
    return true;
}

std::string DeleteObjectiveCommand::description() const {
    return "Delete Objective";
}

// --- ClearObjectivesCommand ---

ClearObjectivesCommand::ClearObjectivesCommand(rs_knl::Mission *pMission, const std::vector<ObjectiveDialogData> &oldDataList)
    : pMission_(pMission), oldDataList_(oldDataList) {}

bool ClearObjectivesCommand::execute() {
    if (!pMission_) return false;
    pMission_->clearObjectives();
    return true;
}

bool ClearObjectivesCommand::undo() {
    if (!pMission_) return false;
    pMission_->clearObjectives();
    for (const auto &d : oldDataList_) {
        rs_knl::ObjectiveDesc *obj = createObjectiveFromData(pMission_, d);
        if (obj) {
            pMission_->addObjective(obj);
        }
    }
    return true;
}

std::string ClearObjectivesCommand::description() const {
    return "Clear Objectives";
}

// --- EditAITacticsCommand ---

EditAITacticsCommand::EditAITacticsCommand(
    rs_knl::Mission *pMission,
    const LevelData::AITacticsBlock &oldTactics,
    const LevelData::AITacticsBlock &newTactics)
    : pMission_(pMission), oldTactics_(oldTactics), newTactics_(newTactics) {}

static void syncMissionCyberwareFromTactics(rs_knl::Mission *pMission, const LevelData::AITacticsBlock &tactics) {
    if (!pMission) return;
    int tier = std::clamp<int>(tactics.header.cyber_tier, 0, 3);
    pMission->setTechLevel(tier);
    for (size_t i = 0; i < pMission->numPeds(); ++i) {
        auto *pPed = pMission->ped(i);
        if (pPed && pPed->type() == rs_knl::PedInstance::kPedTypeAgent && !pPed->isOurAgent()) {
            pPed->applyCyberwareTier(pMission->isHeaderControlledEnemyAgent(pPed) ? tier : 0);
        }
    }
}

bool EditAITacticsCommand::execute() {
    if (!pMission_) return false;
    pMission_->tactics() = newTactics_;
    syncMissionCyberwareFromTactics(pMission_, newTactics_);
    return true;
}

bool EditAITacticsCommand::undo() {
    if (!pMission_) return false;
    pMission_->tactics() = oldTactics_;
    syncMissionCyberwareFromTactics(pMission_, oldTactics_);
    return true;
}

std::string EditAITacticsCommand::description() const {
    return "Edit Enemy Faction Properties";
}

// --- EditorCommandStack ---

EditorCommandStack::EditorCommandStack(size_t maxHistory) : maxHistory_(maxHistory) {}

bool EditorCommandStack::pushAndExecute(std::unique_ptr<IEditorCommand> cmd) {
    if (!cmd) return false;
    if (cmd->execute()) {
        redoStack_.clear();
        undoStack_.push_back({std::move(cmd), ++lastState_});
        if (undoStack_.size() > maxHistory_) {
            oldestState_ = undoStack_.front().state;
            undoStack_.erase(undoStack_.begin());
        }
        return true;
    }
    return false;
}

bool EditorCommandStack::undo() {
    if (undoStack_.empty()) return false;
    Entry entry = std::move(undoStack_.back());
    undoStack_.pop_back();
    if (entry.pCommand->undo()) {
        redoStack_.push_back(std::move(entry));
        return true;
    }
    return false;
}

bool EditorCommandStack::redo() {
    if (redoStack_.empty()) return false;
    Entry entry = std::move(redoStack_.back());
    redoStack_.pop_back();
    if (entry.pCommand->execute()) {
        undoStack_.push_back(std::move(entry));
        return true;
    }
    return false;
}

void EditorCommandStack::clear() {
    undoStack_.clear();
    redoStack_.clear();
    oldestState_ = ++lastState_;
    markSaved();
}

std::string EditorCommandStack::getUndoDescription() const {
    if (undoStack_.empty()) return "";
    return undoStack_.back().pCommand->description();
}

std::string EditorCommandStack::getRedoDescription() const {
    if (redoStack_.empty()) return "";
    return redoStack_.back().pCommand->description();
}

} // namespace rs_win_editor
