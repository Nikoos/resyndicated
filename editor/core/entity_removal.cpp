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

#include "entity_removal.h"

#include <algorithm>

#include "rs-kernel/mgr/missionmanager.h"
#include "rs-kernel/model/objectivedesc.h"
#include "rs-kernel/model/squad.h"

namespace rs_win_editor {

namespace {

//! Returns the indexes of the objectives which target the object
std::vector<size_t> findObjectives(rs_knl::Mission &mission, const rs_knl::MapObject *pObject) {
    std::vector<size_t> indexes;
    for (size_t i = 0; i < mission.numObjectives(); ++i) {
        auto *pObjective = dynamic_cast<rs_knl::TargetObjective *>(mission.objective(i));
        if (pObjective && pObjective->target() == pObject) {
            indexes.push_back(i);
        }
    }
    return indexes;
}

void restoreObjectives(rs_knl::Mission &mission, const std::vector<size_t> &indexes, rs_knl::MapObject *pObject) {
    for (size_t index : indexes) {
        if (index >= mission.numObjectives()) {
            continue;
        }
        if (auto *pObjective = dynamic_cast<rs_knl::TargetObjective *>(mission.objective(index))) {
            pObjective->setTarget(pObject);
        }
    }
}

} // namespace

// --- RouteAdjustment ---

void RouteAdjustment::apply(rs_knl::Mission &mission, uint8_t stepType, size_t index) {
    const int removed = static_cast<int>(index);
    for (size_t i = 0; i < mission.numPeds(); ++i) {
        rs_knl::PedInstance *pPed = mission.ped(i);
        const std::vector<rs_knl::ScriptStep> &oldSteps = pPed->scriptSteps();
        std::vector<rs_knl::ScriptStep> steps;
        bool hasChanged = false;
        for (rs_knl::ScriptStep step : oldSteps) {
            if (step.type == stepType && step.targetEntityId >= removed) {
                hasChanged = true;
                if (step.targetEntityId == removed) continue;
                --step.targetEntityId;
            }
            steps.push_back(step);
        }
        if (!hasChanged) continue;

        oldRoutes_.push_back({ pPed, oldSteps });
        // There is nothing to repeat any more if only the loop is left
        if (std::all_of(steps.begin(), steps.end(), [](const auto &step) { return step.type == LevelData::kScenarioTypeReset; })) {
            steps.clear();
        }
        pPed->setScriptSteps(steps);
        rs_knl::MissionManager::buildScriptedActionsForPed(&mission, pPed);
    }
}

void RouteAdjustment::revert(rs_knl::Mission &mission) {
    for (const auto &[pPed, steps] : oldRoutes_) {
        pPed->setScriptSteps(steps);
        rs_knl::MissionManager::buildScriptedActionsForPed(&mission, pPed);
    }
    oldRoutes_.clear();
}

// --- PedRemoval ---

bool PedRemoval::remove(rs_knl::Mission &mission, rs_knl::PedInstance *pPed) {
    size_t index = 0;
    while (index < mission.numPeds() && mission.ped(index) != pPed) {
        ++index;
    }
    if (!pPed || index == mission.numPeds()) {
        return false;
    }

    index_ = index;
    position_ = pPed->position();
    direction_ = pPed->direction();
    pVehicle_ = pPed->inVehicle();
    isDriver_ = pVehicle_ && pVehicle_->getDriver() == pPed;
    squadSlot_ = -1;
    if (rs_knl::Squad *pSquad = mission.getSquad()) {
        for (size_t slot = 0; slot < rs_knl::Squad::kMaxSlot; ++slot) {
            if (pSquad->member(slot) == pPed) {
                squadSlot_ = static_cast<int>(slot);
            }
        }
    }
    objectives_ = findObjectives(mission, pPed);
    pPed_ = mission.releasePed(pPed);
    routes_.apply(mission, LevelData::kScenarioTypeFollowPed, index_);
    return pPed_ != nullptr;
}

bool PedRemoval::restore(rs_knl::Mission &mission) {
    if (!pPed_) {
        return false;
    }
    rs_knl::PedInstance *pPed = pPed_.get();
    mission.insertPed(index_, std::move(pPed_));

    if (squadSlot_ >= 0) {
        mission.getSquad()->setMember(static_cast<size_t>(squadSlot_), pPed);
    }
    if (pVehicle_) {
        // A car would take its first passenger as its driver
        pVehicle_->Vehicle::addPassenger(pPed);
        if (isDriver_) {
            pVehicle_->setDriver(pPed);
        }
    }
    pPed->setPosition(position_);
    pPed->setDirection(direction_);
    restoreObjectives(mission, objectives_, pPed);
    routes_.revert(mission);
    return true;
}

// --- VehicleRemoval ---

bool VehicleRemoval::remove(rs_knl::Mission &mission, rs_knl::Vehicle *pVehicle) {
    size_t index = 0;
    while (index < mission.numVehicles() && mission.vehicle(index) != pVehicle) {
        ++index;
    }
    if (!pVehicle || index == mission.numVehicles()) {
        return false;
    }

    index_ = index;
    pPreviousPart_ = nullptr;
    for (size_t i = 0; i < mission.numVehicles(); ++i) {
        auto *pPart = dynamic_cast<rs_knl::TrainBody *>(mission.vehicle(i));
        if (pPart && pPart->getNext() == pVehicle) {
            pPreviousPart_ = pPart;
        }
    }
    pDriver_ = pVehicle->getDriver();
    passengers_.clear();
    for (rs_knl::PedInstance *pPed : pVehicle->passengers()) {
        passengers_.emplace_back(pPed, pPed->position());
    }
    objectives_ = findObjectives(mission, pVehicle);
    pVehicle_ = mission.releaseVehicle(pVehicle);
    return pVehicle_ != nullptr;
}

bool VehicleRemoval::restore(rs_knl::Mission &mission) {
    if (!pVehicle_) {
        return false;
    }
    rs_knl::Vehicle *pVehicle = pVehicle_.get();
    mission.insertVehicle(index_, std::move(pVehicle_));

    if (pPreviousPart_) {
        // The vehicle kept its own link to the next part
        pPreviousPart_->setNext(dynamic_cast<rs_knl::TrainBody *>(pVehicle));
    }
    for (const auto &[pPed, position] : passengers_) {
        pVehicle->Vehicle::addPassenger(pPed);
        pPed->setPosition(position);
    }
    if (pDriver_) {
        pVehicle->setDriver(pDriver_);
    }
    restoreObjectives(mission, objectives_, pVehicle);
    return true;
}

// --- StaticRemoval ---

bool StaticRemoval::remove(rs_knl::Mission &mission, rs_knl::Static *pStatic) {
    size_t index = 0;
    while (index < mission.numStatics() && mission.statics(index) != pStatic) {
        ++index;
    }
    index_ = index;
    pStatic_ = mission.releaseStatic(pStatic);
    return pStatic_ != nullptr;
}

bool StaticRemoval::restore(rs_knl::Mission &mission) {
    if (!pStatic_) {
        return false;
    }
    mission.insertStatic(index_, std::move(pStatic_));
    return true;
}

// --- WeaponRemoval ---

bool WeaponRemoval::remove(rs_knl::Mission &mission, rs_knl::WeaponInstance *pWeapon) {
    size_t index = 0;
    while (index < mission.numWeaponsOnGround() && mission.weaponOnGround(index) != pWeapon) {
        ++index;
    }
    index_ = index;
    objectives_ = findObjectives(mission, pWeapon);
    pWeapon_ = mission.releaseGroundWeapon(pWeapon);
    if (!pWeapon_) return false;
    routes_.apply(mission, LevelData::kScenarioTypeUseObject, index_);
    return true;
}

bool WeaponRemoval::restore(rs_knl::Mission &mission) {
    if (!pWeapon_) {
        return false;
    }
    rs_knl::WeaponInstance *pWeapon = pWeapon_.get();
    mission.insertGroundWeapon(index_, std::move(pWeapon_));
    restoreObjectives(mission, objectives_, pWeapon);
    routes_.revert(mission);
    return true;
}

} // namespace rs_win_editor
