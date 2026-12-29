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
#include <cstdint>
#include <format>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "editing_scene.h"
#include "editor_commands.h"
#include "entity_placement.h"
#include "mission_session.h"
#include "randomattributes.h"
#include "testcase.h"
#include "testfiles.h"
#include "rs-kernel/mgr/missionmanager.h"
#include "rs-kernel/model/map.h"
#include "rs-kernel/model/objectivedesc.h"
#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/squad.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/train.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"
#include "rs-utils/common.h"

using namespace rs_win_editor;
using rs_imgui_editor::EditingScene;
using rs_imgui_editor::MissionSession;
using rs_imgui_editor::Tool;
using rs_knl::Mission;
using rs_knl::PedInstance;
using rs_knl::TilePoint;
using rs_knl::Vehicle;

namespace {

constexpr int kViewWidth = 800;
constexpr int kViewHeight = 600;
//! Less than the size of the history
constexpr size_t kNumEdits = 40;

std::string describe(const TilePoint &p) {
    return std::format("({} {} {} {} {} {})", p.tx, p.ty, p.tz, p.ox, p.oy, p.oz);
}

std::string describe(const void *pObject) {
    return std::format("{}", pObject);
}

//! Returns the ped that an AI tactic targets now, or null
const PedInstance *tacticTarget(const Mission &mission, const LevelData::AITactic &tactic) {
    const bool hasTarget = tactic.mode == LevelData::kAITacticModeAssassinatePed || tactic.mode == LevelData::kAITacticModePersuadePed ||
                           (tactic.mode == LevelData::kAITacticModeAgentCommand && tactic.sub_mode == LevelData::kAITacticCmdFollowEntity);
    return hasTarget ? mission.resolveTacticPed(rs_utl::READ_LE_UINT16(tactic.param1)) : nullptr;
}

//! What the history must give back: the objects themselves, their order, their place and their links
std::vector<std::string> describe(Mission &mission) {
    std::vector<std::string> lines;
    for (size_t i = 0; i < mission.numPeds(); ++i) {
        PedInstance *pPed = mission.ped(i);
        std::string line = std::format("ped {} {} #{} faction {} {} dir {} health {} vehicle {} loop {}", i, describe(pPed), pPed->id(),
                                       pPed->factionId(), describe(pPed->position()), pPed->direction(), pPed->health(),
                                       describe(pPed->inVehicle()), pPed->isScriptLooping());
        line += std::format(" mods {} tier {} state {} ipa {} {} {} weapons", pPed->getModsInfoBitmask(), pPed->cyberwareTier(), pPed->initialLevelState(), pPed->ipaPresetLock(IPAStim::Adrenaline),
                            pPed->ipaPresetLock(IPAStim::Intelligence), pPed->ipaPresetLock(IPAStim::Perception));
        // The same weapons with the same ammunition, not copies of them
        for (size_t j = 0; j < pPed->numWeapons(); ++j) line += " " + describe(pPed->weapon(j));
        for (const auto &step : pPed->scriptSteps()) {
            line += std::format(" [{} {} {} {}]", step.type, describe(step.targetPos), step.targetEntityId, step.param);
        }
        lines.push_back(line);
    }
    for (size_t i = 0; i < mission.numVehicles(); ++i) {
        Vehicle *pVehicle = mission.vehicle(i);
        auto *pTrain = dynamic_cast<rs_knl::TrainBody *>(pVehicle);
        std::string line = std::format("vehicle {} {} #{} {} dir {} health {} driver {} next {}", i, describe(pVehicle), pVehicle->id(),
                                       describe(pVehicle->position()), pVehicle->direction(), pVehicle->health(), describe(pVehicle->getDriver()),
                                       describe(pTrain ? pTrain->getNext() : nullptr));
        for (const PedInstance *pPed : pVehicle->passengers()) line += " " + describe(pPed);
        lines.push_back(line);
    }
    for (size_t i = 0; i < mission.numStatics(); ++i) {
        rs_knl::Static *pStatic = mission.statics(i);
        lines.push_back(std::format("static {} {} #{} {} orientation {} anim {}", i, describe(pStatic), pStatic->id(),
                                    describe(pStatic->position()), pStatic->orientation(), pStatic->baseAnim()));
    }
    for (size_t i = 0; i < mission.numWeaponsOnGround(); ++i) {
        const auto *pWeapon = mission.weaponOnGround(i);
        lines.push_back(std::format("weapon {} {} {}", i, describe(pWeapon), describe(pWeapon->position())));
    }
    for (size_t i = 0; i < mission.numObjectives(); ++i) {
        auto *pTarget = dynamic_cast<rs_knl::TargetObjective *>(mission.objective(i));
        lines.push_back(std::format("objective {} target {}", i, describe(pTarget ? pTarget->target() : nullptr)));
    }
    for (size_t i = 0; i < rs_knl::Squad::kMaxSlot; ++i) {
        lines.push_back(std::format("squad {} {}", i, describe(mission.getSquad()->member(i))));
    }
    for (size_t i = 0; i < 4; ++i) {
        lines.push_back(std::format("spawn {} {} {}", i, describe(mission.getSquadSpawnPoint(i)), mission.getSquadSpawnOrientation(i)));
    }
    for (size_t i = 0; i < std::size(mission.tactics().entries); ++i) {
        const LevelData::AITactic &tactic = mission.tactics().entries[i];
        lines.push_back(std::format("tactic {} {} target {}", i, rs_utl::READ_LE_UINT16(tactic.param1), describe(tacticTarget(mission, tactic))));
    }
    return lines;
}

std::vector<uint8_t> readTiles(Mission &mission) {
    rs_knl::Map *pMap = mission.map();
    std::vector<uint8_t> tiles;
    for (int tz = 0; tz < pMap->maxTz(); ++tz) {
        for (int ty = 0; ty < pMap->maxTy(); ++ty) {
            for (int tx = 0; tx < pMap->maxTx(); ++tx) tiles.push_back(static_cast<uint8_t>(pMap->getTileIdAt(tx, ty, tz)));
        }
    }
    return tiles;
}

//! The places where the peds can walk: the doors change them
std::vector<bool> readWalkableTiles(Mission &mission) {
    const rs_knl::Map *pMap = mission.map();
    std::vector<bool> walkable;
    for (int tz = 0; tz < pMap->maxTz(); ++tz) {
        for (int ty = 0; ty < pMap->maxTy(); ++ty) {
            for (int tx = 0; tx < pMap->maxTx(); ++tx) walkable.push_back(mission.isTileWalkable(tx, ty, tz));
        }
    }
    return walkable;
}

struct State {
    std::vector<std::string> objects;
    std::vector<uint8_t> tiles;
};

State readState(Mission &mission) {
    return { describe(mission), readTiles(mission) };
}

void checkState(Mission &mission, const State &expected) {
    const State state = readState(mission);
    REQUIRE((state.tiles == expected.tiles));
    // Only shows the first difference
    const auto [it, itExpected] = std::mismatch(state.objects.begin(), state.objects.end(), expected.objects.begin(), expected.objects.end());
    const std::string found = it == state.objects.end() ? "nothing" : *it;
    const std::string wanted = itExpected == expected.objects.end() ? "nothing" : *itExpected;
    REQUIRE(found == wanted);
}

//! Two objects with the same id would be the same record of the level file
void checkIds(Mission &mission) {
    std::set<int> peds, vehicles, statics;
    for (size_t i = 0; i < mission.numPeds(); ++i) {
        const PedInstance *pPed = mission.ped(i);
        INFO("Ped #" << pPed->id());
        REQUIRE(peds.insert(pPed->id()).second);
        REQUIRE((pPed->isOurAgent() ? pPed->id() < 4 : pPed->id() >= 8 && pPed->id() < 256));
        if (!pPed->isOurAgent() && pPed->type() == PedInstance::kPedTypeAgent) REQUIRE(pPed->id() / 8 == pPed->factionId());
    }
    for (size_t i = 0; i < mission.numVehicles(); ++i) {
        INFO("Vehicle #" << mission.vehicle(i)->id());
        REQUIRE((vehicles.insert(mission.vehicle(i)->id()).second && mission.vehicle(i)->id() < 64));
    }
    for (size_t i = 0; i < mission.numStatics(); ++i) {
        INFO("Static #" << mission.statics(i)->id());
        REQUIRE((statics.insert(mission.statics(i)->id()).second && mission.statics(i)->id() < 400));
    }
}

//! The content of the files of a mission
std::vector<std::string> exportFiles(Mission &mission, const TempFolder &folder) {
    const auto level = folder.path() / "level";
    const auto map = folder.path() / "map";
    REQUIRE(rs_knl::MissionManager::exportMissionToBinary(&mission, 1, level.string()));
    REQUIRE(mission.map()->exportBinary(map.string()));
    return { readFile(level), readFile(map) };
}

//! Changes a mission at random, but always in the same way for the same seed
class RandomEditor {
public:
    RandomEditor(MissionSession &session, uint32_t seed)
        : mission_(*session.mission()), commands_(session.commands()), scene_(commands_), random_(seed) {
        scene_.setViewSize(kViewWidth, kViewHeight);
        scene_.setMission(&mission_, session.missionId());
    }

    EditingScene &scene() { return scene_; }

    //! Places something, or tries to, on or near the map. A half of the agents go to the given faction.
    void place(int factionId) {
        EntityPlacement placement;
        // The actors have more rules than the others
        const int kind = pick(6);
        const auto &templates = entityTemplates(kind < 3 ? EntityKind::Actor : static_cast<EntityKind>(kind - 2));
        placement.pTemplate = kind == 0 ? &templates.back() : &templates[static_cast<size_t>(pick(templates.size()))];
        if (const auto orientations = placementOrientations(*placement.pTemplate); !orientations.empty()) {
            placement.orientation = orientations[static_cast<size_t>(pick(orientations.size()))].value;
        }
        placement.isPlayerAgent = pick(4) == 0;
        placement.factionId = pick(2) == 0 ? factionId : 1 + pick(7);
        const auto &drivers = entityTemplates(EntityKind::Actor);
        const auto driver = static_cast<size_t>(pick(drivers.size()));
        if (!isAgent(drivers[driver])) placement.pDriver = &drivers[driver];
        const TilePoint position{ pick(130) - 1, pick(100) - 1, pick(8), pick(256), pick(256) };
        std::string problem;
        const bool isPlaced = placeEntity(commands_, mission_, placement, position, problem) != nullptr;
        REQUIRE(isPlaced == problem.empty());
    }

    //! Adds one step to the history, or none
    void edit() {
        if (scene_.hasSelectedTile() && pick(2) == 0) {
            if (pick(2) == 0) {
                scene_.moveSelection(pick(2) == 0 ? 1 : -1);
            } else {
                scene_.deleteSelection();
            }
            return;
        }
        switch (pick(11)) {
        case 0:
        case 1:
            selectEntity();
            scene_.deleteSelection();
            break;
        case 8:
        case 9:
        case 10:
            selectEntity();
            changeAttributes();
            break;
        case 2:
        case 3:
            selectEntity();
            dragSelection();
            break;
        case 4:
            selectEntity();
            scene_.moveSelection(pick(2) == 0 ? 1 : -1);
            break;
        case 5:
            create();
            break;
        default:
            useMouse();
            break;
        }
    }

private:
    //! Do not call it twice in the arguments of a function: the order depends on the compiler
    int pick(size_t count) { return static_cast<int>(random_() % count); }

    void selectEntity() {
        std::vector<rs_knl::ShootableMapObject *> entities;
        // The kinds of objects have the same chance, although there are many more peds
        switch (pick(4)) {
        case 0:
            for (size_t i = 0; i < mission_.numPeds(); ++i) entities.push_back(mission_.ped(i));
            break;
        case 1:
            for (size_t i = 0; i < mission_.numVehicles(); ++i) entities.push_back(mission_.vehicle(i));
            break;
        case 2:
            for (size_t i = 0; i < mission_.numStatics(); ++i) entities.push_back(mission_.statics(i));
            break;
        default:
            for (size_t i = 0; i < mission_.numWeaponsOnGround(); ++i) entities.push_back(mission_.weaponOnGround(i));
            break;
        }
        scene_.setTool(Tool::SelectEntity);
        scene_.setSelectedEntity(entities.empty() ? nullptr : entities[static_cast<size_t>(pick(entities.size()))]);
    }

    void changeAttributes() {
        if (!scene_.hasSelectedEntity()) return;
        const bool isDone = scene_.setAttributes(randomAttributes(mission_, *scene_.selectedEntity(), random_));
        REQUIRE(isDone == scene_.takeProblem().empty());
    }

    void dragSelection() {
        if (!scene_.hasSelectedEntity()) return;
        scene_.centerOnEntity(scene_.selectedEntity());
        const Point2D mouse = scene_.entityPointToScreen(scene_.selectedEntity()->position());
        drag(mouse.x, mouse.y);
    }

    void useMouse() {
        constexpr Tool kTools[] = { Tool::SelectEntity, Tool::SelectTile, Tool::Pencil, Tool::BoxFill };
        scene_.setTool(kTools[pick(4)]);
        scene_.setBrush(static_cast<uint8_t>(pick(256)));
        const int tx = pick(static_cast<size_t>(mission_.map()->maxTx()));
        const int ty = pick(static_cast<size_t>(mission_.map()->maxTy()));
        scene_.centerOnTile(TilePoint(tx, ty, 0));
        const int x = pick(kViewWidth);
        const int y = pick(kViewHeight);
        drag(x, y);
    }

    void drag(int x, int y) {
        scene_.press(x, y);
        const int count = pick(4);
        for (int i = 0; i < count; ++i) {
            const int dx = pick(400) - 200;
            const int dy = pick(400) - 200;
            scene_.hover(x + dx, y + dy);
        }
        if (pick(5) == 0) scene_.cancel();
        scene_.release(pick(2) == 0);
    }

    void create() {
        // The braces keep the order of the calls
        const TilePoint position{ 5 + pick(100), 5 + pick(80), 1 + pick(3), pick(256), pick(256) };
        std::unique_ptr<IEditorCommand> pCommand;
        switch (pick(5)) {
        case 0:
            pCommand = std::make_unique<SpawnPedCommand>(&mission_, PedInstance::kPedTypeGuard, position, uint8_t(64));
            break;
        case 1:
            pCommand = std::make_unique<SpawnVehicleCommand>(&mission_, uint8_t(Vehicle::kVehicleTypeRegularCar), position,
                                                             uint8_t(64), 100, int(PedInstance::kPedTypeCivilian));
            break;
        case 2:
            pCommand = std::make_unique<SpawnVehicleCommand>(&mission_, uint8_t(0xFE), position, uint8_t(0), 100);
            break;
        case 3:
            pCommand = std::make_unique<SpawnStaticCommand>(&mission_, uint16_t(0x26), position);
            break;
        default:
            pCommand = std::make_unique<SpawnWeaponCommand>(&mission_, rs_knl::Weapon::Uzi, position);
            break;
        }
        commands_.pushAndExecute(std::move(pCommand));
    }

    Mission &mission_;
    EditorCommandStack &commands_;
    EditingScene scene_;
    std::mt19937 random_;
};

} // namespace

TEST_CASE("Any sequence of changes is undone and redone", "[editor][history][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the history check");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_edit_history_test");
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    const int missionId = GENERATE(1, 3, 22, 40);
    INFO("Mission " << missionId);
    REQUIRE(session.openMission(missionId, error));
    Mission &mission = *session.mission();
    REQUIRE(mission.buildNavigationGraph());
    EditorCommandStack &commands = session.commands();

    const std::vector<std::string> originalFiles = exportFiles(mission, folder);
    const std::vector<bool> walkable = readWalkableTiles(mission);
    // The state before each command of the history
    std::vector<State> states = { readState(mission) };
    RandomEditor editor(session, static_cast<uint32_t>(missionId));
    for (int i = 0; commands.undoCount() < kNumEdits && i < 1000; ++i) {
        const size_t count = commands.undoCount();
        editor.edit();
        if (commands.undoCount() == count) {
            INFO("Nothing was done by edit " << i);
            checkState(mission, states.back());
            continue;
        }
        REQUIRE(commands.undoCount() == count + 1);
        states.push_back(readState(mission));
        INFO("Edit " << i << ": " << commands.getUndoDescription());
        if (i % 3 == 0) {
            editor.scene().undo();
            checkState(mission, states[states.size() - 2]);
            editor.scene().redo();
            checkState(mission, states.back());
        }
    }
    REQUIRE(commands.undoCount() == kNumEdits);

    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = kNumEdits; i-- > 0;) {
            INFO("Undo " << i << ": " << commands.getUndoDescription());
            editor.scene().undo();
            checkState(mission, states[i]);
        }
        CHECK_FALSE(commands.canUndo());
        CHECK_FALSE(session.isModified());
        CHECK((exportFiles(mission, folder) == originalFiles));
        for (size_t i = 0; i < kNumEdits; ++i) {
            INFO("Redo " << i << ": " << commands.getRedoDescription());
            editor.scene().redo();
            checkState(mission, states[i + 1]);
        }
    }

    // The validation reads everything, but must not change anything
    session.validate();
    checkState(mission, states.back());
    while (commands.canUndo()) editor.scene().undo();
    REQUIRE(mission.buildNavigationGraph());
    CHECK((readWalkableTiles(mission) == walkable));
}

TEST_CASE("Any sequence of placements is undone and redone", "[editor][history][placement][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the placement history");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_placement_history_test");
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    struct Case {
        int missionId;
        //! A squad whose places are taken by other peds, some of them the target of an AI tactic
        int factionId;
        bool hasTarget;
    };
    const Case test = GENERATE(Case{ 28, 6, false }, Case{ 30, 5, true }, Case{ 36, 2, true }, Case{ 38, 1, true }, Case{ 44, 4, true });
    INFO("Mission " << test.missionId);
    REQUIRE(session.openMission(test.missionId, error));
    Mission &mission = *session.mission();
    EditorCommandStack &commands = session.commands();

    auto readTargets = [&mission] {
        std::vector<const PedInstance *> targets;
        for (const auto &tactic : mission.tactics().entries) targets.push_back(tacticTarget(mission, tactic));
        return targets;
    };
    auto readParameters = [&mission] {
        std::vector<int> parameters;
        for (const auto &tactic : mission.tactics().entries) parameters.push_back(rs_utl::READ_LE_UINT16(tactic.param1));
        return parameters;
    };
    const std::vector<const PedInstance *> oldTargets = readTargets();
    const std::vector<int> oldParameters = readParameters();
    auto checkMission = [&] {
        checkIds(mission);
        const std::vector<const PedInstance *> targets = readTargets();
        for (size_t i = 0; i < targets.size(); ++i) {
            // Null if this ped was deleted: it must never be another one
            if (targets[i] != oldTargets[i]) REQUIRE(targets[i] == nullptr);
        }
    };

    const std::vector<std::string> originalFiles = exportFiles(mission, folder);
    std::vector<State> states = { readState(mission) };
    // Any seed works if the targets get other numbers: see the end of this test
    RandomEditor editor(session, static_cast<uint32_t>(test.missionId) + 1);
    std::mt19937 random(static_cast<uint32_t>(test.missionId));
    bool isTargetRenumbered = false;
    for (int i = 0; commands.undoCount() < kNumEdits && i < 1000; ++i) {
        const size_t count = commands.undoCount();
        if (random() % 3 != 0) {
            editor.place(test.factionId);
        } else {
            editor.edit();
        }
        INFO("Edit " << i << ": " << commands.getUndoDescription());
        checkMission();
        isTargetRenumbered = isTargetRenumbered || readParameters() != oldParameters;
        if (commands.undoCount() == count) {
            checkState(mission, states.back());
            continue;
        }
        states.push_back(readState(mission));
        // Go back a few steps, so that an object comes back in the middle of the others
        const size_t numSteps = std::min<size_t>(random() % 5, commands.undoCount());
        for (size_t step = 1; step <= numSteps; ++step) {
            editor.scene().undo();
            checkMission();
            checkState(mission, states[states.size() - 1 - step]);
        }
        for (size_t step = numSteps; step-- > 0;) {
            editor.scene().redo();
            checkMission();
            checkState(mission, states[states.size() - 1 - step]);
        }
    }
    REQUIRE(commands.undoCount() == kNumEdits);
    // Otherwise this test does not check much
    CHECK(isTargetRenumbered == test.hasTarget);

    for (size_t i = kNumEdits; i-- > 0;) {
        INFO("Undo " << i << ": " << commands.getUndoDescription());
        editor.scene().undo();
        checkMission();
        checkState(mission, states[i]);
    }
    CHECK((exportFiles(mission, folder) == originalFiles));
    for (size_t i = 0; i < kNumEdits; ++i) editor.scene().redo();
    checkState(mission, states.back());
}

TEST_CASE("New factions and new drivers are undone and redone", "[editor][history][attributes][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the factions and the drivers");
        return;
    }

    DataFolderGuard guard;
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    // Some factions of this mission give implants to their agents, others do not
    REQUIRE(session.openMission(6, error));
    Mission &mission = *session.mission();
    REQUIRE(mission.buildNavigationGraph());
    EditorCommandStack &commands = session.commands();
    auto checkChange = [&](rs_knl::ShootableMapObject &entity, const EntityAttributes &attributes) {
        const State before = readState(mission);
        const size_t count = commands.undoCount();
        std::string problem;
        // There may be no room for the new driver or for the agent
        if (!applyAttributes(commands, mission, entity, attributes, problem) || commands.undoCount() == count) return false;
        const State after = readState(mission);
        commands.undo();
        checkState(mission, before);
        commands.redo();
        checkState(mission, after);
        commands.undo();
        return true;
    };

    const auto &actors = entityTemplates(EntityKind::Actor);
    EntityPlacement placement;
    placement.pTemplate = &*std::find_if(actors.begin(), actors.end(), [](const EntityTemplate &actor) { return actor.name == std::string("Agent"); });
    placement.isPlayerAgent = false;
    int numChanges = 0;
    for (placement.factionId = 1; placement.factionId <= 7; ++placement.factionId) {
        std::string problem;
        rs_knl::ShootableMapObject *pAgent = placeEntity(commands, mission, placement, mission.ped(0)->position(), problem);
        if (!pAgent) continue;
        for (int factionId = 1; factionId <= 7; ++factionId) {
            EntityAttributes attributes = readAttributes(*pAgent);
            attributes.factionId = factionId;
            if (checkChange(*pAgent, attributes)) ++numChanges;
        }
        commands.undo();
    }
    CHECK(numChanges > 0);

    numChanges = 0;
    for (size_t i = 0; i < mission.numVehicles(); ++i) {
        // Where nobody can walk, the driver who gets out goes somewhere else
        TilePoint position = mission.vehicle(i)->position();
        ++position.tz;
        CHECK_FALSE(mission.isTileWalkable(position.tx, position.ty, position.tz));
        mission.vehicle(i)->setPosition(position);
        EntityAttributes attributes = readAttributes(*mission.vehicle(i));
        attributes.pDriver = nullptr;
        attributes.driverChoice = ModifyEntityAttributesCommand::kNewDriver;
        if (checkChange(*mission.vehicle(i), attributes)) ++numChanges;
    }
    CHECK(numChanges > 0);
}

TEST_CASE("The history forgets its oldest removals", "[editor][history][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the history limit");
        return;
    }

    constexpr size_t kHistorySize = 50;
    constexpr size_t kNumRemovals = kHistorySize + 10;
    DataFolderGuard guard;
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    // Driver, vehicle and pedestrian removals, with the parts of a train
    REQUIRE(session.openMission(35, error));
    Mission &mission = *session.mission();
    REQUIRE(mission.buildNavigationGraph());
    EditorCommandStack &commands = session.commands();
    const size_t count = mission.numPeds() + mission.numVehicles() + mission.numStatics();
    auto numObjects = [&mission]() { return mission.numPeds() + mission.numVehicles() + mission.numStatics(); };

    std::vector<State> states;
    for (size_t i = 0; i < kNumRemovals; ++i) {
        states.push_back(readState(mission));
        if (i % 3 == 0 && mission.numVehicles() > 0) {
            PedInstance *pDriver = mission.vehicle(0)->getDriver();
            if (pDriver) {
                REQUIRE(commands.pushAndExecute(std::make_unique<DeletePedCommand>(&mission, pDriver)));
            } else {
                REQUIRE(commands.pushAndExecute(std::make_unique<DeleteVehicleCommand>(&mission, mission.vehicle(0))));
            }
        } else if (i % 3 == 1) {
            REQUIRE(commands.pushAndExecute(std::make_unique<DeletePedCommand>(&mission, mission.ped(mission.numPeds() / 2))));
        } else {
            REQUIRE(commands.pushAndExecute(std::make_unique<DeleteStaticCommand>(&mission, mission.statics(0))));
        }
    }
    const State last = readState(mission);
    CHECK(commands.undoCount() == kHistorySize);

    size_t numUndone = 0;
    while (commands.undo()) ++numUndone;
    CHECK(numUndone == kHistorySize);
    checkState(mission, states[kNumRemovals - kHistorySize]);
    CHECK(numObjects() == count - (kNumRemovals - kHistorySize));
    // The first state is out of reach
    CHECK(session.isModified());

    while (commands.redo()) {}
    checkState(mission, last);
    session.closeMission();
}
