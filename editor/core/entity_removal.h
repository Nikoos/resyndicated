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

#ifndef EDITOR_ENTITY_REMOVAL_H
#define EDITOR_ENTITY_REMOVAL_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "rs-kernel/model/mission.h"
#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/train.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"

namespace rs_win_editor {

//! The steps of the routes give the target of an action by its index in the mission, which changes
//! when another object is removed
class RouteAdjustment {
public:
    //! Must be called after the removal. The steps that need the removed object are removed as well.
    void apply(rs_knl::Mission &mission, uint8_t stepType, size_t index);
    //! Must be called once the object is back
    void revert(rs_knl::Mission &mission);

private:
    std::vector<std::pair<rs_knl::PedInstance *, std::vector<rs_knl::ScriptStep>>> oldRoutes_;
};

/*!
 * These classes take an object out of a mission and put it back, with its place
 * in the list and its links to the other objects.
 *
 * The object is kept alive in between. The commands of the undo history hold
 * plain pointers to the objects they changed: creating a copy on undo would
 * leave the older commands with a pointer to a destroyed object.
 */
class PedRemoval {
public:
    //! \return false if the ped is not in the mission
    bool remove(rs_knl::Mission &mission, rs_knl::PedInstance *pPed);
    //! \return false if there is nothing to put back
    bool restore(rs_knl::Mission &mission);
    //! Returns true between a removal and a restoration
    bool holdsObject() const { return pPed_ != nullptr; }

private:
    std::unique_ptr<rs_knl::PedInstance> pPed_;
    size_t index_{0};
    //! Leaving a vehicle or the squad moves the ped
    rs_knl::TilePoint position_;
    int direction_{0};
    rs_knl::Vehicle *pVehicle_{nullptr};
    bool isDriver_{false};
    //! Slot in the squad, or -1
    int squadSlot_{-1};
    std::vector<size_t> objectives_;
    RouteAdjustment routes_;
};

//! See PedRemoval
class VehicleRemoval {
public:
    bool remove(rs_knl::Mission &mission, rs_knl::Vehicle *pVehicle);
    bool restore(rs_knl::Mission &mission);
    bool holdsObject() const { return pVehicle_ != nullptr; }

private:
    std::unique_ptr<rs_knl::Vehicle> pVehicle_;
    size_t index_{0};
    //! The part of the train which pulls this one
    rs_knl::TrainBody *pPreviousPart_{nullptr};
    rs_knl::PedInstance *pDriver_{nullptr};
    //! The passengers, driver included, and where they were
    std::vector<std::pair<rs_knl::PedInstance *, rs_knl::TilePoint>> passengers_;
    std::vector<size_t> objectives_;
};

//! See PedRemoval
class StaticRemoval {
public:
    bool remove(rs_knl::Mission &mission, rs_knl::Static *pStatic);
    bool restore(rs_knl::Mission &mission);
    bool holdsObject() const { return pStatic_ != nullptr; }

private:
    std::unique_ptr<rs_knl::Static> pStatic_;
    size_t index_{0};
};

//! See PedRemoval
class WeaponRemoval {
public:
    bool remove(rs_knl::Mission &mission, rs_knl::WeaponInstance *pWeapon);
    bool restore(rs_knl::Mission &mission);
    bool holdsObject() const { return pWeapon_ != nullptr; }

private:
    std::unique_ptr<rs_knl::WeaponInstance> pWeapon_;
    size_t index_{0};
    std::vector<size_t> objectives_;
    RouteAdjustment routes_;
};

} // namespace rs_win_editor

#endif // EDITOR_ENTITY_REMOVAL_H
