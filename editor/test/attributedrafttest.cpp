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

#include <catch2/catch_test_macros.hpp>

#include "attribute_draft.h"
#include "editing_scene.h"
#include "smallmission.h"
#include "rs-engine/appcontext.h"
#include "rs-kernel/mgr/weaponmanager.h"
#include "rs-kernel/model/leveldata.h"
#include "rs-kernel/model/vehicle.h"

using rs_imgui_editor::AttributeDraft;
using rs_imgui_editor::EditingScene;
using rs_knl::PedInstance;
using rs_knl::TilePoint;
using rs_knl::Weapon;
using namespace rs_win_editor;

TEST_CASE("The new attributes are kept until they are applied", "[editor][attributes]") {
    SmallMission mission;
    PedInstance *pPed = mission.addPed(PedInstance::kPedTypeCivilian, 4, 4);
    PedInstance *pOther = mission.addPed(PedInstance::kPedTypeGuard, 6, 6);
    pPed->setHealth(10);
    EditorCommandStack commands;
    EditingScene scene(commands);
    scene.setMission(mission.get(), 1);
    scene.setSelectedEntity(pPed);
    AttributeDraft draft;
    CHECK_FALSE(draft.isModified());
    draft.open(pPed);
    CHECK_FALSE(draft.isModified());
    draft.attributes().health = 20;
    CHECK(draft.isModified());
    CHECK(pPed->health() == 10);

    SECTION("Given up") {
        draft.discard();
        CHECK_FALSE(draft.isModified());
        CHECK(draft.attributes().health == 10);
        CHECK(commands.undoCount() == 0);
    }
    SECTION("Applied, then undone") {
        REQUIRE(scene.setAttributes(draft.attributes()));
        CHECK(pPed->health() == 20);
        draft.update(mission.get());
        CHECK_FALSE(draft.isModified());
        scene.undo();
        draft.update(mission.get());
        CHECK_FALSE(draft.isModified());
        CHECK(draft.attributes().health == 10);
        scene.redo();
        draft.update(mission.get());
        CHECK(draft.attributes().health == 20);
    }
    SECTION("Refused") {
        draft.attributes().health = 1000;
        CHECK_FALSE(scene.setAttributes(draft.attributes()));
        CHECK_FALSE(scene.takeProblem().empty());
        draft.update(mission.get());
        CHECK(draft.isModified());
        CHECK(pPed->health() == 10);
    }
    SECTION("A change of another entity keeps them") {
        scene.setSelectedEntity(pOther);
        EntityAttributes other = readAttributes(*pOther);
        other.direction = 64;
        REQUIRE(scene.setAttributes(other));
        draft.update(mission.get());
        CHECK(draft.isModified());
        CHECK(draft.attributes().health == 20);
    }
    SECTION("The entity is removed") {
        scene.deleteSelection();
        draft.update(mission.get());
        CHECK(draft.entity() == nullptr);
        CHECK_FALSE(draft.isModified());
        CHECK(draft.fields().isEmpty());
    }
    SECTION("The mission is closed") {
        draft.update(nullptr);
        CHECK(draft.entity() == nullptr);
    }
    SECTION("A route decides how a character moves") {
        CHECK(draft.fields().movement);
        rs_knl::ScriptStep step;
        step.type = LevelData::kScenarioTypeGoto;
        step.targetPos = rs_knl::TilePoint(5, 5, 1);
        pPed->addScriptStep(step);
        draft.update(mission.get());
        CHECK_FALSE(draft.fields().movement);
        CHECK(draft.attributes().health == 20);
    }
}

TEST_CASE("A driver that the history removes is not chosen any more", "[editor][attributes]") {
    SmallMission mission;
    EditorCommandStack commands;
    EditingScene scene(commands);
    scene.setMission(mission.get(), 1);
    auto place = [&](EntityKind kind, const TilePoint &position) {
        EntityPlacement placement;
        placement.pTemplate = &entityTemplates(kind).front();
        placement.isPlayerAgent = false;
        std::string problem;
        auto *pEntity = placeEntity(commands, *mission.get(), placement, position, problem);
        REQUIRE(pEntity != nullptr);
        return pEntity;
    };
    auto *pCar = dynamic_cast<rs_knl::Vehicle *>(place(EntityKind::Vehicle, TilePoint(8, 8, 1)));
    auto *pPed = dynamic_cast<PedInstance *>(place(EntityKind::Actor, TilePoint(5, 5, 1)));
    REQUIRE((pCar && pPed));
    scene.setSelectedEntity(pCar);
    AttributeDraft draft;
    draft.open(pCar);
    draft.attributes().health = 9;
    draft.attributes().pDriver = pPed;
    draft.attributes().driverChoice = ModifyEntityAttributesCommand::kExistingDriver;
    draft.update(mission.get());
    CHECK(draft.attributes().pDriver == pPed);

    scene.undo();
    draft.update(mission.get());
    CHECK(draft.entity() == pCar);
    CHECK(draft.attributes().pDriver == nullptr);
    CHECK(draft.attributes().driverChoice == ModifyEntityAttributesCommand::kNoDriver);
    CHECK(draft.attributes().health == 9);
}

TEST_CASE("Adding a removed weapon again is not a change", "[editor][attributes]") {
    rs_eng::AppContext appContext;
    rs_knl::WeaponManager weaponManager;
    weaponManager.reset();
    SmallMission mission;
    PedInstance *pGuard = mission.addPed(PedInstance::kPedTypeGuard, 4, 4);
    for (const Weapon::WeaponType type : { Weapon::Uzi, Weapon::Laser }) {
        pGuard->addWeapon(rs_knl::WeaponInstance::createInstance(weaponManager.getWeapon(type)));
    }
    AttributeDraft draft;
    draft.open(pGuard);
    draft.setWeapon(Weapon::Uzi, false);
    CHECK(draft.isModified());
    draft.setWeapon(Weapon::Uzi, true);
    CHECK_FALSE(draft.isModified());
    draft.setWeapon(Weapon::Pistol, true);
    CHECK(draft.isModified());
    CHECK(draft.attributes().weapons == std::vector<Weapon::WeaponType>{ Weapon::Uzi, Weapon::Laser, Weapon::Pistol });
}

TEST_CASE("The same weapon twice is given back", "[editor][attributes]") {
    rs_eng::AppContext appContext;
    rs_knl::WeaponManager weaponManager;
    weaponManager.reset();
    SmallMission mission;
    PedInstance *pGuard = mission.addPed(PedInstance::kPedTypeGuard, 4, 4);
    for (int i = 0; i < 2; ++i) pGuard->addWeapon(rs_knl::WeaponInstance::createInstance(weaponManager.getWeapon(Weapon::Uzi)));
    AttributeDraft draft;
    draft.open(pGuard);
    draft.setWeapon(Weapon::Uzi, false);
    CHECK(draft.attributes().weapons.empty());
    draft.setWeapon(Weapon::Uzi, true);
    CHECK_FALSE(draft.isModified());
}

TEST_CASE("The draft of a vehicle follows its driver", "[editor][attributes]") {
    SmallMission mission;
    EditorCommandStack commands;
    EditingScene scene(commands);
    scene.setMission(mission.get(), 1);
    std::string problem;
    const auto *pCarTemplate = &entityTemplates(EntityKind::Vehicle).front();
    auto *pCar = dynamic_cast<rs_knl::Vehicle *>(placeEntity(commands, *mission.get(), { pCarTemplate }, rs_knl::TilePoint(5, 5, 1), problem));
    REQUIRE(pCar != nullptr);
    PedInstance *pGuard = mission.addPed(PedInstance::kPedTypeGuard, 6, 6);
    pGuard->setHealth(10);
    AttributeDraft draft;
    draft.open(pCar);
    draft.attributes().driverChoice = ModifyEntityAttributesCommand::kExistingDriver;
    draft.attributes().pDriver = pGuard;
    scene.setSelectedEntity(pCar);
    REQUIRE(scene.setAttributes(draft.attributes()));
    draft.update(mission.get());
    CHECK_FALSE(draft.isModified());

    // Without its driver, the vehicle is not the one that the user was changing
    draft.attributes().health = 7;
    scene.setSelectedEntity(pGuard);
    scene.deleteSelection();
    draft.update(mission.get());
    CHECK_FALSE(draft.isModified());
    CHECK(draft.entity() == pCar);
    CHECK(draft.attributes().pDriver == nullptr);
    scene.undo();
    draft.update(mission.get());
    CHECK(draft.attributes().pDriver == pGuard);
}
