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

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <numeric>
#include <string>
#include <vector>

#include "map_scene.h"
#include "mission_session.h"
#include "testcase.h"
#include "testfiles.h"
#include "rs-kernel/model/ped.h"

using rs_imgui_editor::MissionSession;

namespace {

namespace fs = std::filesystem;

std::string readFile(const fs::path &path) {
    std::ifstream file(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
}

//! Returns the content of each file of a folder
std::map<std::string, std::string> readFolder(const fs::path &folder) {
    std::map<std::string, std::string> files;
    for (const auto &entry : fs::recursive_directory_iterator(folder)) {
        files[entry.path().string()] = entry.is_regular_file() ? readFile(entry.path()) : "";
    }
    return files;
}

//! Copies the original data, so that a test can change it
void copyData(const std::string &dataDir, const TempFolder &folder) {
    for (const auto &entry : fs::directory_iterator(dataDir)) {
        if (!entry.is_regular_file()) continue;
        const fs::path copy = folder.path() / entry.path().filename();
        fs::copy_file(entry.path(), copy);
        fs::permissions(copy, fs::perms::owner_write, fs::perm_options::add);
    }
}

//! Changes the current folder until the end of the test
class CurrentFolder {
public:
    explicit CurrentFolder(const fs::path &path) : previous_(fs::current_path()) { fs::current_path(path); }
    ~CurrentFolder() { fs::current_path(previous_); }
    CurrentFolder(const CurrentFolder &) = delete;
    CurrentFolder &operator=(const CurrentFolder &) = delete;

private:
    fs::path previous_;
};

//! Tells when the mission that owns it is destroyed
class TrackedPed : public rs_knl::PedInstance {
public:
    TrackedPed(rs_knl::Map *pMap, bool &isDestroyed)
        : PedInstance(0, pMap, kPedTypeCivilian, false, 128), isDestroyed_(isDestroyed) {}
    ~TrackedPed() override { isDestroyed_ = true; }

private:
    bool &isDestroyed_;
};

} // namespace

TEST_CASE("A mission session needs the original data", "[editor][session]") {
    DataFolderGuard guard;
    const fs::path previousFolder = rs_utl::File::getOriginalDataFolder();
    TempFolder folder("resynd_mission_session_test");
    MissionSession session;
    std::string error;

    SECTION("A folder without the data is refused") {
        CHECK_FALSE(session.loadData(folder.path().string(), error));
        // The message tells which files are missing
        CHECK(error.find("hblk01.dat") != std::string::npos);
        CHECK(rs_utl::File::getOriginalDataFolder() == previousFolder);
    }
    SECTION("A folder that does not exist is refused") {
        CHECK_FALSE(session.loadData((folder.path() / "missing").string(), error));
        CHECK_FALSE(error.empty());
    }
    SECTION("A mission can not be opened before the data") {
        CHECK_FALSE(session.openMission(1, error));
        CHECK_FALSE(error.empty());
    }
    SECTION("Closing without a mission is harmless") {
        session.closeMission();
    }

    CHECK_FALSE(session.isDataLoaded());
    CHECK(session.availableMissions().empty());
    CHECK(session.mission() == nullptr);
    CHECK(session.missionId() == 0);
}

TEST_CASE("A mission session opens the original missions", "[editor][session][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the mission session check");
        return;
    }

    DataFolderGuard guard;
    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    CHECK(session.isDataLoaded());
    CHECK(session.mission() == nullptr);

    SECTION("Every mission can be opened and drawn") {
        std::vector<int> expectedIds(50);
        std::iota(expectedIds.begin(), expectedIds.end(), 1);
        // The folder can also hold other missions, after the ones of the campaign
        std::vector<int> ids = session.availableMissions();
        for (size_t i = expectedIds.size(); i < ids.size(); ++i) {
            INFO("Mission " << ids[i]);
            CHECK(session.openMission(ids[i], error));
        }
        REQUIRE(ids.size() >= expectedIds.size());
        ids.resize(expectedIds.size());
        CHECK(ids == expectedIds);

        rs_win_editor::MapScene scene;
        scene.setViewSize(320, 240);
        std::vector<uint32_t> pixels(320 * 240);
        scene.render(pixels.data());
        const uint32_t background = pixels[0];
        for (int id : expectedIds) {
            INFO("Mission " << id);
            REQUIRE(session.openMission(id, error));
            CHECK(session.missionId() == id);
            REQUIRE(session.mission() != nullptr);
            CHECK(session.mission()->numPeds() > 0);

            scene.setMission(session.mission(), id);
            scene.render(pixels.data());
            // The player's agents never start in an empty place
            CHECK(std::count(pixels.begin(), pixels.end(), background) < static_cast<std::ptrdiff_t>(pixels.size() / 2));
            scene.setMission(nullptr, 0);
        }
    }

    SECTION("The weapons have a name") {
        REQUIRE(session.openMission(1, error));
        const std::string name = session.mission()->ped(0)->weapon(0)->name();
        CHECK(name.size() > 1);
    }

    SECTION("A mission that does not exist leaves the current one open") {
        REQUIRE(session.openMission(3, error));
        const rs_knl::Mission *pMission = session.mission();
        for (int id : { 0, -1, MissionSession::kMaxMissionId + 1 }) {
            error.clear();
            CHECK_FALSE(session.openMission(id, error));
            CHECK_FALSE(error.empty());
            CHECK(session.mission() == pMission);
            CHECK(session.missionId() == 3);
        }
    }

    SECTION("Missions are not searched outside of the data folder") {
        constexpr int kOtherId = 60;
        TempFolder otherFolder("resynd_mission_session_test");
        const fs::path otherData = otherFolder.path() / "data";
        fs::create_directories(otherData);
        fs::copy_file(rs_utl::File::resolveIgnoreCase(dataDir, "game03.dat"), otherData / "game60.dat");
        fs::copy_file(rs_utl::File::resolveIgnoreCase(dataDir, "map03.dat"), otherData / "map03.dat");
        fs::copy_file(rs_utl::File::resolveIgnoreCase(dataDir, "miss03.dat"), otherData / "miss60.dat");
        CurrentFolder currentFolder(otherFolder.path());

        const std::vector<int> ids = session.availableMissions();
        CHECK(std::find(ids.begin(), ids.end(), kOtherId) == ids.end());
        CHECK_FALSE(session.openMission(kOtherId, error));
    }

    SECTION("A folder that is not valid keeps the data and the mission") {
        TempFolder emptyFolder("resynd_mission_session_test");
        REQUIRE(session.openMission(3, error));
        const rs_knl::Mission *pMission = session.mission();

        CHECK_FALSE(session.loadData(emptyFolder.path().string(), error));
        CHECK(session.isDataLoaded());
        CHECK(session.mission() == pMission);
        CHECK(session.openMission(4, error));
    }

    SECTION("Loading the data again closes the mission") {
        REQUIRE(session.openMission(3, error));
        REQUIRE(session.loadData(dataDir, error));
        CHECK(session.mission() == nullptr);
        CHECK(session.missionId() == 0);
        CHECK(session.openMission(3, error));
    }

    SECTION("A closed mission is destroyed") {
        for (const bool mustReplace : { false, true }) {
            bool isDestroyed = false;
            REQUIRE(session.openMission(3, error));
            session.mission()->addPed(new TrackedPed(session.mission()->map(), isDestroyed));
            if (mustReplace) {
                REQUIRE(session.openMission(4, error));
            } else {
                session.closeMission();
            }
            INFO((mustReplace ? "Replaced by another mission" : "Closed"));
            CHECK(isDestroyed);
        }
    }

    SECTION("A mission can be closed twice, and opened again") {
        REQUIRE(session.openMission(3, error));
        session.closeMission();
        session.closeMission();
        CHECK(session.mission() == nullptr);
        CHECK(session.missionId() == 0);
        CHECK(session.isDataLoaded());
        CHECK(session.openMission(3, error));
    }
}

TEST_CASE("A mission session handles changed data folders", "[editor][session][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the changed folder check");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_mission_session_test");
    copyData(dataDir, folder);
    MissionSession session;
    std::string error;

    SECTION("The files are not modified") {
        const auto filesBefore = readFolder(folder.path());
        REQUIRE(session.loadData(folder.path().string(), error));
        REQUIRE(session.openMission(1, error));
        REQUIRE(session.openMission(50, error));
        session.closeMission();
        CHECK((readFolder(folder.path()) == filesBefore));
    }

    SECTION("Missions with a missing or a wrong file are refused") {
        REQUIRE(session.loadData(folder.path().string(), error));
        // The folder is checked when it is loaded, but it can change later
        fs::remove(rs_utl::File::resolveIgnoreCase(folder.path(), "miss02.dat"));
        std::ofstream(rs_utl::File::resolveIgnoreCase(folder.path(), "game04.dat")) << "This is not a mission";

        // The size in the header is right, but the compressed content is not
        const fs::path damagedFile = rs_utl::File::resolveIgnoreCase(folder.path(), "game05.dat");
        std::fstream damaged(damagedFile, std::ios::binary | std::ios::in | std::ios::out);
        damaged.seekp(static_cast<std::streamoff>(fs::file_size(damagedFile) / 2));
        damaged.put('\x55').put('\xAA');
        damaged.close();

        REQUIRE(session.openMission(3, error));
        CHECK_FALSE(session.openMission(2, error));
        CHECK_FALSE(session.openMission(4, error));
        CHECK_FALSE(session.openMission(5, error));
        CHECK(session.missionId() == 3);
        CHECK(session.mission() != nullptr);
    }
}
