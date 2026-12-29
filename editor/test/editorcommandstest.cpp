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
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <vector>

#include "editor_commands.h"
#include "ai_tactics.h"
#include "testcase.h"
#include "rs-engine/appcontext.h"
#include "rs-engine/system/system.h"
#include "rs-kernel/mgr/missionmanager.h"
#include "rs-engine/gfx/animationmanager.h"
#include "rs-engine/gfx/animationloader.h"
#include "rs-kernel/mgr/agentmanager.h"
#include "rs-kernel/mgr/weaponmanager.h"
#include "rs-kernel/mgr/modmanager.h"
#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"
#include "rs-kernel/model/leveldata.h"
#include "rs-kernel/model/objectivedesc.h"
#include "rs-kernel/model/train.h"
#include "rs-kernel/ia/actions.h"
#include "rs-utils/common.h"

TEST_CASE("Editor Commands for Vehicles and Routes", "[editor][commands][vehicle][requires-data]") {
    rs_eng::AppContext ctx;
    auto pSys = rs_eng::System::createSystem();
    initTestDataFolders();
    rs_eng::AnimationManager animMgr;
    rs_eng::OriginalFilesAnimationLoader animLoader;
    animLoader.loadAnimations(animMgr);
    rs_knl::ModManager modMgr;
    modMgr.reset();
    rs_knl::WeaponManager weaponMgr;
    weaponMgr.reset();
    rs_knl::AgentManager agentMgr;
    agentMgr.setModManager(&modMgr);
    agentMgr.setWeaponManager(&weaponMgr);
    agentMgr.reset();
    rs_eng::TileManager tileMgr;
    REQUIRE(tileMgr.loadTiles());
    rs_knl::MissionManager misMgr(&tileMgr);

    SECTION("DeleteVehicleCommand route pruning, index shifting, and driver handling") {
        LevelData::LevelDataAll ld;
        REQUIRE(misMgr.load_level_data(1, ld));
        rs_knl::Mission *m = misMgr.create_mission(ld);
        REQUIRE(m != nullptr);
        REQUIRE(m->buildNavigationGraph());

        // Spawn Vehicle 0 (Regular car)
        rs_knl::TilePoint v0Pos(20, 20, 1);
        rs_knl::Vehicle *v0 = m->spawnVehicle(rs_knl::Vehicle::kVehicleTypeRegularCar, v0Pos, 0, 100);
        REQUIRE(v0 != nullptr);

        // Spawn Vehicle 1 (Police car)
        rs_knl::TilePoint v1Pos(25, 25, 1);
        rs_knl::Vehicle *v1 = m->spawnVehicle(rs_knl::Vehicle::kVehicleTypePolice, v1Pos, 0, 120);
        REQUIRE(v1 != nullptr);

        size_t v0Idx = 0;
        while (v0Idx < m->numVehicles() && m->vehicle(v0Idx) != v0) ++v0Idx;
        REQUIRE(v0Idx < m->numVehicles());

        size_t v1Idx = 0;
        while (v1Idx < m->numVehicles() && m->vehicle(v1Idx) != v1) ++v1Idx;
        REQUIRE(v1Idx < m->numVehicles());
        REQUIRE(v0Idx < v1Idx);

        // Setup Driver (Ped 4) for Vehicle 0
        rs_knl::PedInstance *pDriver = m->ped(4);
        REQUIRE(pDriver != nullptr);
        pDriver->clearScriptSteps();
        v0->setDriver(pDriver);
        pDriver->putInVehicle(v0);

        // Driver route: 2 driving waypoints
        rs_knl::ScriptStep driveStep1;
        driveStep1.type = LevelData::kScenarioTypeGoto;
        driveStep1.targetPos = rs_knl::TilePoint(22, 20, 1);
        pDriver->addScriptStep(driveStep1);

        rs_knl::ScriptStep driveStep2;
        driveStep2.type = LevelData::kScenarioTypeGoto;
        driveStep2.targetPos = rs_knl::TilePoint(24, 20, 1);
        pDriver->addScriptStep(driveStep2);

        REQUIRE(pDriver->scriptSteps().size() == 2);

        // Setup Passenger (Ped 5) taking a trip in Vehicle 0:
        // Step 0: Walk to car
        // Step 1: Board Vehicle v0Idx
        // Step 2: In-car waypoint 1
        // Step 3: In-car waypoint 2
        // Step 4: Alight Vehicle
        // Step 5: Walk to destination
        rs_knl::PedInstance *pPassenger = m->ped(5);
        REQUIRE(pPassenger != nullptr);
        pPassenger->clearScriptSteps();

        rs_knl::ScriptStep stepWalkPre;
        stepWalkPre.type = LevelData::kScenarioTypeGoto;
        stepWalkPre.targetPos = rs_knl::TilePoint(10, 10, 1);
        pPassenger->addScriptStep(stepWalkPre);

        rs_knl::ScriptStep stepBoard;
        stepBoard.type = LevelData::kScenarioTypeUseVehicle;
        stepBoard.targetEntityId = static_cast<int>(v0Idx);
        pPassenger->addScriptStep(stepBoard);

        rs_knl::ScriptStep stepDriveA;
        stepDriveA.type = LevelData::kScenarioTypeGoto;
        stepDriveA.targetPos = rs_knl::TilePoint(22, 20, 1);
        pPassenger->addScriptStep(stepDriveA);

        rs_knl::ScriptStep stepDriveB;
        stepDriveB.type = LevelData::kScenarioTypeGoto;
        stepDriveB.targetPos = rs_knl::TilePoint(24, 20, 1);
        pPassenger->addScriptStep(stepDriveB);

        rs_knl::ScriptStep stepAlight;
        stepAlight.type = LevelData::kScenarioTypeLeaveVehicle;
        pPassenger->addScriptStep(stepAlight);

        rs_knl::ScriptStep stepWalkPost;
        stepWalkPost.type = LevelData::kScenarioTypeGoto;
        stepWalkPost.targetPos = rs_knl::TilePoint(30, 30, 1);
        pPassenger->addScriptStep(stepWalkPost);

        REQUIRE(pPassenger->scriptSteps().size() == 6);

        // Setup Ped 6 using Vehicle 1 (v1Idx)
        rs_knl::PedInstance *pOtherPed = m->ped(6);
        REQUIRE(pOtherPed != nullptr);
        pOtherPed->clearScriptSteps();

        rs_knl::ScriptStep stepOtherBoard;
        stepOtherBoard.type = LevelData::kScenarioTypeUseVehicle;
        stepOtherBoard.targetEntityId = static_cast<int>(v1Idx);
        pOtherPed->addScriptStep(stepOtherBoard);

        rs_knl::ScriptStep stepOtherAlight;
        stepOtherAlight.type = LevelData::kScenarioTypeLeaveVehicle;
        pOtherPed->addScriptStep(stepOtherAlight);

        REQUIRE(pOtherPed->scriptSteps().size() == 2);
        REQUIRE(pOtherPed->scriptSteps()[0].targetEntityId == static_cast<int>(v1Idx));

        size_t origVehCount = m->numVehicles();

        // Execute DeleteVehicleCommand on Vehicle 0
        rs_win_editor::DeleteVehicleCommand delCmd(m, v0);
        bool execSuccess = delCmd.execute();
        REQUIRE(execSuccess);

        // Verify vehicle count decreased
        REQUIRE(m->numVehicles() == origVehCount - 1);

        // Verify driver was detached and driving route cleared
        CHECK(pDriver->inVehicle() == nullptr);
        CHECK(pDriver->scriptSteps().empty());

        // Verify passenger's in-vehicle route block (steps 1..4) was cleanly removed!
        // Remaining steps should be only stepWalkPre and stepWalkPost (size 2).
        REQUIRE(pPassenger->scriptSteps().size() == 2);
        CHECK(pPassenger->scriptSteps()[0].type == LevelData::kScenarioTypeGoto);
        CHECK(pPassenger->scriptSteps()[0].targetPos.tx == 10);
        CHECK(pPassenger->scriptSteps()[1].type == LevelData::kScenarioTypeGoto);
        CHECK(pPassenger->scriptSteps()[1].targetPos.tx == 30);

        // Verify other ped's targetEntityId was shifted down from v1Idx to v1Idx - 1!
        REQUIRE(pOtherPed->scriptSteps().size() == 2);
        CHECK(pOtherPed->scriptSteps()[0].targetEntityId == static_cast<int>(v1Idx - 1));

        // Now test Undo
        bool undoSuccess = delCmd.undo();
        REQUIRE(undoSuccess);

        // Verify vehicle count restored
        REQUIRE(m->numVehicles() == origVehCount);

        // Verify vehicle 0 restored at exact slot v0Idx
        rs_knl::Vehicle *restoredV0 = m->vehicle(v0Idx);
        REQUIRE(restoredV0 != nullptr);
        CHECK(restoredV0->getDriver() == pDriver);
        CHECK(pDriver->inVehicle() == restoredV0);

        // Verify driver's route restored
        REQUIRE(pDriver->scriptSteps().size() == 2);
        CHECK(pDriver->scriptSteps()[0].targetPos.tx == 22);
        CHECK(pDriver->scriptSteps()[1].targetPos.tx == 24);

        // Verify passenger's full route restored
        REQUIRE(pPassenger->scriptSteps().size() == 6);
        CHECK(pPassenger->scriptSteps()[0].type == LevelData::kScenarioTypeGoto);
        CHECK(pPassenger->scriptSteps()[1].type == LevelData::kScenarioTypeUseVehicle);
        CHECK(pPassenger->scriptSteps()[1].targetEntityId == static_cast<int>(v0Idx));
        CHECK(pPassenger->scriptSteps()[4].type == LevelData::kScenarioTypeLeaveVehicle);
        CHECK(pPassenger->scriptSteps()[5].type == LevelData::kScenarioTypeGoto);

        // Verify other ped's targetEntityId restored to v1Idx
        REQUIRE(pOtherPed->scriptSteps().size() == 2);
        CHECK(pOtherPed->scriptSteps()[0].targetEntityId == static_cast<int>(v1Idx));

        misMgr.destroyMission();
    }

    SECTION("ModifyEntityAttributesCommand driver assignment and route transfer") {
        LevelData::LevelDataAll ld;
        REQUIRE(misMgr.load_level_data(1, ld));
        rs_knl::Mission *m = misMgr.create_mission(ld);
        REQUIRE(m != nullptr);
        REQUIRE(m->buildNavigationGraph());

        rs_knl::TilePoint vPos(20, 20, 1);
        rs_knl::Vehicle *v = m->spawnVehicle(rs_knl::Vehicle::kVehicleTypeRegularCar, vPos, 0, 100);
        REQUIRE(v != nullptr);

        rs_knl::PedInstance *pDriverA = m->ped(4);
        rs_knl::PedInstance *pDriverB = m->ped(5);
        REQUIRE(pDriverA != nullptr);
        REQUIRE(pDriverB != nullptr);
        pDriverA->clearScriptSteps();
        pDriverB->clearScriptSteps();

        v->setDriver(pDriverA);
        pDriverA->putInVehicle(v);

        // Add route to driver A
        rs_knl::ScriptStep step1;
        step1.type = LevelData::kScenarioTypeGoto;
        step1.targetPos = rs_knl::TilePoint(22, 20, 1);
        pDriverA->addScriptStep(step1);

        rs_knl::ScriptStep step2;
        step2.type = LevelData::kScenarioTypeGoto;
        step2.targetPos = rs_knl::TilePoint(24, 20, 1);
        pDriverA->addScriptStep(step2);

        REQUIRE(pDriverA->scriptSteps().size() == 2);
        REQUIRE(pDriverB->scriptSteps().empty());

        // 1. Detach driver (change driver to nullptr)
        rs_win_editor::ModifyEntityAttributesCommand::Attrs oldAttrs;
        oldAttrs.health = v->health();
        oldAttrs.direction = v->direction();
        oldAttrs.pDriver = pDriverA;

        rs_win_editor::ModifyEntityAttributesCommand::Attrs newAttrsNoDriver = oldAttrs;
        newAttrsNoDriver.pDriver = nullptr;

        rs_win_editor::ModifyEntityAttributesCommand detachCmd(m, v, oldAttrs, newAttrsNoDriver);
        bool detachOk = detachCmd.execute();
        REQUIRE(detachOk);

        CHECK(v->getDriver() == nullptr);
        CHECK(pDriverA->inVehicle() == nullptr);
        CHECK(pDriverA->scriptSteps().empty()); // Route cleared so former driver does not wander

        // Undo detach
        bool undoDetachOk = detachCmd.undo();
        REQUIRE(undoDetachOk);

        CHECK(v->getDriver() == pDriverA);
        CHECK(pDriverA->inVehicle() == v);
        REQUIRE(pDriverA->scriptSteps().size() == 2); // Route restored

        // 2. Reassign driver from Driver A to Driver B
        rs_win_editor::ModifyEntityAttributesCommand::Attrs newAttrsDriverB = oldAttrs;
        newAttrsDriverB.pDriver = pDriverB;

        rs_win_editor::ModifyEntityAttributesCommand reassignCmd(m, v, oldAttrs, newAttrsDriverB);
        bool reassignOk = reassignCmd.execute();
        REQUIRE(reassignOk);

        CHECK(v->getDriver() == pDriverB);
        CHECK(pDriverB->inVehicle() == v);
        CHECK(pDriverA->inVehicle() == nullptr);
        CHECK(pDriverA->scriptSteps().empty()); // Old driver's route cleared
        REQUIRE(pDriverB->scriptSteps().size() == 2); // New driver inherited vehicle route!
        CHECK(pDriverB->scriptSteps()[0].targetPos.tx == 22);

        // Undo reassignment
        bool undoReassignOk = reassignCmd.undo();
        REQUIRE(undoReassignOk);

        CHECK(v->getDriver() == pDriverA);
        CHECK(pDriverA->inVehicle() == v);
        CHECK(pDriverB->inVehicle() == nullptr);
        REQUIRE(pDriverA->scriptSteps().size() == 2); // Driver A route restored
        CHECK(pDriverB->scriptSteps().empty());       // Driver B route cleared back to original empty

        misMgr.destroyMission();
    }

    SECTION("SpawnPedCommand and DeletePedCommand for Player's Agents") {
        LevelData::LevelDataAll ld;
        REQUIRE(misMgr.load_level_data(1, ld));
        rs_knl::Mission *m = misMgr.create_mission(ld);
        REQUIRE(m != nullptr);
        REQUIRE(m->buildNavigationGraph());

        int initialPlayerAgents = m->countPlayerAgents();
        REQUIRE(initialPlayerAgents == 4);

        // Delete player agent slot 1
        rs_knl::PedInstance *pAgent1 = nullptr;
        for (size_t i = 0; i < m->numPeds(); ++i) {
            auto *p = m->ped(i);
            if (p && p->isOurAgent() && p->id() == 1) {
                pAgent1 = p;
                break;
            }
        }
        REQUIRE(pAgent1 != nullptr);

        rs_win_editor::DeletePedCommand delCmd(m, pAgent1);
        REQUIRE(delCmd.execute());
        CHECK(m->countPlayerAgents() == 3);
        CHECK(m->findNextFreePlayerSlot() == 1);
        CHECK(m->getSquadSpawnPoint(1).tx == -1);

        // Spawn player agent into slot 1 using SpawnPedCommand
        rs_knl::TilePoint spawnPos(15, 25, 2);
        rs_win_editor::SpawnPedCommand spawnCmd(
            m, rs_knl::PedInstance::kPedTypeAgent, spawnPos, 96, 1,
            0x10, 0, true, 1);
        REQUIRE(spawnCmd.execute());
        CHECK(m->countPlayerAgents() == 4);
        CHECK(m->findNextFreePlayerSlot() == -1);
        rs_knl::PedInstance *spawnedPed = spawnCmd.getSpawnedPed();
        REQUIRE(spawnedPed != nullptr);
        CHECK(spawnedPed->isOurAgent());
        CHECK(spawnedPed->id() == 1);
        CHECK(spawnedPed->direction() == 96);
        CHECK(m->getSquadSpawnPoint(1).tx == 15);
        CHECK(m->getSquadSpawnPoint(1).ty == 25);
        CHECK(m->getSquadSpawnPoint(1).tz == 2);
        CHECK(spawnedPed->tileZ() == 2);

        // Undo spawn
        REQUIRE(spawnCmd.undo());
        CHECK(m->countPlayerAgents() == 3);
        CHECK(m->findNextFreePlayerSlot() == 1);
        CHECK(m->getSquadSpawnPoint(1).tx == -1);

        // Redo spawn
        REQUIRE(spawnCmd.execute());
        CHECK(m->countPlayerAgents() == 4);
        CHECK(m->findNextFreePlayerSlot() == -1);

        misMgr.destroyMission();
    }

    SECTION("Mission 1 deleting and re-adding player agents preserves walkable layer") {
        LevelData::LevelDataAll ld;
        REQUIRE(misMgr.load_level_data(1, ld));
        rs_knl::Mission *m = misMgr.create_mission(ld);
        REQUIRE(m != nullptr);
        REQUIRE(m->buildNavigationGraph());

        // Verify initial squad agents are at tz=2 and on walkable tiles
        for (size_t i = 0; i < 4; ++i) {
            rs_knl::PedInstance *p = m->ped(i);
            REQUIRE(p != nullptr);
            REQUIRE(p->isOurAgent());
            CHECK(p->tileZ() == 2);
            CHECK(m->isTileWalkable(p->tileX(), p->tileY(), p->tileZ()));
        }

        // Delete player agent 0
        rs_knl::PedInstance *p0 = m->ped(0);
        rs_knl::TilePoint origPos = p0->position();
        uint8_t origDir = p0->direction();
        rs_win_editor::DeletePedCommand delCmd(m, p0);
        REQUIRE(delCmd.execute());
        CHECK(m->countPlayerAgents() == 3);
        CHECK(m->findNextFreePlayerSlot() == 0);

        // Re-spawn player agent 0 at origPos (tz=2) using SpawnPedCommand
        rs_win_editor::SpawnPedCommand spawnCmd(
            m, rs_knl::PedInstance::kPedTypeAgent, origPos, origDir, 1,
            0x10, 0, true, 0);
        REQUIRE(spawnCmd.execute());
        CHECK(m->countPlayerAgents() == 4);

        rs_knl::PedInstance *reAdded = spawnCmd.getSpawnedPed();
        REQUIRE(reAdded != nullptr);
        CHECK(reAdded->isOurAgent());
        CHECK(reAdded->id() == 0);
        CHECK(reAdded->tileZ() == 2);
        CHECK(m->getSquadSpawnPoint(0).tz == 2);
        CHECK(m->isTileWalkable(reAdded->tileX(), reAdded->tileY(), reAdded->tileZ()));

        misMgr.destroyMission();
    }

    SECTION("ModifyPedRouteCommand properly manages route end semantics without duplicate Reset steps") {
        LevelData::LevelDataAll ld;
        REQUIRE(misMgr.load_level_data(1, ld));
        rs_knl::Mission *m = misMgr.create_mission(ld);
        REQUIRE(m != nullptr);
        REQUIRE(m->buildNavigationGraph());

        rs_knl::PedInstance *pCiv = m->ped(4);
        REQUIRE(pCiv != nullptr);
        pCiv->clearScriptSteps();
        pCiv->setScriptReleaseToWander(false);

        // Step 1: Initial spawn waypoint with loop = true (original format: auto-loops without Type 9 Reset)
        rs_knl::ScriptStep wp1;
        wp1.type = LevelData::kScenarioTypeGoto;
        wp1.targetPos = pCiv->position();

        std::vector<rs_knl::ScriptStep> steps1 = { wp1 };
        rs_win_editor::ModifyPedRouteCommand cmd1(m, pCiv, {}, steps1, false, true);
        REQUIRE(cmd1.execute());
        REQUIRE(pCiv->scriptSteps().size() == 1);
        CHECK(pCiv->scriptSteps()[0].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->isScriptLooping() == true);
        CHECK(pCiv->isScriptReleaseToWander() == false);

        // Step 2: Add Waypoint 2 while keeping loop = true. Even if oldSteps/newSteps contained Reset, command sanitizes it
        rs_knl::ScriptStep wp2;
        wp2.type = LevelData::kScenarioTypeGoto;
        wp2.targetPos = rs_knl::TilePoint(pCiv->tileX() + 2, pCiv->tileY(), pCiv->tileZ());

        rs_knl::ScriptStep strayReset;
        strayReset.type = LevelData::kScenarioTypeReset;
        auto oldSteps2 = pCiv->scriptSteps();
        auto newSteps2 = oldSteps2;
        newSteps2.push_back(strayReset);
        newSteps2.push_back(wp2);

        rs_win_editor::ModifyPedRouteCommand cmd2(m, pCiv, oldSteps2, newSteps2, true, true);
        REQUIRE(cmd2.execute());

        // Must have exactly 2 steps: wp1, wp2 (no intermediate or trailing Reset when looping!)
        REQUIRE(pCiv->scriptSteps().size() == 2);
        CHECK(pCiv->scriptSteps()[0].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->scriptSteps()[1].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->isScriptLooping() == true);
        CHECK(pCiv->isScriptReleaseToWander() == false);

        // Step 3: Add Waypoint 3
        rs_knl::ScriptStep wp3;
        wp3.type = LevelData::kScenarioTypeGoto;
        wp3.targetPos = rs_knl::TilePoint(pCiv->tileX() + 4, pCiv->tileY(), pCiv->tileZ());

        auto oldSteps3 = pCiv->scriptSteps();
        auto newSteps3 = oldSteps3;
        newSteps3.push_back(wp3);

        rs_win_editor::ModifyPedRouteCommand cmd3(m, pCiv, oldSteps3, newSteps3, true, true);
        REQUIRE(cmd3.execute());

        REQUIRE(pCiv->scriptSteps().size() == 3);
        CHECK(pCiv->scriptSteps()[0].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->scriptSteps()[1].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->scriptSteps()[2].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->isScriptLooping() == true);

        // Undo Step 3
        REQUIRE(cmd3.undo());
        REQUIRE(pCiv->scriptSteps().size() == 2);
        CHECK(pCiv->scriptSteps()[0].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->scriptSteps()[1].type == LevelData::kScenarioTypeGoto);

        // Toggle route end to Release to Wander (loop = false) -> appends trailing Type 9
        auto stepsRelease = pCiv->scriptSteps();
        rs_win_editor::ModifyPedRouteCommand cmdRelease(m, pCiv, stepsRelease, stepsRelease, true, false);
        REQUIRE(cmdRelease.execute());
        REQUIRE(pCiv->scriptSteps().size() == 3);
        CHECK(pCiv->scriptSteps()[0].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->scriptSteps()[1].type == LevelData::kScenarioTypeGoto);
        CHECK(pCiv->scriptSteps()[2].type == LevelData::kScenarioTypeReset);
        CHECK(pCiv->isScriptLooping() == false);
        CHECK(pCiv->isScriptReleaseToWander() == true);

        // Undo back to Loop Route
        REQUIRE(cmdRelease.undo());
        REQUIRE(pCiv->scriptSteps().size() == 2);
        CHECK(pCiv->isScriptLooping() == true);
        CHECK(pCiv->isScriptReleaseToWander() == false);

        misMgr.destroyMission();
    }

    SECTION("Route starting at spawn point advances directly to Waypoint 2 at mission start") {
        LevelData::LevelDataAll ld;
        REQUIRE(misMgr.load_level_data(1, ld));
        rs_knl::Mission *m = misMgr.create_mission(ld);
        REQUIRE(m != nullptr);
        REQUIRE(m->buildNavigationGraph());

        rs_knl::PedInstance *pCiv = m->ped(4);
        REQUIRE(pCiv != nullptr);
        pCiv->setPosition(30, 30, 1, 128, 128, 0);

        // WP1 at spawn point (30, 30, 1, 128, 128)
        rs_knl::ScriptStep wp1;
        wp1.type = LevelData::kScenarioTypeGoto;
        wp1.targetPos = rs_knl::TilePoint(30, 30, 1, 128, 128);

        // WP2 at destination (35, 30, 1, 128, 128)
        rs_knl::ScriptStep wp2;
        wp2.type = LevelData::kScenarioTypeGoto;
        wp2.targetPos = rs_knl::TilePoint(35, 30, 1, 128, 128);

        pCiv->clearScriptSteps();
        pCiv->addScriptStep(wp1);
        pCiv->addScriptStep(wp2);
        pCiv->setScriptReleaseToWander(false);

        rs_knl::MissionManager::buildScriptedActionsForPed(m, pCiv);

        // Verify that defaultAction() still starts at WP1 and ends in ResetScriptedAction (loop)
        rs_knl::MovementAction *act1 = pCiv->defaultAction();
        REQUIRE(act1 != nullptr);
        CHECK(dynamic_cast<rs_knl::WalkAction*>(act1) != nullptr);

        rs_knl::MovementAction *tail = act1;
        while (tail->next() != nullptr) {
            tail = tail->next();
        }
        CHECK(dynamic_cast<rs_knl::ResetScriptedAction*>(tail) != nullptr);

        // Verify that currentAction on mission start is set to WP2 (the next waypoint),
        // skipping redundant movement to spawn where the ped already is
        rs_knl::MovementAction *curAct = pCiv->currentAction();
        REQUIRE(curAct != nullptr);
        CHECK(curAct == act1->next());

        // Switching to Release to Wander builds a ReleaseToWanderAction at the end
        pCiv->setScriptReleaseToWander(true);
        rs_knl::MissionManager::buildScriptedActionsForPed(m, pCiv);
        rs_knl::MovementAction *tailWander = pCiv->defaultAction();
        REQUIRE(tailWander != nullptr);
        while (tailWander->next() != nullptr) {
            tailWander = tailWander->next();
        }
        CHECK(dynamic_cast<rs_knl::ReleaseToWanderAction*>(tailWander) != nullptr);

        // Verify that WalkAction at spawn succeeds immediately
        rs_knl::WalkAction immediateWalk(rs_knl::TilePoint(30, 30, 1, 128, 128));
        immediateWalk.execute(10, m, pCiv);
        CHECK(immediateWalk.isFinished());
        CHECK_FALSE(immediateWalk.hasFailed());

        misMgr.destroyMission();
    }
}

TEST_CASE("Editor Commands for Ground Weapons", "[editor][commands][weapon][requires-data]") {
    rs_eng::AppContext ctx;
    auto pSys = rs_eng::System::createSystem();
    initTestDataFolders();
    rs_eng::AnimationManager animMgr;
    rs_eng::OriginalFilesAnimationLoader animLoader;
    animLoader.loadAnimations(animMgr);
    rs_knl::ModManager modMgr;
    modMgr.reset();
    rs_knl::WeaponManager weaponMgr;
    weaponMgr.reset();
    rs_knl::AgentManager agentMgr;
    agentMgr.setModManager(&modMgr);
    agentMgr.setWeaponManager(&weaponMgr);
    agentMgr.reset();
    rs_eng::TileManager tileMgr;
    REQUIRE(tileMgr.loadTiles());
    rs_knl::MissionManager misMgr(&tileMgr);

    SECTION("Mission 22 contains authentic dropped shotgun near dead police officer") {
        LevelData::LevelDataAll ld22;
        REQUIRE(misMgr.load_level_data(22, ld22));
        rs_knl::Mission *m22 = misMgr.create_mission(ld22);
        REQUIRE(m22 != nullptr);

        // In Mission 22, at X:49 Y:80 there is a dropped Shotgun next to a dead police officer
        REQUIRE(m22->numWeaponsOnGround() >= 1);
        rs_knl::WeaponInstance *pFoundWeapon = nullptr;
        for (size_t i = 0; i < m22->numWeaponsOnGround(); ++i) {
            auto *w = m22->weaponOnGround(i);
            if (w && w->tileX() == 49 && w->tileY() == 80) {
                pFoundWeapon = w;
                break;
            }
        }
        REQUIRE(pFoundWeapon != nullptr);
        CHECK(pFoundWeapon->type() == rs_knl::Weapon::Shotgun);
        CHECK(pFoundWeapon->getDrawAnimation() == 370);
        CHECK(pFoundWeapon->isDrawable() == true);
        CHECK(pFoundWeapon->tileX() == 49);
        CHECK(pFoundWeapon->tileY() == 80);

        auto *p154 = m22->ped(154);
        REQUIRE(p154 != nullptr);
        CHECK(p154->type() == rs_knl::PedInstance::kPedTypePolice);
        CHECK(p154->health() == -1);
        CHECK(p154->tileX() == 49);
        CHECK(p154->tileY() == 80);

        rs_win_editor::DeletePedCommand delPedCmd(m22, p154);
        REQUIRE(delPedCmd.execute());
        REQUIRE(delPedCmd.undo());

        // Test deleting it with DeleteWeaponCommand and undoing
        size_t initialCount = m22->numWeaponsOnGround();
        void *selectedRaw = static_cast<void*>(pFoundWeapon);

        rs_win_editor::DeleteWeaponCommand delCmd(m22, pFoundWeapon);
        REQUIRE(delCmd.execute());
        CHECK(m22->numWeaponsOnGround() == initialCount - 1);

        // Safe pointer validation without dynamic_cast on deleted memory
        bool valid = false;
        for (size_t i = 0; i < m22->numWeaponsOnGround(); ++i) {
            if (static_cast<void*>(m22->weaponOnGround(i)) == selectedRaw) { valid = true; break; }
        }
        CHECK(valid == false);

        REQUIRE(delCmd.undo());
        CHECK(m22->numWeaponsOnGround() == initialCount);
        auto *restoredWeapon = pFoundWeapon;
        bool restored = false;
        for (size_t i = 0; i < m22->numWeaponsOnGround(); ++i) {
            restored = restored || m22->weaponOnGround(i) == pFoundWeapon;
        }
        REQUIRE(restored);
        CHECK(restoredWeapon->type() == rs_knl::Weapon::Shotgun);
        CHECK(restoredWeapon->tileX() == 49);
        CHECK(restoredWeapon->tileY() == 80);

        misMgr.destroyMission();
    }

    SECTION("SpawnWeaponCommand, MoveEntityCommand, and DeleteWeaponCommand undo/redo lifecycle") {
        LevelData::LevelDataAll ld1;
        REQUIRE(misMgr.load_level_data(1, ld1));
        rs_knl::Mission *m = misMgr.create_mission(ld1);
        REQUIRE(m != nullptr);

        size_t baselineCount = m->numWeaponsOnGround();

        // 1. Spawn a ground weapon (Minigun) at (25, 30, 1, 100, 150)
        rs_knl::TilePoint spawnPt(25, 30, 1, 100, 150);
        rs_win_editor::SpawnWeaponCommand spawnCmd(m, rs_knl::Weapon::Minigun, spawnPt);
        REQUIRE(spawnCmd.execute());
        REQUIRE(m->numWeaponsOnGround() == baselineCount + 1);

        auto *pSpawned = m->weaponOnGround(m->numWeaponsOnGround() - 1);
        REQUIRE(pSpawned != nullptr);
        CHECK(pSpawned->type() == rs_knl::Weapon::Minigun);
        CHECK(pSpawned->getDrawAnimation() == 372); // Minigun on ground anim
        CHECK(pSpawned->tileX() == 25);
        CHECK(pSpawned->tileY() == 30);
        CHECK(pSpawned->tileZ() == 1);
        CHECK(pSpawned->position().ox == 100);
        CHECK(pSpawned->position().oy == 150);

        // Undo spawn
        REQUIRE(spawnCmd.undo());
        CHECK(m->numWeaponsOnGround() == baselineCount);

        // Redo spawn
        REQUIRE(spawnCmd.execute());
        CHECK(m->numWeaponsOnGround() == baselineCount + 1);
        pSpawned = m->weaponOnGround(m->numWeaponsOnGround() - 1);
        REQUIRE(pSpawned != nullptr);

        // 2. Move weapon drop to (28, 35, 2, 50, 60)
        rs_knl::TilePoint oldPos = pSpawned->position();
        rs_knl::TilePoint newPos(28, 35, 2, 50, 60);
        rs_win_editor::MoveEntityCommand moveCmd(pSpawned, oldPos, newPos);
        REQUIRE(moveCmd.execute());
        CHECK(pSpawned->tileX() == 28);
        CHECK(pSpawned->tileY() == 35);
        CHECK(pSpawned->tileZ() == 2);

        REQUIRE(moveCmd.undo());
        CHECK(pSpawned->tileX() == 25);
        CHECK(pSpawned->tileY() == 30);
        CHECK(pSpawned->tileZ() == 1);

        REQUIRE(moveCmd.execute());
        CHECK(pSpawned->tileX() == 28);
        CHECK(pSpawned->tileY() == 35);

        // 3. Delete weapon
        rs_win_editor::DeleteWeaponCommand delCmd(m, pSpawned);
        REQUIRE(delCmd.execute());
        CHECK(m->numWeaponsOnGround() == baselineCount);

        REQUIRE(delCmd.undo());
        CHECK(m->numWeaponsOnGround() == baselineCount + 1);
        auto *pRestored = m->weaponOnGround(m->numWeaponsOnGround() - 1);
        REQUIRE(pRestored != nullptr);
        CHECK(pRestored->type() == rs_knl::Weapon::Minigun);
        CHECK(pRestored->tileX() == 28);
        CHECK(pRestored->tileY() == 35);

        misMgr.destroyMission();
    }
}

TEST_CASE("AI tactics resolveInitialFactionForAgent selects Global fallback when applicable", "[editor][aitactics]") {
    rs_knl::Mission mission;
    mission.initDefaultTactics();

    // 1. No tactics (or only hidden Tactic[0] default active): stays on the agent's faction
    mission.tactics().entries[0].faction_id = LevelData::kAIFactionWildcard;
    mission.tactics().entries[0].mode = LevelData::kAITacticModeEliminateFaction;
    mission.tactics().entries[0].sub_filter = 0;
    CHECK(rs_win_editor::resolveInitialFactionForAgent(&mission, LevelData::kAIFactionBlue) ==
          LevelData::kAIFactionBlue);

    // 2. Enabled Global (Wildcard 255) chain only -> falls back to Global (255) for any faction
    int tWild = mission.addTactic(LevelData::kAIFactionWildcard, LevelData::kAITacticModeWaitProximity, 200, 0, 0, 0);
    REQUIRE(tWild > 0);
    CHECK(rs_win_editor::resolveInitialFactionForAgent(&mission, LevelData::kAIFactionBlue) ==
          LevelData::kAIFactionWildcard);
    CHECK(rs_win_editor::resolveInitialFactionForAgent(&mission, LevelData::kAIFactionOrange) ==
          LevelData::kAIFactionWildcard);

    // 3. Adding a Faction 1 specific chain opens Faction 1 for Faction 1 agents, while Faction 2 still opens Global (255)
    int tF1 = mission.addTactic(LevelData::kAIFactionBlue, LevelData::kAITacticModeEliminateFaction, 0, 0, 0, 0);
    REQUIRE(tF1 > 0);
    CHECK(rs_win_editor::resolveInitialFactionForAgent(&mission, LevelData::kAIFactionBlue) ==
          LevelData::kAIFactionBlue);
    CHECK(rs_win_editor::resolveInitialFactionForAgent(&mission, LevelData::kAIFactionOrange) ==
          LevelData::kAIFactionWildcard);

    // 4. Disabling the Global chain restores Faction 2 opening Faction 2 directly
    mission.tactics().entries[tWild].sub_filter |= LevelData::kAITacticFlagDisabled;
    CHECK(rs_win_editor::resolveInitialFactionForAgent(&mission, LevelData::kAIFactionOrange) ==
          LevelData::kAIFactionOrange);
}

TEST_CASE("Editor Commands for NPC IPA Preset Locks", "[editor][commands][ipa][requires-data]") {
    rs_eng::AppContext ctx;
    auto pSys = rs_eng::System::createSystem();
    initTestDataFolders();
    rs_eng::AnimationManager animMgr;
    rs_eng::OriginalFilesAnimationLoader animLoader;
    animLoader.loadAnimations(animMgr);
    rs_knl::ModManager modMgr;
    modMgr.reset();
    rs_knl::WeaponManager weaponMgr;
    weaponMgr.reset();
    rs_knl::AgentManager agentMgr;
    agentMgr.setModManager(&modMgr);
    agentMgr.setWeaponManager(&weaponMgr);
    agentMgr.reset();
    rs_eng::TileManager tileMgr;
    tileMgr.loadTiles();
    rs_knl::MissionManager misMgr(&tileMgr);

    LevelData::LevelDataAll ld;
    REQUIRE(misMgr.load_level_data(2, ld));
    rs_knl::Mission *m = misMgr.create_mission(ld);
    REQUIRE(m != nullptr);

    // 1. SpawnPedCommand applies independent mixed A/I/P presets (High/Low/None)
    rs_knl::TilePoint spawnPos(48, 38, 2, 128, 128, 0);
    rs_win_editor::SpawnPedCommand spawnCmd(
        m, rs_knl::PedInstance::kPedTypeCivilian, spawnPos, 0, 0,
        0x10, -1, false, -1,
        0x6E, 0x32, 0x00);
    REQUIRE(spawnCmd.execute());
    rs_knl::PedInstance *pNpc = spawnCmd.getSpawnedPed();
    REQUIRE(pNpc != nullptr);

    CHECK(pNpc->ipaPresetLock(IPAStim::Adrenaline) == 0x6E);
    CHECK(pNpc->ipaPresetLock(IPAStim::Intelligence) == 0x32);
    CHECK(pNpc->ipaPresetLock(IPAStim::Perception) == 0x00);
    CHECK(pNpc->adrenaline().amount() > pNpc->adrenaline().dependency());
    CHECK(pNpc->intelligence().amount() > pNpc->intelligence().dependency());
    CHECK(pNpc->perception().amount() == pNpc->perception().dependency());

    // 2. ModifyEntityAttributesCommand updates all three locks independently and restores on undo
    rs_win_editor::ModifyEntityAttributesCommand::Attrs oldAttrs;
    oldAttrs.health = pNpc->health();
    oldAttrs.direction = pNpc->direction();
    oldAttrs.movementMode = pNpc->initialLevelState();
    oldAttrs.ipaAdrenaline = 0x6E;
    oldAttrs.ipaIntelligence = 0x32;
    oldAttrs.ipaPerception = 0x00;

    rs_win_editor::ModifyEntityAttributesCommand::Attrs newAttrs = oldAttrs;
    newAttrs.ipaAdrenaline = 0x00;
    newAttrs.ipaIntelligence = 0x6E;
    newAttrs.ipaPerception = 0x50;

    rs_win_editor::ModifyEntityAttributesCommand modCmd(m, pNpc, oldAttrs, newAttrs);
    REQUIRE(modCmd.execute());
    CHECK(pNpc->ipaPresetLock(IPAStim::Adrenaline) == 0x00);
    CHECK(pNpc->ipaPresetLock(IPAStim::Intelligence) == 0x6E);
    CHECK(pNpc->ipaPresetLock(IPAStim::Perception) == 0x50);
    CHECK(pNpc->adrenaline().amount() == pNpc->adrenaline().dependency());
    CHECK(pNpc->intelligence().amount() > pNpc->intelligence().dependency());
    CHECK(pNpc->perception().amount() > pNpc->perception().dependency());

    REQUIRE(modCmd.undo());
    CHECK(pNpc->ipaPresetLock(IPAStim::Adrenaline) == 0x6E);
    CHECK(pNpc->ipaPresetLock(IPAStim::Intelligence) == 0x32);
    CHECK(pNpc->ipaPresetLock(IPAStim::Perception) == 0x00);
    CHECK(pNpc->adrenaline().amount() > pNpc->adrenaline().dependency());
    CHECK(pNpc->intelligence().amount() > pNpc->intelligence().dependency());
    CHECK(pNpc->perception().amount() == pNpc->perception().dependency());

    misMgr.destroyMission();
}

namespace {

//! What is needed to open a mission and change it
struct CommandsFixture {
    rs_eng::AppContext ctx;
    std::unique_ptr<rs_eng::System> pSystem = rs_eng::System::createSystem();
    rs_eng::AnimationManager animMgr;
    rs_knl::ModManager modMgr;
    rs_knl::WeaponManager weaponMgr;
    rs_knl::AgentManager agentMgr;
    rs_eng::TileManager tileMgr;
    std::unique_ptr<rs_knl::MissionManager> pMissionMgr;
    rs_knl::Mission *m = nullptr;
    rs_win_editor::EditorCommandStack stack;

    //! The native editor only builds the navigation graph for the validation
    explicit CommandsFixture(int missionId, bool mustBuildGraph = true) {
        initTestDataFolders();
        rs_eng::OriginalFilesAnimationLoader().loadAnimations(animMgr);
        modMgr.reset();
        weaponMgr.reset();
        agentMgr.setModManager(&modMgr);
        agentMgr.setWeaponManager(&weaponMgr);
        agentMgr.reset();
        REQUIRE(tileMgr.loadTiles());
        pMissionMgr = std::make_unique<rs_knl::MissionManager>(&tileMgr);
        LevelData::LevelDataAll ld;
        REQUIRE(pMissionMgr->load_level_data(missionId, ld));
        m = pMissionMgr->create_mission(ld);
        REQUIRE(m != nullptr);
        pMissionMgr->setMission(m);
        if (mustBuildGraph) REQUIRE(m->buildNavigationGraph());
    }
    ~CommandsFixture() {
        stack.clear();
        pMissionMgr->destroyMission();
    }

    template <class Command, class... Args>
    bool run(Args &&...args) {
        return stack.pushAndExecute(std::make_unique<Command>(std::forward<Args>(args)...));
    }
};

using rs_knl::TilePoint;

} // namespace

TEST_CASE("Undoing a removal gives the same object back", "[editor][commands][requires-data]") {
    CommandsFixture f(1);
    rs_knl::Mission *m = f.m;

    SECTION("Ped moved, then deleted") {
        const size_t index = 8;
        rs_knl::PedInstance *pPed = m->ped(index);
        const size_t count = m->numPeds();
        const TilePoint start = pPed->position();
        const auto steps = pPed->scriptSteps().size();
        const TilePoint moved(20, 21, 1, 10, 20);
        REQUIRE(f.run<rs_win_editor::MoveEntityCommand>(pPed, start, moved, m));
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, pPed));
        CHECK(m->numPeds() == count - 1);

        REQUIRE(f.stack.undo());
        CHECK(m->numPeds() == count);
        REQUIRE(m->ped(index) == pPed);
        CHECK(pPed->position().tx == 20);
        CHECK(pPed->position().ox == 10);
        CHECK(pPed->scriptSteps().size() == steps);

        // The older command still refers to the ped of the mission
        REQUIRE(f.stack.undo());
        CHECK(m->ped(index)->position().tx == start.tx);
        CHECK(m->ped(index)->position().ox == start.ox);

        REQUIRE(f.stack.redo());
        REQUIRE(f.stack.redo());
        CHECK(m->numPeds() == count - 1);
    }

    SECTION("Ped created, moved, undone and redone") {
        REQUIRE(f.run<rs_win_editor::SpawnPedCommand>(m, rs_knl::PedInstance::kPedTypeGuard, TilePoint(20, 20, 1), 64));
        rs_knl::PedInstance *pPed = m->ped(m->numPeds() - 1);
        REQUIRE(f.run<rs_win_editor::MoveEntityCommand>(pPed, pPed->position(), TilePoint(22, 23, 1), m));
        REQUIRE(f.stack.undo());
        REQUIRE(f.stack.undo());
        REQUIRE(f.stack.redo());
        REQUIRE(f.stack.redo());
        REQUIRE(m->ped(m->numPeds() - 1) == pPed);
        CHECK(pPed->tileX() == 22);
        CHECK(pPed->tileY() == 23);
    }

    SECTION("Agent of the player") {
        rs_knl::PedInstance *pAgent = m->ped(1);
        REQUIRE(pAgent->isOurAgent());
        const TilePoint start = pAgent->position();
        const TilePoint spawnPoint = m->getSquadSpawnPoint(1);
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, pAgent));
        CHECK(m->getSquadSpawnPoint(1).tx == -1);
        REQUIRE(f.stack.undo());
        CHECK(m->ped(1) == pAgent);
        CHECK(pAgent->position().tx == start.tx);
        CHECK(pAgent->position().ox == start.ox);
        CHECK(m->getSquadSpawnPoint(1).tx == spawnPoint.tx);
        CHECK(m->getSquadSpawnPoint(1).ox == spawnPoint.ox);
    }

    SECTION("Driver, then his vehicle") {
        REQUIRE(f.run<rs_win_editor::SpawnVehicleCommand>(m, uint8_t(rs_knl::Vehicle::kVehicleTypeRegularCar),
            TilePoint(20, 20, 1), uint8_t(64), 100, int(rs_knl::PedInstance::kPedTypeCivilian)));
        rs_knl::Vehicle *pCar = m->vehicle(m->numVehicles() - 1);
        rs_knl::PedInstance *pDriver = pCar->getDriver();
        REQUIRE(pDriver != nullptr);
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, pDriver));
        CHECK(pCar->getDriver() == nullptr);
        REQUIRE(f.run<rs_win_editor::DeleteVehicleCommand>(m, pCar));

        REQUIRE(f.stack.undo());
        REQUIRE(f.stack.undo());
        CHECK(m->vehicle(m->numVehicles() - 1) == pCar);
        CHECK(pCar->getDriver() == pDriver);
        CHECK(pDriver->inVehicle() == pCar);

        // The creation as well, with its driver
        const size_t peds = m->numPeds();
        const size_t vehicles = m->numVehicles();
        REQUIRE(f.stack.undo());
        CHECK(m->numPeds() == peds - 1);
        CHECK(m->numVehicles() == vehicles - 1);
        REQUIRE(f.stack.redo());
        CHECK(m->vehicle(vehicles - 1) == pCar);
        CHECK(pCar->getDriver() == pDriver);
    }

    SECTION("Train") {
        const size_t first = m->numVehicles();
        REQUIRE(f.run<rs_win_editor::SpawnVehicleCommand>(m, uint8_t(0xFE), TilePoint(20, 40, 1), uint8_t(0), 100));
        REQUIRE(m->numVehicles() == first + 6);
        auto part = [&](size_t i) { return dynamic_cast<rs_knl::TrainBody *>(m->vehicle(first + i)); };
        auto isLinked = [&]() {
            for (size_t i = 0; i < 5; ++i) {
                if (part(i)->getNext() != part(i + 1)) return false;
            }
            return true;
        };
        REQUIRE(isLinked());
        rs_knl::TrainBody *pThird = part(2);
        REQUIRE(f.run<rs_win_editor::DeleteVehicleCommand>(m, pThird));
        CHECK(part(1)->getNext() == part(2));
        REQUIRE(f.stack.undo());
        CHECK(part(2) == pThird);
        CHECK(isLinked());
        REQUIRE(f.stack.undo());
        CHECK(m->numVehicles() == first);
        REQUIRE(f.stack.redo());
        CHECK(part(2) == pThird);
        CHECK(isLinked());
    }

    SECTION("Statics and weapons keep their place") {
        REQUIRE(m->numStatics() > 1);
        rs_knl::Static *pStatic = m->statics(0);
        REQUIRE(f.run<rs_win_editor::DeleteStaticCommand>(m, pStatic));
        CHECK(m->statics(0) != pStatic);
        REQUIRE(f.stack.undo());
        CHECK(m->statics(0) == pStatic);

        REQUIRE(f.run<rs_win_editor::SpawnWeaponCommand>(m, rs_knl::Weapon::Minigun, TilePoint(20, 20, 1, 30, 40)));
        rs_knl::WeaponInstance *pWeapon = m->weaponOnGround(m->numWeaponsOnGround() - 1);
        REQUIRE(f.run<rs_win_editor::DeleteWeaponCommand>(m, pWeapon));
        REQUIRE(f.stack.undo());
        CHECK(m->weaponOnGround(m->numWeaponsOnGround() - 1) == pWeapon);
        CHECK(pWeapon->position().ox == 30);
    }

    SECTION("Vehicle and weapon which are the targets of objectives") {
        rs_knl::Vehicle *pCar = m->vehicle(0);
        REQUIRE(f.run<rs_win_editor::SpawnWeaponCommand>(m, rs_knl::Weapon::Minigun, TilePoint(20, 20, 1)));
        rs_knl::WeaponInstance *pWeapon = m->weaponOnGround(m->numWeaponsOnGround() - 1);
        m->addObjective(new rs_knl::ObjDestroyVehicle(pCar));
        m->addObjective(new rs_knl::ObjTakeWeapon(pWeapon));
        auto target = [m](size_t fromEnd) {
            return static_cast<rs_knl::TargetObjective *>(m->objective(m->numObjectives() - fromEnd))->target();
        };
        REQUIRE(f.run<rs_win_editor::DeleteVehicleCommand>(m, pCar));
        REQUIRE(f.run<rs_win_editor::DeleteWeaponCommand>(m, pWeapon));
        CHECK(target(2) == nullptr);
        CHECK(target(1) == nullptr);
        REQUIRE(f.stack.undo());
        REQUIRE(f.stack.undo());
        CHECK(target(2) == pCar);
        CHECK(target(1) == pWeapon);
    }

    SECTION("Agent of the player created again") {
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, m->ped(1)));
        const TilePoint position(20, 21, 1, 30, 40);
        REQUIRE(f.run<rs_win_editor::SpawnPedCommand>(m, rs_knl::PedInstance::kPedTypeAgent, position, uint8_t(64), uint16_t(0),
                                                      uint8_t(0), 0, true, 1));
        rs_knl::PedInstance *pAgent = m->getSquad()->member(1);
        REQUIRE(pAgent != nullptr);
        REQUIRE(f.stack.undo());
        CHECK(m->getSquad()->member(1) == nullptr);
        CHECK(m->getSquadSpawnPoint(1).tx == -1);
        REQUIRE(f.stack.redo());
        CHECK(m->getSquad()->member(1) == pAgent);
        CHECK(m->getSquadSpawnPoint(1).tx == position.tx);
        CHECK(m->getSquadSpawnPoint(1).ty == position.ty);
        CHECK(m->getSquadSpawnPoint(1).ox == position.ox);
    }

    SECTION("Target of an objective") {
        rs_knl::PedInstance *pPed = m->ped(9);
        m->addObjective(new rs_knl::ObjAssassinate(pPed));
        auto *pObjective = static_cast<rs_knl::TargetObjective *>(m->objective(m->numObjectives() - 1));
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, pPed));
        CHECK(pObjective->target() == nullptr);
        REQUIRE(f.stack.undo());
        CHECK(pObjective->target() == pPed);
    }

    SECTION("The history may outlive the mission") {
        REQUIRE(f.run<rs_win_editor::SpawnVehicleCommand>(m, uint8_t(rs_knl::Vehicle::kVehicleTypeRegularCar),
            TilePoint(20, 20, 1), uint8_t(64), 100, int(rs_knl::PedInstance::kPedTypeCivilian)));
        REQUIRE(f.run<rs_win_editor::SpawnStaticCommand>(m, uint16_t(0x26), TilePoint(24, 24, 1)));
        REQUIRE(f.run<rs_win_editor::DeleteStaticCommand>(m, m->statics(m->numStatics() - 1)));
        REQUIRE(f.run<rs_win_editor::DeleteVehicleCommand>(m, m->vehicle(m->numVehicles() - 1)));
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, m->ped(m->numPeds() - 1)));
        f.pMissionMgr->destroyMission();
        f.stack.clear();
        CHECK_FALSE(f.stack.canUndo());
    }
}

TEST_CASE("A ped is removed from a mission with a train", "[editor][commands][requires-data]") {
    constexpr int kMissionWithTrain = 3;
    const bool mustBuildGraph = GENERATE(false, true);
    CommandsFixture f(kMissionWithTrain, mustBuildGraph);
    rs_knl::Mission *m = f.m;
    rs_knl::TrainBody *pTrain = nullptr;
    for (size_t i = 0; i < m->numVehicles() && !pTrain; ++i) {
        pTrain = dynamic_cast<rs_knl::TrainBody *>(m->vehicle(i));
    }
    REQUIRE(pTrain != nullptr);
    // There is no platform above the top layer
    pTrain->setPosition(TilePoint(1, 1, m->map()->maxTz() - 1));

    rs_knl::PedInstance *pPed = m->ped(m->numPeds() - 1);
    const TilePoint position = pPed->position();
    REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, pPed));
    // The train does not take care of a ped who was not inside
    CHECK(pPed->position().tx == position.tx);
    CHECK(pPed->position().ty == position.ty);
    REQUIRE(f.stack.undo());
    CHECK(m->ped(m->numPeds() - 1) == pPed);
}

TEST_CASE("The routes follow the right ped after a removal", "[editor][commands][requires-data]") {
    CommandsFixture f(1);
    rs_knl::Mission *m = f.m;
    const size_t last = m->numPeds() - 1;
    rs_knl::PedInstance *pWalker = m->ped(last);
    rs_knl::ScriptStep follow;
    follow.type = LevelData::kScenarioTypeFollowPed;
    follow.targetEntityId = static_cast<int>(last - 1);
    pWalker->setScriptSteps({ follow });

    SECTION("Another ped, before the target") {
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, m->ped(last - 2)));
        REQUIRE(pWalker->scriptSteps().size() == 1);
        CHECK(pWalker->scriptSteps()[0].targetEntityId == static_cast<int>(last - 2));
    }
    SECTION("The target") {
        REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, m->ped(last - 1)));
        CHECK(pWalker->scriptSteps().empty());
    }
    REQUIRE(f.stack.undo());
    REQUIRE(pWalker->scriptSteps().size() == 1);
    CHECK(pWalker->scriptSteps()[0].targetEntityId == static_cast<int>(last - 1));
}

TEST_CASE("A removed door lets the peds pass until it is back", "[editor][commands][requires-data]") {
    CommandsFixture f(19);
    rs_knl::Mission *m = f.m;
    rs_knl::LargeDoor *pDoor = nullptr;
    for (size_t i = 0; i < m->numStatics() && !pDoor; ++i) {
        auto *pCandidate = dynamic_cast<rs_knl::LargeDoor *>(m->statics(i));
        if (pCandidate && !pCandidate->coveredTiles().empty()) pDoor = pCandidate;
    }
    REQUIRE(pDoor != nullptr);
    const std::vector<int> covered = pDoor->coveredTiles();
    auto numWalkable = [&]() {
        return std::count_if(covered.begin(), covered.end(), [m](int index) { return m->isTileReachable(index); });
    };
    REQUIRE(numWalkable() == 0);

    REQUIRE(f.run<rs_win_editor::DeleteStaticCommand>(m, pDoor));
    CHECK(numWalkable() == static_cast<std::ptrdiff_t>(covered.size()));

    SECTION("Undone") {
        REQUIRE(f.stack.undo());
        CHECK(numWalkable() == 0);
        CHECK(pDoor->coveredTiles() == covered);
    }
    SECTION("Undone after the ways were computed again") {
        REQUIRE(m->buildNavigationGraph());
        REQUIRE(f.stack.undo());
        CHECK(numWalkable() == 0);
    }
    SECTION("Destroyed after the mission") {
        f.pMissionMgr->destroyMission();
        f.stack.clear();
    }
}

TEST_CASE("The AI tactics follow a ped who gets a new id", "[editor][commands][requires-data]") {
    // The squad of this mission has a target in its own part of the table
    CommandsFixture f(30);
    rs_knl::Mission *m = f.m;
    constexpr int kFaction = 5;
    constexpr uint16_t kTargetId = 40;
    rs_knl::PedInstance *pTarget = nullptr;
    for (size_t i = 0; i < m->numPeds(); ++i) {
        if (m->ped(i)->id() == kTargetId) pTarget = m->ped(i);
    }
    REQUIRE(pTarget != nullptr);
    REQUIRE(pTarget->type() != rs_knl::PedInstance::kPedTypeAgent);
    auto countTactics = [m](const rs_knl::PedInstance *pPed) {
        int count = 0;
        for (const LevelData::AITactic &tactic : m->tactics().entries) {
            if ((tactic.mode == LevelData::kAITacticModeAssassinatePed || tactic.mode == LevelData::kAITacticModePersuadePed) &&
                m->resolveTacticPed(rs_utl::READ_LE_UINT16(tactic.param1)) == pPed) {
                ++count;
            }
        }
        return count;
    };
    const int oldCount = countTactics(pTarget);
    REQUIRE(oldCount > 0);
    const LevelData::AITacticsBlock oldTactics = m->tactics();
    auto isSameTactics = [m, &oldTactics] { return std::memcmp(&oldTactics, &m->tactics(), sizeof(oldTactics)) == 0; };

    auto spawnAgent = [&] {
        return f.run<rs_win_editor::SpawnPedCommand>(m, rs_knl::PedInstance::kPedTypeAgent, TilePoint(60, 60, 2), 0, 1, 0, kFaction);
    };
    while (pTarget->id() == kTargetId) REQUIRE(spawnAgent());
    const uint16_t newId = pTarget->id();
    CHECK(countTactics(pTarget) == oldCount);
    CHECK_FALSE(isSameTactics());

    REQUIRE(f.stack.undo());
    CHECK(pTarget->id() == kTargetId);
    CHECK(isSameTactics());
    REQUIRE(f.stack.redo());
    CHECK(pTarget->id() == newId);
    CHECK(countTactics(pTarget) == oldCount);
    while (f.stack.canUndo()) REQUIRE(f.stack.undo());
    CHECK(isSameTactics());
}

// The place of the deleted ped is the first free one of the squad, and nothing says that a tactic still refers to it
TEST_CASE("A new agent does not become the target of a deleted ped", "[editor][commands][requires-data]") {
    CommandsFixture f(30);
    rs_knl::Mission *m = f.m;
    const LevelData::AITactic *pTactic = nullptr;
    for (const LevelData::AITactic &tactic : m->tactics().entries) {
        if (!pTactic && tactic.mode == LevelData::kAITacticModeAssassinatePed) pTactic = &tactic;
    }
    REQUIRE(pTactic != nullptr);
    rs_knl::PedInstance *pTarget = m->resolveTacticPed(rs_utl::READ_LE_UINT16(pTactic->param1));
    REQUIRE(pTarget != nullptr);
    REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, pTarget));
    REQUIRE(f.run<rs_win_editor::SpawnPedCommand>(m, rs_knl::PedInstance::kPedTypeAgent, TilePoint(60, 60, 2), 0, 1, 0, 5));
    CHECK(m->resolveTacticPed(rs_utl::READ_LE_UINT16(pTactic->param1)) == nullptr);
}

TEST_CASE("A new id does not stay after its command is undone", "[editor][commands][requires-data]") {
    CommandsFixture f(2);
    rs_knl::Mission *m = f.m;
    std::vector<uint16_t> oldIds;
    rs_knl::PedInstance *pFirst = nullptr;
    for (size_t i = 0; i < m->numPeds(); ++i) {
        oldIds.push_back(m->ped(i)->id());
        if (m->ped(i)->id() == 64) pFirst = m->ped(i);
    }
    REQUIRE(pFirst != nullptr);
    REQUIRE(f.run<rs_win_editor::DeletePedCommand>(m, pFirst));
    REQUIRE(f.run<rs_win_editor::SpawnPedCommand>(m, rs_knl::PedInstance::kPedTypeAgent, TilePoint(60, 60, 2), 0, 1, 0, 5));
    while (f.stack.canUndo()) REQUIRE(f.stack.undo());
    std::vector<uint16_t> newIds;
    for (size_t i = 0; i < m->numPeds(); ++i) newIds.push_back(m->ped(i)->id());
    CHECK(newIds == oldIds);
}

TEST_CASE("New objects do not replace the hidden records of a level", "[editor][commands][requires-data]") {
    SECTION("Characters") {
        CommandsFixture f(3);
        const auto &people = f.m->getRawLevelData().people;
        for (int i = 0; i < 5; ++i) {
            const rs_knl::PedInstance *pPed = f.m->spawnPed(rs_knl::PedInstance::kPedTypeCivilian, TilePoint(60, 60, 2), 0);
            REQUIRE(pPed != nullptr);
            CHECK(people[pPed->id()].type == 0);
        }
    }
    SECTION("Static objects") {
        CommandsFixture f(4);
        const auto &statics = f.m->getRawLevelData().statics;
        for (int i = 0; i < 5; ++i) {
            const rs_knl::Static *pStatic = f.m->spawnStatic(0x0D, TilePoint(60, 60, 2));
            REQUIRE(pStatic != nullptr);
            CHECK(statics[pStatic->id()].desc == 0);
        }
    }
}

TEST_CASE("The command stack knows if the mission is saved", "[editor][commands]") {
    struct Nothing : rs_win_editor::IEditorCommand {
        bool execute() override { return true; }
        bool undo() override { return true; }
        std::string description() const override { return "Nothing"; }
    };
    rs_win_editor::EditorCommandStack stack(3);
    auto push = [&stack]() { stack.pushAndExecute(std::make_unique<Nothing>()); };
    CHECK_FALSE(stack.isModified());

    push();
    CHECK(stack.isModified());
    stack.undo();
    CHECK_FALSE(stack.isModified());
    stack.redo();
    stack.markSaved();
    CHECK_FALSE(stack.isModified());

    SECTION("Another command after an undo") {
        stack.undo();
        push();
        CHECK(stack.undoCount() == 1);
        CHECK(stack.isModified());
    }

    SECTION("Full history") {
        push();
        push();
        stack.markSaved();
        push();
        CHECK(stack.undoCount() == 3);
        CHECK(stack.isModified());
        stack.undo();
        CHECK_FALSE(stack.isModified());
    }

    SECTION("The saved state left the history") {
        for (int i = 0; i < 5; ++i) push();
        while (stack.undo()) {}
        CHECK(stack.isModified());
    }

    SECTION("Clear") {
        push();
        stack.clear();
        CHECK_FALSE(stack.isModified());
        push();
        CHECK(stack.isModified());
    }
}
