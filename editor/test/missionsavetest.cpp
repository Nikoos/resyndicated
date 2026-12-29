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
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "editor_commands.h"
#include "entity_placement.h"
#include "file_transaction.h"
#include "mission_session.h"
#include "testcase.h"
#include "testfiles.h"
#include "rs-engine/gfx/tile.h"
#include "rs-kernel/mgr/missionmanager.h"
#include "rs-kernel/model/map.h"
#include "rs-kernel/model/ped.h"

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
