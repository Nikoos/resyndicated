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
#include <cctype>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "editor_commands.h"
#include "entity_placement.h"
#include "file_transaction.h"
#include "mission_session.h"
#include "randomattributes.h"
#include "testcase.h"
#include "testfiles.h"
#include "rs-engine/gfx/tile.h"
#include "rs-kernel/mgr/missionmanager.h"
#include "rs-kernel/model/map.h"
#include "rs-kernel/model/objectivedesc.h"
#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/train.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"
#include "rs-utils/common.h"

using rs_imgui_editor::MissionSession;
using rs_imgui_editor::SavePlan;
using rs_imgui_editor::SaveTarget;
using rs_knl::TilePoint;

namespace {

namespace fs = std::filesystem;

constexpr uint8_t kNewTile = 9;
constexpr int kOtherId = 77;

using Files = std::map<std::string, std::string>;

//! Returns the names, in lower case, of the files that are new, changed or removed
std::set<std::string> changedFiles(const Files &before, const Files &after) {
    std::set<std::string> names;
    auto add = [&names](const std::string &path) {
        std::string name = fs::path(path).filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        names.insert(name);
    };
    for (const auto &[path, content] : after) {
        const auto it = before.find(path);
        if (it == before.end() || it->second != content) add(path);
    }
    for (const auto &[path, content] : before) {
        if (!after.contains(path)) add(path);
    }
    return names;
}

void paintTile(MissionSession &session) {
    rs_knl::Map *pMap = session.mission()->map();
    session.commands().pushAndExecute(std::make_unique<rs_win_editor::PaintTileCommand>(
        pMap, 10, 11, 3, static_cast<uint8_t>(pMap->getTileIdAt(10, 11, 3)), kNewTile));
}

TilePoint movePed(MissionSession &session) {
    rs_knl::PedInstance *pPed = session.mission()->ped(0);
    const TilePoint position = pPed->position();
    TilePoint destination = position;
    destination.tx += 1;
    session.commands().pushAndExecute(
        std::make_unique<rs_win_editor::MoveEntityCommand>(pPed, position, destination, session.mission()));
    return destination;
}

std::string describe(const TilePoint &p) {
    return std::format("({} {} {} {} {} {})", p.tx, p.ty, p.tz, p.ox, p.oy, p.oz);
}

//! What the file must keep of a ped, except its number, which can change when an agent needs its place
std::string describe(rs_knl::PedInstance *pPed) {
    // The loader does not use the state of a ped with a route
    const bool isScripted = !pPed->scriptSteps().empty();
    std::string text = std::format("ped type {} our {} faction {} {} dir {} anim {} health {} state {} ipa {} {} {}", int(pPed->type()),
                                   pPed->isOurAgent(), pPed->type() == rs_knl::PedInstance::kPedTypeAgent ? int(pPed->factionId()) : -1,
                                   describe(pPed->position()), pPed->direction(), pPed->baseAnim(), pPed->health(), isScripted || pPed->isDead() ? 0 : pPed->initialLevelState(),
                                   pPed->ipaPresetLock(IPAStim::Adrenaline), pPed->ipaPresetLock(IPAStim::Intelligence),
                                   pPed->ipaPresetLock(IPAStim::Perception));
    if (rs_knl::Vehicle *pVehicle = pPed->inVehicle()) {
        text += std::format(" in vehicle #{}{}", pVehicle->id(), pVehicle->getDriver() == pPed ? " as its driver" : "");
    }
    // The weapons of the squads are not in their records
    const size_t numWeapons = pPed->type() == rs_knl::PedInstance::kPedTypeAgent ? 0 : pPed->numWeapons();
    for (size_t i = 0; i < numWeapons; ++i) text += std::format(" weapon {}", int(pPed->weapon(i)->type()));
    for (const auto &step : pPed->scriptSteps()) text += std::format(" [{} {} {}]", step.type, describe(step.targetPos), step.param);
    return text;
}

std::string describe(rs_knl::Vehicle *pVehicle) {
    return std::format("vehicle #{} type {} {} dir {} anim {} health {} driver {}", pVehicle->id(), int(pVehicle->getType()),
                       describe(pVehicle->position()), pVehicle->direction(), pVehicle->getDrawAnimation(), pVehicle->health(),
                       pVehicle->getDriver() ? describe(pVehicle->getDriver()) : "none");
}

std::string describe(rs_knl::Static *pStatic) {
    return std::format("static #{} type {} {} orientation {} anim {}", pStatic->id(), pStatic->subType(), describe(pStatic->position()),
                       pStatic->orientation(), pStatic->getDrawAnimation());
}

std::string describe(rs_knl::WeaponInstance *pWeapon) {
    return std::format("weapon {} {}", int(pWeapon->type()), describe(pWeapon->position()));
}

//! What is in the mission, in the same order after it is opened again
std::vector<std::string> describe(rs_knl::Mission &mission) {
    std::vector<std::string> lines;
    for (size_t i = 0; i < mission.numPeds(); ++i) lines.push_back(std::format("#{} ", mission.ped(i)->id()) + describe(mission.ped(i)));
    for (size_t i = 0; i < mission.numVehicles(); ++i) lines.push_back(describe(mission.vehicle(i)));
    for (size_t i = 0; i < mission.numStatics(); ++i) lines.push_back(describe(mission.statics(i)));
    for (size_t i = 0; i < mission.numWeaponsOnGround(); ++i) lines.push_back(describe(mission.weaponOnGround(i)));
    std::sort(lines.begin(), lines.end());
    return lines;
}

//! Compares two lists of lines, but only shows the first difference
void checkLines(const std::vector<std::string> &found, const std::vector<std::string> &expected) {
    const auto [it, itExpected] = std::mismatch(found.begin(), found.end(), expected.begin(), expected.end());
    CHECK((it == found.end() ? "nothing" : *it) == (itExpected == expected.end() ? "nothing" : *itExpected));
}

} // namespace

TEST_CASE("A file transaction replaces all the files or none", "[editor][save]") {
    TempFolder folder("resynd_file_transaction_test");
    const fs::path first = folder.path() / "first";
    const fs::path second = folder.path() / "second";
    folder.write("first", { 'o', 'l', 'd' });

    SECTION("Committed") {
        fs::permissions(first, fs::perms::owner_read | fs::perms::owner_write);
        {
            rs_win_editor::FileTransaction files;
            std::ofstream(files.add(first)) << "new 1";
            std::ofstream(files.add(second)) << "new 2";
            CHECK(readFile(first) == "old");
            files.commit();
        }
        CHECK(readFile(first) == "new 1");
        CHECK(readFile(second) == "new 2");
        CHECK(fs::status(first).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
        CHECK(readFolder(folder.path()).size() == 2);
    }
    SECTION("Given up") {
        {
            rs_win_editor::FileTransaction files;
            std::ofstream(files.add(first)) << "new 1";
            std::ofstream(files.add(second)) << "new 2";
        }
        CHECK(readFile(first) == "old");
        CHECK(readFolder(folder.path()).size() == 1);
    }
    SECTION("What can not be replaced is refused") {
        rs_win_editor::FileTransaction files;
        SECTION("A folder") { fs::create_directory(second); }
        SECTION("A read-only file") {
            folder.write("second", { 'x' });
            fs::permissions(second, fs::perms::owner_read);
            CHECK(rs_win_editor::FileTransaction::isReadOnly(second));
        }
        SECTION("A target that is already in the transaction") {
            files.add(second);
        }
        CHECK_THROWS_AS(files.add(second), fs::filesystem_error);
    }
#ifndef _WIN32
    SECTION("Two links to the same file, and a broken link, are refused") {
        fs::create_symlink(first, second);
        rs_win_editor::FileTransaction files;
        files.add(first);
        CHECK_THROWS_AS(files.add(second), fs::filesystem_error);
        fs::create_symlink(folder.path() / "missing", folder.path() / "broken");
        CHECK_THROWS_AS(files.add(folder.path() / "broken"), fs::filesystem_error);
    }
#endif
    SECTION("A failure in the middle") {
        const fs::path created = folder.path() / "created";
        {
            rs_win_editor::FileTransaction files;
            std::ofstream(files.add(first)) << "new 1";
            std::ofstream(files.add(created)) << "new 2";
            std::ofstream(files.add(second)) << "new 3";
            // Someone else creates a folder in the meantime
            fs::create_directories(second / "sub");
            CHECK_THROWS_AS(files.commit(), fs::filesystem_error);
        }
        CHECK(readFile(first) == "old");
        CHECK_FALSE(fs::exists(created));
        // The first file, the folder and its content
        CHECK(readFolder(folder.path()).size() == 3);
    }
}

TEST_CASE("A file transaction handles unusual folders", "[editor][save]") {
    TempFolder folder("resynd_file_transaction_test");
    const fs::path target = folder.path() / "target";
    folder.write("target", { 'o', 'l', 'd' });

    SECTION("The files of a stopped save are left alone") {
        folder.write("target.new0", { 'm', 'i', 'n', 'e' });
        {
            rs_win_editor::FileTransaction files;
            const fs::path temporary = files.add(target);
            CHECK(temporary != folder.path() / "target.new0");
            CHECK(temporary.parent_path() == fs::canonical(folder.path()));
            std::ofstream(temporary) << "new";
            files.commit();
        }
        CHECK(readFile(target) == "new");
        CHECK(readFile(folder.path() / "target.new0") == "mine");
        CHECK(readFolder(folder.path()).size() == 2);
    }
    SECTION("A link still points to the file that is replaced") {
        const fs::path link = folder.path() / "link";
        std::error_code ec;
        fs::create_symlink("target", link, ec);
        if (ec) {
            SUCCEED("The links are not available; skipping the check");
            return;
        }
        rs_win_editor::FileTransaction files;
        std::ofstream(files.add(link)) << "new";
        files.commit();
        CHECK(fs::is_symlink(link));
        CHECK_FALSE(fs::is_symlink(target));
        CHECK(readFile(target) == "new");
    }
    SECTION("Nothing is created in a missing folder") {
        const fs::path missing = folder.path() / "missing";
        {
            rs_win_editor::FileTransaction files;
            std::ofstream file(files.add(missing / "target"));
            CHECK_FALSE(file.is_open());
            CHECK_THROWS_AS(files.commit(), fs::filesystem_error);
        }
        CHECK_FALSE(fs::exists(missing));
        CHECK(readFile(target) == "old");
    }
    SECTION("A temporary file that was not written keeps the old one") {
        {
            rs_win_editor::FileTransaction files;
            files.add(target);
            CHECK_THROWS_AS(files.commit(), fs::filesystem_error);
        }
        CHECK(readFile(target) == "old");
        CHECK(readFolder(folder.path()).size() == 1);
    }
}

TEST_CASE("Nothing can be saved without a mission", "[editor][save]") {
    MissionSession session;
    std::string error;
    CHECK_FALSE(session.isModified());
    CHECK_FALSE(session.validate().hasIssues());
    CHECK_FALSE(session.planSave(session.currentTarget()).problem.empty());
    CHECK_FALSE(session.save(session.currentTarget(), error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("A mission is saved", "[editor][save][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the save check");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_mission_save_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(folder.path().string(), error));
    REQUIRE(session.openMission(1, error));
    CHECK_FALSE(session.isModified());
    const Files before = readFolder(folder.path());
    const SaveTarget current = session.currentTarget();

    SECTION("The changes are there when it is opened again") {
        paintTile(session);
        const TilePoint position = movePed(session);
        CHECK(session.isModified());
        CHECK(session.planSave(current).files.size() == 2);
        CHECK(changedFiles(before, readFolder(folder.path())).empty());

        REQUIRE(session.save(current, error));
        CHECK_FALSE(session.isModified());
        CHECK(changedFiles(before, readFolder(folder.path())) == std::set<std::string>{ "game01.dat", "map01.dat" });

        REQUIRE(session.openMission(1, error));
        CHECK(session.mission()->map()->getTileIdAt(10, 11, 3) == kNewTile);
        const TilePoint reopened = session.mission()->ped(0)->position();
        CHECK(reopened.tx == position.tx);
        CHECK(reopened.ty == position.ty);
        CHECK(reopened.tz == position.tz);
    }

    SECTION("All kinds of entities can be placed") {
        using namespace rs_win_editor;
        REQUIRE(session.save(current, error));
        const Files saved = readFolder(folder.path());
        rs_knl::Mission *m = session.mission();
        const EntityKind kind = GENERATE(EntityKind::Actor, EntityKind::Vehicle, EntityKind::Static, EntityKind::Weapon);
        auto count = [](rs_knl::Mission *pMission) {
            return pMission->numPeds() + pMission->numVehicles() + pMission->numStatics() + pMission->numWeaponsOnGround();
        };
        const size_t oldCount = count(m);
        for (const EntityTemplate &entity : entityTemplates(kind)) {
            if (kind == EntityKind::Weapon && rs_knl::Weapon::isAmericanRevoltOnly(static_cast<rs_knl::Weapon::WeaponType>(entity.typeId))) continue;
            INFO(entity.name);
            std::string problem;
            CHECK(placeEntity(session.commands(), *m, { &entity }, TilePoint(60, 60, 2, 10, 20), problem) != nullptr);
            CHECK(problem.empty());
        }
        const size_t newCount = count(m);
        CHECK(newCount >= oldCount + session.commands().undoCount());

        SECTION("And undone: the file is the same as before") {
            while (session.commands().canUndo()) REQUIRE(session.commands().undo());
            REQUIRE(session.save(current, error));
            CHECK(changedFiles(saved, readFolder(folder.path())).empty());
        }
        SECTION("And saved: they are there when the mission is opened again") {
            REQUIRE(session.save(current, error));
            REQUIRE(session.openMission(1, error));
            CHECK(count(session.mission()) == newCount);
        }
    }

    SECTION("The map is not written if it did not change") {
        movePed(session);
        REQUIRE(session.save(current, error));
        CHECK(changedFiles(before, readFolder(folder.path())) == std::set<std::string>{ "game01.dat" });
    }

    SECTION("A tile which is undone after the save is saved again") {
        const int oldTile = session.mission()->map()->getTileIdAt(10, 11, 3);
        paintTile(session);
        REQUIRE(session.save(current, error));
        // The map did not change since
        CHECK(session.planSave(current).files.size() == 1);
        session.commands().undo();
        CHECK(session.planSave(current).files.size() == 2);
        REQUIRE(session.save(current, error));
        REQUIRE(session.openMission(1, error));
        CHECK(session.mission()->map()->getTileIdAt(10, 11, 3) == oldTile);
    }

    SECTION("The history ends with the mission") {
        paintTile(session);
        movePed(session);
        const bool mustReplace = GENERATE(false, true);
        if (mustReplace) {
            REQUIRE(session.openMission(2, error));
        } else {
            session.closeMission();
        }
        CHECK_FALSE(session.commands().canUndo());
        CHECK_FALSE(session.isModified());
        CHECK(changedFiles(before, readFolder(folder.path())).empty());
    }

    SECTION("The validation looks at the current tiles") {
        rs_knl::Map *pMap = session.mission()->map();
        CHECK_FALSE(session.validate().hasIssues());
        int wall = 0;
        for (int i = 0; i < pMap->maxTx() * pMap->maxTy() && wall == 0; ++i) {
            const rs_eng::Tile *pTile = pMap->getTileAt(i % pMap->maxTx(), i / pMap->maxTx(), 3);
            if (pTile && pTile->type() == rs_eng::Tile::kWall) wall = pTile->id();
        }
        REQUIRE(wall != 0);
        const TilePoint agent = session.mission()->ped(0)->position();
        const int oldTile = pMap->getTileIdAt(agent.tx, agent.ty, agent.tz);
        session.commands().pushAndExecute(std::make_unique<rs_win_editor::PaintTileCommand>(
            pMap, agent.tx, agent.ty, agent.tz, static_cast<uint8_t>(oldTile), static_cast<uint8_t>(wall)));
        CHECK(session.validate().errorCount > 0);
        session.commands().undo();
        CHECK_FALSE(session.validate().hasIssues());
    }

    SECTION("An undo after the save is a change again") {
        movePed(session);
        REQUIRE(session.save(current, error));
        session.commands().undo();
        CHECK(session.isModified());
        session.commands().redo();
        CHECK_FALSE(session.isModified());
    }

    SECTION("Under another number, with its map and its briefings") {
        paintTile(session);
        const SaveTarget target{ current.folder, kOtherId, kOtherId };
        const SavePlan plan = session.planSave(target);
        CHECK(plan.problem.empty());
        for (const SavePlan::File &file : plan.files) CHECK_FALSE(file.exists);
        REQUIRE(session.save(target, error));
        CHECK(session.missionId() == kOtherId);

        const Files after = readFolder(folder.path());
        CHECK(changedFiles(before, after).size() == plan.files.size());
        for (const auto &[path, content] : before) CHECK((after.at(path) == content));
        CHECK(readFile(rs_utl::File::resolveIgnoreCase(folder.path(), "miss77.dat")) ==
              readFile(rs_utl::File::resolveIgnoreCase(folder.path(), "miss01.dat")));

        REQUIRE(session.openMission(kOtherId, error));
        CHECK(session.mission()->map()->id() == kOtherId);
        CHECK(session.mission()->map()->getTileIdAt(10, 11, 3) == kNewTile);
        REQUIRE(session.openMission(1, error));
        CHECK(session.mission()->map()->id() == 1);
        CHECK(session.mission()->map()->getTileIdAt(10, 11, 3) != kNewTile);
    }

    SECTION("The missions that share a changed map are listed") {
        REQUIRE(session.save({ current.folder, kOtherId, current.mapId }, error));
        CHECK(session.planSave(session.currentTarget()).missionsWithSameMap.empty());
        paintTile(session);
        CHECK(session.planSave(session.currentTarget()).missionsWithSameMap == std::vector<int>{ 1 });
    }

    SECTION("A wrong target does not write anything") {
        movePed(session);
        for (const SaveTarget &target : { SaveTarget{ current.folder, 0, 1 }, SaveTarget{ current.folder, 100, 1 },
                                          SaveTarget{ current.folder, 1, 0 }, SaveTarget{ current.folder, 1, 100 },
                                          SaveTarget{ current.folder / "missing", 1, 1 } }) {
            CHECK_FALSE(session.planSave(target).problem.empty());
            CHECK_FALSE(session.save(target, error));
            CHECK_FALSE(error.empty());
        }
        CHECK(session.isModified());
        CHECK(changedFiles(before, readFolder(folder.path())).empty());
    }

    SECTION("A read-only file is protected") {
        movePed(session);
        const fs::path gameFile = rs_utl::File::resolveIgnoreCase(folder.path(), "game01.dat");
        fs::permissions(gameFile, fs::perms::owner_read);
        CHECK_FALSE(session.planSave(current).problem.empty());
        CHECK_FALSE(session.save(current, error));
        CHECK(changedFiles(before, readFolder(folder.path())).empty());
        CHECK(session.isModified());
    }

    SECTION("The files that are not levels are ignored") {
        paintTile(session);
        // The header of a compressed file which would need 4 GB
        folder.write("game60.dat", { 'R', 'N', 'C', 1, 0xFF, 0xFF, 0xFF, 0xF0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0 });
        CHECK(session.planSave(current).problem.empty());
    }

    SECTION("A failure leaves the files and the mission as they were") {
        paintTile(session);
        // The map comes after the level, which is already written when the failure happens
        fs::create_directory(folder.path() / "map77.dat");
        const Files withFolder = readFolder(folder.path());
        CHECK_FALSE(session.save({ current.folder, 1, kOtherId }, error));
        CHECK_FALSE(error.empty());
        CHECK(changedFiles(withFolder, readFolder(folder.path())).empty());
        CHECK(session.isModified());
        CHECK(session.currentTarget().mapId == current.mapId);
        CHECK(session.save(current, error));
    }

    SECTION("In another folder, without a change of the first one") {
        paintTile(session);
        const TilePoint position = movePed(session);
        TempFolder other("resynd_mission_save_other_test");
        const SaveTarget target{ other.path(), kOtherId, 1 };
        const SavePlan plan = session.planSave(target);
        CHECK(plan.problem.empty());
        CHECK(plan.missionsWithSameMap.empty());
        REQUIRE(session.save(target, error));
        CHECK_FALSE(session.isModified());
        CHECK(changedFiles(before, readFolder(folder.path())).empty());
        const Files saved = readFolder(other.path());
        CHECK(saved.size() == plan.files.size());
        for (const SavePlan::File &file : plan.files) {
            CHECK_FALSE(file.exists);
            CHECK(saved.contains(file.path.string()));
        }

        // The next save goes to the same place
        CHECK(session.currentTarget().folder == other.path());
        CHECK(session.currentTarget().missionId == kOtherId);
        session.commands().undo();
        REQUIRE(session.save(session.currentTarget(), error));
        CHECK(changedFiles(before, readFolder(folder.path())).empty());
        CHECK(changedFiles(saved, readFolder(other.path())) == std::set<std::string>{ "game77.dat" });
        session.commands().redo();
        REQUIRE(session.save(session.currentTarget(), error));
        CHECK((readFolder(other.path()) == saved));

        // The files are complete: they can be opened from the first folder
        for (const auto &[path, content] : saved) {
            fs::copy_file(path, rs_utl::File::resolveIgnoreCase(folder.path(), fs::path(path).filename().string()),
                          fs::copy_options::overwrite_existing);
        }
        REQUIRE(session.openMission(kOtherId, error));
        CHECK(session.mission()->map()->getTileIdAt(10, 11, 3) == kNewTile);
        CHECK(session.mission()->ped(0)->position().tx == position.tx);
    }

    SECTION("Only the readable missions with the same map are listed") {
        REQUIRE(session.save({ current.folder, kOtherId, current.mapId }, error));
        REQUIRE(session.save({ current.folder, kOtherId + 1, current.mapId }, error));
        folder.write("game80.dat", {});
        folder.write("game81.dat", { 'R', 'N', 'C', 1 });
        fs::create_directory(folder.path() / "game82.dat");
        paintTile(session);
        const SavePlan plan = session.planSave(session.currentTarget());
        CHECK(plan.problem.empty());
        CHECK(plan.missionsWithSameMap == std::vector<int>{ 1, kOtherId });
        // The new map is not used by the others
        CHECK(session.planSave({ current.folder, kOtherId + 1, kOtherId }).missionsWithSameMap.empty());
        // The map of another mission is replaced
        const std::vector<int> others = session.planSave({ current.folder, kOtherId + 1, 2 }).missionsWithSameMap;
        CHECK(std::find(others.begin(), others.end(), 2) != others.end());
    }
}

TEST_CASE("The placed entities are the same when the mission is opened again", "[editor][save][placement][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the placed entities");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_placement_save_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(folder.path().string(), error));
    REQUIRE(session.openMission(1, error));
    int count = 0;
    auto place = [&](const EntityPlacement &placement) {
        const TilePoint position(20 + count % 60, 20 + count / 60, 1 + count % 4, (count * 37) % 256, (count * 91) % 256);
        std::string problem;
        INFO(placement.pTemplate->name << " " << int(placement.orientation));
        CHECK(placeEntity(session.commands(), *session.mission(), placement, position, problem) != nullptr);
        CHECK(problem.empty());
        ++count;
    };
    auto placeAllDirections = [&](EntityPlacement placement) {
        std::vector<OrientationChoice> orientations = placementOrientations(*placement.pTemplate);
        if (orientations.empty()) orientations.push_back({ "", 0 });
        for (const OrientationChoice &choice : orientations) {
            placement.orientation = choice.value;
            place(placement);
        }
    };
    auto countWholeTrains = [&session] {
        int numTrains = 0;
        for (size_t i = 0; i < session.mission()->numVehicles(); ++i) {
            int length = 0;
            for (auto *pPart = dynamic_cast<rs_knl::TrainBody *>(session.mission()->vehicle(i)); pPart; pPart = pPart->getNext()) ++length;
            if (length == 6) ++numTrains;
        }
        return numTrains;
    };
    bool hasTrains = false;
    const auto &actors = entityTemplates(EntityKind::Actor);

    SECTION("Characters") {
        for (const EntityTemplate &entity : actors) {
            if (!isAgent(entity)) placeAllDirections({ &entity });
        }
    }
    SECTION("Agents") {
        // The first ones move the peds who are in their part of the table
        for (int factionId = 1; factionId <= 7; ++factionId) placeAllDirections({ &actors.back(), 0, false, factionId });
    }
    SECTION("Vehicles") {
        for (const EntityTemplate &entity : entityTemplates(EntityKind::Vehicle)) {
            if (entity.typeId != kFullTrainType) placeAllDirections({ &entity });
        }
    }
    SECTION("Vehicles with a driver") {
        size_t driver = 0;
        for (const EntityTemplate &entity : entityTemplates(EntityKind::Vehicle)) {
            if (entity.typeId == kFullTrainType || !canHaveDriver(entity)) continue;
            // The last one is the agent
            placeAllDirections({ &entity, 0, false, 1, &actors[driver++ % (actors.size() - 1)] });
        }
    }
    SECTION("Trains") {
        const EntityTemplate &train = entityTemplates(EntityKind::Vehicle).back();
        REQUIRE(train.typeId == kFullTrainType);
        placeAllDirections({ &train, 0, false, 1, &actors.front() });
        CHECK(countWholeTrains() == 4);
        hasTrains = true;
    }
    SECTION("Static objects") {
        for (const EntityTemplate &entity : entityTemplates(EntityKind::Static)) placeAllDirections({ &entity });
    }
    SECTION("Weapons") {
        for (const EntityTemplate &entity : entityTemplates(EntityKind::Weapon)) {
            if (!rs_knl::Weapon::isAmericanRevoltOnly(static_cast<rs_knl::Weapon::WeaponType>(entity.typeId))) place({ &entity });
        }
    }

    REQUIRE(count > 0);
    const std::vector<std::string> placed = describe(*session.mission());
    REQUIRE(session.save(session.currentTarget(), error));
    checkLines(describe(*session.mission()), placed);
    REQUIRE(session.openMission(1, error));
    checkLines(describe(*session.mission()), placed);
    if (hasTrains) CHECK(countWholeTrains() == 4);
}

TEST_CASE("The new attributes are the same when the mission is opened again", "[editor][save][attributes][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the new attributes");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_attributes_save_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(folder.path().string(), error));
    std::mt19937 random(1);
    int numChanges = 0;
    for (const int missionId : session.availableMissions()) {
        INFO("Mission " << missionId);
        REQUIRE(session.openMission(missionId, error));
        rs_knl::Mission &mission = *session.mission();
        std::vector<rs_knl::ShootableMapObject *> entities;
        for (size_t i = 0; i < mission.numVehicles(); ++i) entities.push_back(mission.vehicle(i));
        for (size_t i = 0; i < mission.numPeds(); ++i) entities.push_back(mission.ped(i));
        for (size_t i = 0; i < mission.numStatics(); ++i) entities.push_back(mission.statics(i));
        for (rs_knl::ShootableMapObject *pEntity : entities) {
            const EntityAttributes attributes = randomAttributes(mission, *pEntity, random);
            std::string problem;
            if (!applyAttributes(session.commands(), mission, *pEntity, attributes, problem)) {
                // The factions of the original missions are already almost full
                CHECK(problem.find("Faction") == 0);
                continue;
            }
            ++numChanges;
            // Everything that was asked is there, except the new driver who was not known
            EntityAttributes changed = readAttributes(*pEntity);
            if (attributes.driverChoice == ModifyEntityAttributesCommand::kNewDriver) {
                CHECK(changed.pDriver != nullptr);
                changed.pDriver = attributes.pDriver;
                changed.driverChoice = attributes.driverChoice;
            }
            if (attributes.health > 0) CHECK(isWalking(changed) == isWalking(attributes));
            changed.movementMode = attributes.movementMode;
            CHECK(changed == attributes);
        }

        const std::vector<std::string> expected = describe(mission);
        REQUIRE(session.save(session.currentTarget(), error));
        checkLines(describe(mission), expected);
        const Files saved = readFolder(folder.path());
        REQUIRE(session.openMission(missionId, error));
        checkLines(describe(*session.mission()), expected);
        REQUIRE(session.save(session.currentTarget(), error));
        CHECK(changedFiles(saved, readFolder(folder.path())).empty());
    }
    CHECK(numChanges > 1000);
}

TEST_CASE("Attributes that are changed back give the original file", "[editor][save][attributes][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the attributes changed back");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_attributes_back_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error, problem;
    REQUIRE(session.loadData(folder.path().string(), error));
    std::mt19937 random(2);
    int numChanges = 0;
    for (const int missionId : session.availableMissions()) {
        INFO("Mission " << missionId);
        REQUIRE(session.openMission(missionId, error));
        rs_knl::Mission &mission = *session.mission();
        const std::string level = (folder.path() / "level").string();
        REQUIRE(rs_knl::MissionManager::exportMissionToBinary(&mission, missionId, level));
        const std::string original = readFile(level);

        std::vector<rs_knl::ShootableMapObject *> entities;
        for (size_t i = 0; i < mission.numVehicles(); ++i) entities.push_back(mission.vehicle(i));
        for (size_t i = 0; i < mission.numPeds(); ++i) entities.push_back(mission.ped(i));
        for (size_t i = 0; i < mission.numStatics(); ++i) entities.push_back(mission.statics(i));
        for (rs_knl::ShootableMapObject *pEntity : entities) {
            const EntityAttributes before = readAttributes(*pEntity);
            EntityAttributes attributes = randomAttributes(mission, *pEntity, random);
            // These ones give another place in the tables, or lose a route
            attributes.factionId = before.factionId;
            attributes.weapons = before.weapons;
            attributes.pDriver = before.pDriver;
            attributes.driverChoice = before.driverChoice;
            if (attributes == before) continue;
            CHECK(applyAttributes(session.commands(), mission, *pEntity, attributes, problem));
            CHECK(applyAttributes(session.commands(), mission, *pEntity, before, problem));
            ++numChanges;
        }
        REQUIRE(rs_knl::MissionManager::exportMissionToBinary(&mission, missionId, level));
        CHECK((readFile(level) == original));
    }
    CHECK(numChanges > 1000);
}

// The original game only draws the picture of the record
TEST_CASE("The file has the picture of each turned static", "[editor][save][attributes][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the turned statics");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_turned_statics_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error, problem;
    REQUIRE(session.loadData(folder.path().string(), error));
    auto readPicture = [&session](const rs_knl::Static *pStatic) {
        return int(rs_utl::READ_LE_UINT16(session.mission()->getRawLevelData().statics[pStatic->id()].index_current_anim));
    };
    auto readFrame = [&session](const rs_knl::Static *pStatic) {
        return int(rs_utl::READ_LE_UINT16(session.mission()->getRawLevelData().statics[pStatic->id()].index_current_frame));
    };
    // The two directions of each picture follow each other, except the ones of a gate
    auto turn = [](const rs_knl::Static *pStatic, int picture) {
        if (pStatic->subType() == 0x26) return picture == 392 ? 395 : 392;
        const int first = pStatic->subType() <= 0x0F ? 1077 : 550;
        return first + ((picture - first) ^ 1);
    };
    // The frames that the original files give to each picture
    std::map<int, std::set<int>> frames;
    for (const int missionId : session.availableMissions()) {
        REQUIRE(session.openMission(missionId, error));
        for (size_t i = 0; i < session.mission()->numStatics(); ++i) {
            const rs_knl::Static *pStatic = session.mission()->statics(i);
            frames[readPicture(pStatic)].insert(readFrame(pStatic));
        }
    }
    std::set<int> turnedTypes;
    for (const int missionId : session.availableMissions()) {
        INFO("Mission " << missionId);
        REQUIRE(session.openMission(missionId, error));
        std::map<int, int> expected;
        for (size_t i = 0; i < session.mission()->numStatics(); ++i) {
            rs_knl::Static *pStatic = session.mission()->statics(i);
            const auto directions = attributeFields(*pStatic).directions;
            if (directions.empty()) continue;
            const int picture = readPicture(pStatic);
            EntityAttributes attributes = readAttributes(*pStatic);
            // Both numbers of a pair have the same parity as their direction. A billboard has several pictures.
            if (pStatic->subType() != 0x1F) CHECK(pStatic->getDrawAnimation() % 2 == picture % 2);
            attributes.direction = directions[attributes.direction == directions[0].value ? 1 : 0].value;
            const std::string before = describe(pStatic);
            const int oldAnim = pStatic->baseAnim();
            REQUIRE(applyAttributes(session.commands(), *session.mission(), *pStatic, attributes, problem));
            session.commands().undo();
            CHECK(describe(pStatic) == before);
            CHECK(pStatic->baseAnim() == oldAnim);
            session.commands().redo();
            expected[pStatic->id()] = turn(pStatic, picture);
            turnedTypes.insert(pStatic->subType());
        }
        REQUIRE(session.save(session.currentTarget(), error));
        REQUIRE(session.openMission(missionId, error));
        for (size_t i = 0; i < session.mission()->numStatics(); ++i) {
            const rs_knl::Static *pStatic = session.mission()->statics(i);
            const auto it = expected.find(pStatic->id());
            if (it == expected.end()) continue;
            INFO("Static #" << pStatic->id() << " type " << int(pStatic->subType()));
            CHECK(readPicture(pStatic) == it->second);
            // The original billboards are somewhere in the middle of their animation
            const std::set<int> &known = frames[it->second];
            if (known.size() == 1) CHECK(readFrame(pStatic) == *known.begin());
        }
    }
    CHECK(turnedTypes == std::set<int>{ 0x0C, 0x0D, 0x0E, 0x0F, 0x12, 0x13, 0x15, 0x1F, 0x26 });
}

TEST_CASE("The file has the picture of the characters killed or revived", "[editor][save][attributes][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the killed characters");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_killed_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error, problem;
    REQUIRE(session.loadData(folder.path().string(), error));
    auto find = [&session](int id) {
        rs_knl::PedInstance *pFound = nullptr;
        for (size_t i = 0; i < session.mission()->numPeds(); ++i) {
            if (session.mission()->ped(i)->id() == id) pFound = session.mission()->ped(i);
        }
        REQUIRE(pFound != nullptr);
        return pFound;
    };
    auto setHealth = [&](int id, int health) {
        EntityAttributes attributes = readAttributes(*find(id));
        attributes.health = health;
        REQUIRE(applyAttributes(session.commands(), *session.mission(), *find(id), attributes, problem));
        REQUIRE(session.save(session.currentTarget(), error));
        REQUIRE(session.openMission(session.missionId(), error));
        CHECK(find(id)->isDead() == (health <= 0));
        return session.mission()->getRawLevelData().people[id];
    };
    // Dead in the original mission
    constexpr int kDeadId = 69;
    REQUIRE(session.openMission(4, error));
    REQUIRE(find(kDeadId)->isDead());
    const LevelData::People original = session.mission()->getRawLevelData().people[kDeadId];
    const int baseAnim = rs_utl::READ_LE_UINT16(original.index_base_anim);

    const LevelData::People revived = setHealth(kDeadId, 10);
    const int picture = rs_utl::READ_LE_UINT16(revived.index_current_anim);
    CHECK((picture >= baseAnim && picture < baseAnim + 8));
    CHECK(revived.status != original.status);

    const LevelData::People killed = setHealth(kDeadId, kNoHealth);
    CHECK(rs_utl::READ_LE_UINT16(killed.index_current_anim) == rs_utl::READ_LE_UINT16(original.index_current_anim));
    CHECK(rs_utl::READ_LE_UINT16(killed.index_current_frame) == rs_utl::READ_LE_UINT16(original.index_current_frame));
    CHECK(killed.status == original.status);
}

TEST_CASE("The file has the picture of each side of a wreck", "[editor][save][attributes][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the wrecks");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_wreck_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error, problem;
    REQUIRE(session.loadData(folder.path().string(), error));
    // The two original missions that have one
    const int missionId = GENERATE(26, 30);
    auto findWreck = [&session]() -> rs_knl::Vehicle * {
        for (size_t i = 0; i < session.mission()->numVehicles(); ++i) {
            rs_knl::Vehicle *pVehicle = session.mission()->vehicle(i);
            if (pVehicle->getType() == rs_knl::Vehicle::kVehicleTypeLargeArmoredDamaged) return pVehicle;
        }
        return nullptr;
    };
    REQUIRE(session.openMission(missionId, error));
    for (int side = 0; side < 4; ++side) {
        INFO("Side " << side);
        REQUIRE(findWreck() != nullptr);
        EntityAttributes attributes = readAttributes(*findWreck());
        attributes.direction = static_cast<uint8_t>(side * 64);
        REQUIRE(applyAttributes(session.commands(), *session.mission(), *findWreck(), attributes, problem));
        CHECK(findWreck()->getDrawAnimation() == 412 + side);
        REQUIRE(session.save(session.currentTarget(), error));
        REQUIRE(session.openMission(missionId, error));
        REQUIRE(findWreck() != nullptr);
        CHECK(findWreck()->getDrawAnimation() == 412 + side);
        const auto &record = session.mission()->getRawLevelData().cars[findWreck()->id()];
        CHECK(rs_utl::READ_LE_UINT16(record.index_current_anim) == 412 + side);
    }
}

TEST_CASE("The weapons share one table with the ones of the characters", "[editor][save][placement][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the weapon limit");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_weapon_limit_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(folder.path().string(), error));
    // Many of its characters have a weapon
    REQUIRE(session.openMission(5, error));
    auto countCarried = [&session] {
        size_t count = 0;
        for (size_t i = 0; i < session.mission()->numPeds(); ++i) {
            rs_knl::PedInstance *pPed = session.mission()->ped(i);
            if (pPed->type() != rs_knl::PedInstance::kPedTypeAgent) count += pPed->numWeapons();
        }
        return count;
    };
    const size_t numCarried = countCarried();
    REQUIRE(numCarried > 0);

    const EntityPlacement uzi{ &entityTemplates(EntityKind::Weapon)[2] };
    std::string problem;
    while (session.mission()->numWeaponsOnGround() < 1000 && placeEntity(session.commands(), *session.mission(), uzi, TilePoint(60, 60, 2), problem)) {}
    CHECK(problem.find("512") != std::string::npos);
    const size_t numPlaced = session.mission()->numWeaponsOnGround();
    CHECK(numPlaced + numCarried <= 512);
    CHECK(numPlaced > 300);
    // The new characters have no weapon
    CHECK(placeEntity(session.commands(), *session.mission(), { &entityTemplates(EntityKind::Actor)[7] }, TilePoint(61, 60, 2), problem) != nullptr);
    CHECK(countCarried() == numCarried);

    REQUIRE(session.save(session.currentTarget(), error));
    REQUIRE(session.openMission(5, error));
    CHECK(session.mission()->numWeaponsOnGround() == numPlaced);
    CHECK(countCarried() == numCarried);
}

// The export gives new places to the weapons, and Mission keeps them: the next export does not find the original order any more
TEST_CASE("A save before an undo does not change the next save", "[editor][save][placement][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the slots of the weapons");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_weapon_undo_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error, problem;
    REQUIRE(session.loadData(folder.path().string(), error));
    REQUIRE(session.openMission(5, error));
    REQUIRE(session.save(session.currentTarget(), error));
    const Files saved = readFolder(folder.path());
    REQUIRE(placeEntity(session.commands(), *session.mission(), { &entityTemplates(EntityKind::Weapon).front() }, TilePoint(60, 60, 2), problem) != nullptr);
    REQUIRE(session.save(session.currentTarget(), error));
    session.commands().undo();
    REQUIRE(session.save(session.currentTarget(), error));
    CHECK(changedFiles(saved, readFolder(folder.path())).empty());
}

// The export writes the routes with the old places of the weapons, before it gives them new ones
TEST_CASE("A route to a weapon is kept when another weapon is placed", "[editor][save][placement][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the slots of the weapons");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_weapon_route_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error, problem;
    REQUIRE(session.loadData(folder.path().string(), error));
    // Its weapon comes after the ones of the characters in the file
    REQUIRE(session.openMission(5, error));
    rs_knl::Mission *m = session.mission();
    REQUIRE(m->numWeaponsOnGround() == 1);
    const TilePoint position = m->weaponOnGround(0)->position();
    const uint16_t pedId = m->ped(m->numPeds() - 1)->id();
    rs_knl::ScriptStep step;
    step.type = LevelData::kScenarioTypeUseObject;
    step.targetEntityId = 0;
    REQUIRE(session.commands().pushAndExecute(std::make_unique<ModifyPedRouteCommand>(
        m, m->ped(m->numPeds() - 1), std::vector<rs_knl::ScriptStep>(), std::vector<rs_knl::ScriptStep>{ step }, false, false)));
    REQUIRE(placeEntity(session.commands(), *m, { &entityTemplates(EntityKind::Weapon).front() }, TilePoint(60, 60, 2), problem) != nullptr);

    REQUIRE(session.save(session.currentTarget(), error));
    REQUIRE(session.openMission(5, error));
    m = session.mission();
    const rs_knl::PedInstance *pPed = m->ped(m->numPeds() - 1);
    REQUIRE(pPed->id() == pedId);
    REQUIRE_FALSE(pPed->scriptSteps().empty());
    const int target = pPed->scriptSteps()[0].targetEntityId;
    REQUIRE(target >= 0);
    CHECK(describe(m->weaponOnGround(static_cast<size_t>(target))->position()) == describe(position));
}

TEST_CASE("A ped keeps everything when an agent takes its number", "[editor][save][placement][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the new numbers");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_renumbering_save_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(folder.path().string(), error));

    //! The peds, with the numbers of the objectives and of the AI tactics that target them
    auto describePeds = [](rs_knl::Mission &mission) {
        std::vector<std::string> lines;
        for (size_t i = 0; i < mission.numPeds(); ++i) {
            rs_knl::PedInstance *pPed = mission.ped(i);
            std::string line = describe(pPed);
            for (size_t o = 0; o < mission.numObjectives(); ++o) {
                auto *pTarget = dynamic_cast<rs_knl::TargetObjective *>(mission.objective(o));
                if (pTarget && pTarget->target() == pPed) line += std::format(" objective {}", o);
            }
            const auto &tactics = mission.tactics().entries;
            for (size_t t = 0; t < std::size(tactics); ++t) {
                const bool isPedTarget = tactics[t].mode == LevelData::kAITacticModeAssassinatePed || tactics[t].mode == LevelData::kAITacticModePersuadePed;
                if (isPedTarget && mission.resolveTacticPed(rs_utl::READ_LE_UINT16(tactics[t].param1)) == pPed) line += std::format(" tactic {}", t);
            }
            lines.push_back(line);
        }
        std::sort(lines.begin(), lines.end());
        return lines;
    };

    // With routes, drivers, hidden records and targets of AI tactics in the places of the squads
    const int missionId = GENERATE(12, 19, 28, 30, 32, 44);
    INFO("Mission " << missionId);
    REQUIRE(session.openMission(missionId, error));
    rs_knl::Mission &mission = *session.mission();
    std::vector<uint16_t> oldIds;
    for (size_t i = 0; i < mission.numPeds(); ++i) oldIds.push_back(mission.ped(i)->id());

    // The squads that are not full
    std::string problem;
    for (int factionId = 1; factionId <= 7; ++factionId) {
        const EntityPlacement agent{ &entityTemplates(EntityKind::Actor).back(), 0, false, factionId };
        while (placeEntity(session.commands(), mission, agent, TilePoint(60, 60, 2), problem)) {}
    }
    size_t numNewIds = 0;
    for (size_t i = 0; i < oldIds.size(); ++i) {
        if (mission.ped(i)->id() != oldIds[i]) ++numNewIds;
    }
    CHECK(numNewIds > 0);

    const std::vector<std::string> expected = describePeds(mission);
    REQUIRE(session.save(session.currentTarget(), error));
    checkLines(describePeds(mission), expected);
    REQUIRE(session.openMission(missionId, error));
    checkLines(describePeds(*session.mission()), expected);
}

TEST_CASE("Saving a mission again gives the same files", "[editor][save][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the second save");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_mission_save_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(folder.path().string(), error));
    const bool isEdited = GENERATE(false, true);
    // With vehicles, trains, drivers, weapons and several kinds of objectives
    for (const int id : { 3, 8, 17, 31, 35, 46 }) {
        INFO("Mission " << id << (isEdited ? " with changes" : ""));
        REQUIRE(session.openMission(id, error));
        rs_knl::Mission *pMission = session.mission();
        REQUIRE(pMission->buildNavigationGraph());
        if (isEdited) {
            paintTile(session);
            movePed(session);
            auto &commands = session.commands();
            CHECK(commands.pushAndExecute(std::make_unique<rs_win_editor::DeletePedCommand>(pMission, pMission->ped(pMission->numPeds() - 1))));
            CHECK(commands.pushAndExecute(std::make_unique<rs_win_editor::DeleteStaticCommand>(pMission, pMission->statics(0))));
            if (pMission->numVehicles() > 0) {
                CHECK(commands.pushAndExecute(std::make_unique<rs_win_editor::DeleteVehicleCommand>(pMission, pMission->vehicle(0))));
            }
        }
        REQUIRE(session.save(session.currentTarget(), error));
        const Files saved = readFolder(folder.path());

        REQUIRE(session.openMission(id, error));
        REQUIRE(session.save(session.currentTarget(), error));
        CHECK(changedFiles(saved, readFolder(folder.path())).empty());
    }
}

TEST_CASE("A full disk is reported", "[editor][save][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    // All that is written to this file is refused, but only when it leaves the memory of the program
    const char *pFullDisk = "/dev/full";
    if (dataDir.empty() || !fs::exists(pFullDisk)) {
        SUCCEED("The original data or a full disk is not present; skipping the check");
        return;
    }

    DataFolderGuard guard;
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    REQUIRE(session.openMission(1, error));
    CHECK_FALSE(session.mission()->map()->exportBinary(pFullDisk));
    CHECK_FALSE(rs_knl::MissionManager::exportMissionToBinary(session.mission(), 1, pFullDisk));
}

TEST_CASE("The copy of an original mission has the same content", "[editor][save][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the copies");
        return;
    }

    DataFolderGuard guard;
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    auto describeAll = [&session] {
        std::vector<std::string> lines = describe(*session.mission());
        lines.push_back(std::format("map {}, {} objectives", session.mission()->map()->id(), session.mission()->numObjectives()));
        return lines;
    };
    auto tiles = [&session] {
        rs_knl::Map *pMap = session.mission()->map();
        std::vector<int> ids{ pMap->maxTx(), pMap->maxTy(), pMap->maxTz() };
        for (int i = 0; i < pMap->maxTx() * pMap->maxTy() * pMap->maxTz(); ++i) {
            const int column = i / pMap->maxTz();
            ids.push_back(pMap->getTileIdAt(column % pMap->maxTx(), column / pMap->maxTx(), i % pMap->maxTz()));
        }
        return ids;
    };

    const Files before = readFolder(dataDir);
    for (int id = 1; id <= 50; ++id) {
        INFO("Mission " << id);
        rs_utl::File::setOriginalDataFolder(dataDir);
        REQUIRE(session.openMission(id, error));
        const std::vector<std::string> expected = describeAll();
        const std::vector<int> expectedTiles = tiles();
        TempFolder copy("resynd_mission_copy_test");
        REQUIRE_NOTHROW(session.exportCopy(copy.path()));
        checkLines(describeAll(), expected);
        for (const char *language : { "", "1", "2", "3" }) {
            const std::string name = std::format("miss{}{:02}.dat", language, id);
            const std::string briefing = readFile(copy.path() / name);
            CHECK_FALSE(briefing.empty());
            CHECK((briefing == readFile(rs_utl::File::resolveIgnoreCase(dataDir, name))));
        }

        rs_utl::File::setOriginalDataFolder(copy.path().string());
        REQUIRE(session.openMission(id, error));
        checkLines(describeAll(), expected);
        CHECK((tiles() == expectedTiles));
    }
    CHECK(changedFiles(before, readFolder(dataDir)).empty());
}

TEST_CASE("A copy of the mission does not change the next save", "[editor][save][requires-data]") {
    using namespace rs_win_editor;
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the save after a copy");
        return;
    }

    DataFolderGuard guard;
    MissionSession session;
    std::string error, problem;
    // With weapons on the ground, vehicles and trains
    const int id = GENERATE(1, 5, 17, 31);
    INFO("Mission " << id);

    Files expected;
    for (const bool hasCopy : { false, true }) {
        TempFolder folder("resynd_mission_save_test");
        copyData(dataDir, folder);
        const Files before = readFolder(folder.path());
        REQUIRE(session.loadData(folder.path().string(), error));
        REQUIRE(session.openMission(id, error));
        auto makeCopy = [&] {
            if (!hasCopy) return;
            const SaveTarget target = session.currentTarget();
            const bool wasModified = session.isModified();
            TempFolder copy("resynd_mission_copy_test");
            session.validate();
            session.exportCopy(copy.path());
            CHECK(session.isModified() == wasModified);
            CHECK(session.currentTarget().folder == target.folder);
            CHECK(changedFiles(before, readFolder(folder.path())).empty());
        };

        makeCopy();
        paintTile(session);
        movePed(session);
        REQUIRE(placeEntity(session.commands(), *session.mission(), { &entityTemplates(EntityKind::Weapon).front() }, TilePoint(60, 60, 2), problem) != nullptr);
        makeCopy();
        session.commands().undo();
        makeCopy();
        REQUIRE(session.save(session.currentTarget(), error));
        CHECK_FALSE(session.isModified());

        const Files saved = readFolder(folder.path());
        CHECK(changedFiles(before, saved).size() == 2);
        if (hasCopy) CHECK(changedFiles(expected, saved).empty());
        expected = saved;
    }
}

TEST_CASE("A copy that can not be written is reported", "[editor][save][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the failed copy");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_mission_copy_test");
    MissionSession session;
    std::string error;
    CHECK_THROWS(session.exportCopy(folder.path()));
    REQUIRE(session.loadData(dataDir, error));
    REQUIRE(session.openMission(1, error));
    CHECK_THROWS(session.exportCopy(folder.path() / "missing"));
    // The level and the map are complete when the first briefing fails
    fs::create_directory(folder.path() / "miss01.dat");
    CHECK_THROWS(session.exportCopy(folder.path()));
    CHECK(readFolder(folder.path()).size() == 1);
    CHECK(session.currentTarget().folder == fs::path(dataDir));

    // More characters than the format of the level can hold
    rs_knl::Mission *pMission = session.mission();
    for (int i = 0; i <= 256; ++i) {
        pMission->addPed(new rs_knl::PedInstance(static_cast<uint16_t>(i), pMission->map(), rs_knl::PedInstance::kPedTypeCivilian, false, 128));
    }
    fs::remove(folder.path() / "miss01.dat");
    CHECK_THROWS(session.exportCopy(folder.path()));
    CHECK(fs::is_empty(folder.path()));
}
