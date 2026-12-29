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
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "editor_commands.h"
#include "mission_session.h"
#include "playtest.h"
#include "testcase.h"
#include "testfiles.h"
#include "rs-kernel/mgr/mission_triad.h"
#include "rs-kernel/model/map.h"
#include "rs-kernel/model/mission.h"
#include "rs-utils/io/resyndconfig.h"

using rs_imgui_editor::MissionSession;
using rs_imgui_editor::Playtest;

namespace {

namespace fs = std::filesystem;

//! Changes the folder of the user and the one for temporary files until the end of the test
class Environment {
public:
    explicit Environment(const fs::path &folder) {
        set("HOME", folder / "home");
        set("TMPDIR", folder / "tmp");
    }
    ~Environment() {
        for (const Variable &variable : previous_) {
            if (variable.isSet) {
                setenv(variable.name, variable.value.c_str(), 1);
            } else {
                unsetenv(variable.name);
            }
        }
    }
    Environment(const Environment &) = delete;
    Environment &operator=(const Environment &) = delete;

private:
    struct Variable {
        const char *name;
        bool isSet;
        std::string value;
    };

    void set(const char *name, const fs::path &folder) {
        const char *pValue = std::getenv(name);
        previous_.push_back({ name, pValue != nullptr, pValue ? pValue : "" });
        fs::create_directories(folder);
        setenv(name, folder.c_str(), 1);
    }

    std::vector<Variable> previous_;
};

//! Writes a script which takes the place of the game
fs::path writeGame(const fs::path &folder, const std::string &commands) {
    const fs::path game = folder / "fake game";
    std::ofstream(game) << "#!/bin/sh\n" << commands << "\n";
    fs::permissions(game, fs::perms::owner_all);
    return game;
}

template <class Condition>
bool waitFor(Condition isDone) {
    using namespace std::chrono_literals;
    const auto end = std::chrono::steady_clock::now() + 10s;
    while (!isDone()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

std::vector<std::string> readLines(const fs::path &file) {
    std::istringstream text(readFile(file));
    std::vector<std::string> lines;
    for (std::string line; std::getline(text, line);) lines.push_back(line);
    return lines;
}

//! Returns the value of an option of the game
std::string optionOf(const std::vector<std::string> &arguments, const std::string &name) {
    const auto it = std::find(arguments.begin(), arguments.end(), name);
    return it == arguments.end() || it + 1 == arguments.end() ? "" : *(it + 1);
}

} // namespace

TEST_CASE("A playtest needs a game and a mission", "[editor][playtest]") {
    TempFolder folder("resynd_playtest_test");
    Environment environment(folder.path());
    MissionSession session;
    std::string error;

    SECTION("The game was not built") {
        Playtest playtest{ fs::path() };
        CHECK_FALSE(playtest.start(session, error));
        CHECK(error.find("resynd_game") != std::string::npos);
    }
    SECTION("No mission is open") {
        Playtest playtest(writeGame(folder.path(), "exit 0"));
        CHECK_FALSE(playtest.start(session, error));
        CHECK_FALSE(error.empty());
        CHECK_FALSE(playtest.isRunning());
    }
    CHECK(fs::is_empty(folder.path() / "tmp"));
}

TEST_CASE("A playtest gives a copy of the mission to the game", "[editor][playtest][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the playtest check");
        return;
    }

    constexpr int kMissionId = 2;
    constexpr int kNewTile = 9;
    DataFolderGuard guard;
    TempFolder folder("resynd_playtest_test");
    Environment environment(folder.path());
    const fs::path temporaryFiles = folder.path() / "tmp";
    const fs::path seen = folder.path() / "seen";
    const fs::path settings = folder.path() / "home" / ".resynd" / "resynd.conf";
    fs::create_directories(settings.parent_path());
    const fs::path realSaves = folder.path() / "home" / "saves";
    std::ofstream(settings) << "[Game]\nlanguage = 2\nsave_data_dir = " << realSaves.string() << "\n";
    const std::string settingsBefore = readFile(settings);

    MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    REQUIRE(session.openMission(kMissionId, error));
    rs_knl::Map *pMap = session.mission()->map();
    session.commands().pushAndExecute(std::make_unique<rs_win_editor::PaintTileCommand>(
        pMap, 10, 11, 3, static_cast<uint8_t>(pMap->getTileIdAt(10, 11, 3)), kNewTile));

    // $4 is the folder of the mission
    const std::string recordCall = "mkdir '" + seen.string() + "'; cp \"$4\"/* '" + seen.string() + "'; printf '%s\\n' \"$@\" > '" +
                                   (folder.path() / "arguments").string() + "'\n";

    SECTION("The game gets the changes, and nothing is left when it ends") {
        Playtest playtest(writeGame(folder.path(), recordCall + "exit 0"));
        REQUIRE(playtest.start(session, error));
        CHECK(playtest.isRunning());
        REQUIRE(waitFor([&]() { playtest.update(error); return !playtest.isRunning(); }));
        CHECK(error.empty());
        CHECK(fs::is_empty(temporaryFiles));

        const std::vector<std::string> arguments = readLines(folder.path() / "arguments");
        const std::string missionFolder = optionOf(arguments, "--mission-dir");
        CHECK(fs::path(missionFolder).parent_path() == temporaryFiles);
        CHECK(optionOf(arguments, "--mission") == "2");
        CHECK(optionOf(arguments, "--data") == fs::absolute(dataDir).string());
        CHECK(optionOf(arguments, "--conf") == missionFolder);
        CHECK(optionOf(arguments, "--loadout") == missionFolder + "/resynd.conf");

        // The copy is a valid mission with the changes
        const auto paths = rs_knl::MissionTriad::resolveFromId(kMissionId, seen);
        CHECK(rs_knl::MissionTriad::validate(paths).isValid);
        CHECK(session.isModified());
        rs_utl::File::setOriginalDataFolder(seen.string());
        session.closeMission();
        REQUIRE(session.openMission(kMissionId, error));
        CHECK(session.mission()->map()->getTileIdAt(10, 11, 3) == kNewTile);

        // The game gets the settings of the user and an equipment, but the original settings do not change
        rs_utl::ResyndConfig config;
        REQUIRE(config.load(seen / "resynd.conf"));
        CHECK(config.getInt("Game", "language") == 2);
        CHECK(config.getString("Game", "save_data_dir") == missionFolder + "/save");
        CHECK(config.getInt("Loadout", "squad_size") == 4);
        CHECK(readFile(settings) == settingsBefore);
    }
    SECTION("The equipment of the user is kept") {
        std::ofstream(settings) << "[Loadout]\nsquad_size = 1\n";
        Playtest playtest(writeGame(folder.path(), recordCall + "exit 0"));
        REQUIRE(playtest.start(session, error));
        REQUIRE(waitFor([&]() { playtest.update(error); return !playtest.isRunning(); }));
        rs_utl::ResyndConfig config;
        REQUIRE(config.load(seen / "resynd.conf"));
        CHECK(config.getInt("Loadout", "squad_size") == 1);
    }
    SECTION("Only the user can read the files") {
        Playtest playtest(writeGame(folder.path(), "exec sleep 60"));
        REQUIRE(playtest.start(session, error));
        const fs::path copy = fs::directory_iterator(temporaryFiles)->path();
        CHECK(fs::status(copy).permissions() == fs::perms::owner_all);
    }
    SECTION("A crash of the game is reported") {
        Playtest playtest(writeGame(folder.path(), "exit 3"));
        REQUIRE(playtest.start(session, error));
        REQUIRE(waitFor([&]() { playtest.update(error); return !playtest.isRunning(); }));
        CHECK(error.find('3') != std::string::npos);
        CHECK(fs::is_empty(temporaryFiles));
    }
    SECTION("There is only one game at a time") {
        Playtest playtest(writeGame(folder.path(), "exec sleep 60"));
        REQUIRE(playtest.start(session, error));
        CHECK_FALSE(playtest.start(session, error));
        CHECK_FALSE(error.empty());
        CHECK(playtest.isRunning());
        const auto files = fs::directory_iterator(temporaryFiles);
        CHECK(std::distance(begin(files), end(files)) == 1);
    }
    SECTION("The game stops with the editor") {
        const fs::path pidFile = folder.path() / "pid";
        const std::string writePid = "echo $$ > '" + pidFile.string() + "'\n";
        {
            Playtest playtest(writeGame(folder.path(), "trap '' TERM\n" + writePid + "while true; do sleep 0.05; done"));
            REQUIRE(playtest.start(session, error));
            REQUIRE(waitFor([&]() { return fs::exists(pidFile) && !fs::is_empty(pidFile); }));
        }
        // Without a signal, kill() only tells if the process exists
        CHECK(kill(std::stoi(readFile(pidFile)), 0) == -1);
        CHECK(fs::is_empty(temporaryFiles));
    }
    SECTION("A game that is killed is reported") {
        Playtest playtest(writeGame(folder.path(), "kill -KILL $$"));
        REQUIRE(playtest.start(session, error));
        REQUIRE(waitFor([&]() { playtest.update(error); return !playtest.isRunning(); }));
        CHECK_FALSE(error.empty());
        CHECK(fs::is_empty(temporaryFiles));
    }
    SECTION("The editor does not wait for the game") {
        Playtest playtest(writeGame(folder.path(), "exec sleep 60"));
        REQUIRE(playtest.start(session, error));
        const auto start = std::chrono::steady_clock::now();
        CHECK_FALSE(playtest.update(error));
        CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(30));
        CHECK(playtest.isRunning());
        CHECK(error.empty());
    }
    SECTION("Another test can start when the first one ends") {
        Playtest playtest(writeGame(folder.path(), "exit 0"));
        for (int i = 0; i < 2; ++i) {
            REQUIRE(playtest.start(session, error));
            CHECK_FALSE(fs::is_empty(temporaryFiles));
            // The end is only told once
            REQUIRE(waitFor([&]() { return playtest.update(error); }));
            CHECK_FALSE(playtest.isRunning());
            CHECK_FALSE(playtest.update(error));
            CHECK(error.empty());
            CHECK(fs::is_empty(temporaryFiles));
        }
    }
    SECTION("A missing folder for temporary files is reported") {
        Playtest playtest(writeGame(folder.path(), "exit 0"));
        fs::remove(temporaryFiles);
        CHECK_FALSE(playtest.start(session, error));
        CHECK_FALSE(error.empty());
        CHECK_FALSE(playtest.isRunning());
        fs::create_directory(temporaryFiles);
        CHECK(playtest.start(session, error));
    }
    SECTION("A program that can not start is reported") {
        Playtest playtest(folder.path() / "missing");
        // Depending on the system, the problem is only known once the process ends
        if (playtest.start(session, error)) {
            REQUIRE(waitFor([&]() { playtest.update(error); return !playtest.isRunning(); }));
        }
        CHECK_FALSE(error.empty());
        CHECK(fs::is_empty(temporaryFiles));
    }
}

TEST_CASE("A playtest accepts unusual folder names", "[editor][playtest][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the folder names");
        return;
    }

    DataFolderGuard guard;
    TempFolder folder("resynd_playtest_test");
    const fs::path unusual = folder.path() / "- it's \"my\" $HOME folder";
    Environment environment(unusual);
    const fs::path data = unusual / "--data";
    fs::create_directory_symlink(fs::absolute(dataDir), data);

    MissionSession session;
    std::string error;
    // The game can have another current folder, so it needs the whole path
    REQUIRE(session.loadData(fs::proximate(data).string(), error));
    REQUIRE(session.openMission(1, error));
    Playtest playtest(writeGame(unusual, "printf '%s\\n' \"$@\" > \"$HOME/arguments\""));
    REQUIRE(playtest.start(session, error));
    REQUIRE(waitFor([&]() { playtest.update(error); return !playtest.isRunning(); }));
    CHECK(error.empty());
    CHECK(fs::is_empty(unusual / "tmp"));

    const std::vector<std::string> arguments = readLines(unusual / "home" / "arguments");
    CHECK(arguments.size() == 10);
    const fs::path usedData = optionOf(arguments, "--data");
    CHECK(usedData.is_absolute());
    CHECK(fs::equivalent(usedData, data));
    CHECK(fs::path(optionOf(arguments, "--mission-dir")).parent_path() == unusual / "tmp");
}
