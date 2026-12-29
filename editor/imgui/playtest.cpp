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

#include "playtest.h"

#include <cerrno>
#include <cstdlib>
#include <format>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>

#ifndef _WIN32
#include <unistd.h>
#endif

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_process.h>

#include "editor_config.h"
#include "mission_session.h"
#include "playtest_loadout.h"
#include "rs-utils/io/file.h"
#include "rs-utils/io/resyndconfig.h"

namespace rs_imgui_editor {

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
constexpr const char *kGameName = "resynd_game.exe";
#else
constexpr const char *kGameName = "resynd_game";
#endif

//! Creates a folder which only the user can open
fs::path createTemporaryFolder() {
#ifdef _WIN32
    // The folder for temporary files already belongs to the user
    std::random_device random;
    const fs::path folder = fs::temp_directory_path() / std::format("resynd_playtest_{:08x}{:08x}", random(), random());
    if (!fs::create_directory(folder)) throw std::runtime_error("The temporary folder already exists.");
    return folder;
#else
    // All the users share the folder for temporary files, so neither the name nor the rights can be left to chance
    std::string folder = (fs::temp_directory_path() / "resynd_playtest_XXXXXX").string();
    if (!mkdtemp(folder.data())) {
        throw std::system_error(errno, std::generic_category(), "The temporary folder could not be created");
    }
    return folder;
#endif
}

//! Copies the settings of the user, with the equipment of the agents. The game saves in the given folder.
void writeSettings(const fs::path &file, const fs::path &saveFolder) {
    using rs_win_editor::EditorConfig;

    rs_utl::ResyndConfig config;
    // There is no file before the first start of the game
    config.load(EditorConfig::getConfigPath());
    // The settings hold the path of the real saved games, which a test must not replace
    config.setString("Game", "save_data_dir", saveFolder.string());
    if (!config.hasSection("Loadout")) {
        config.setSectionEntries("Loadout", EditorConfig::loadoutDataToEntries(EditorConfig::getDefaultLoadout()));
    }
    if (!config.save(file)) throw std::runtime_error("The settings could not be written.");
}

} // namespace

void Playtest::ProcessDeleter::operator()(SDL_Process *pProcess) const {
    SDL_DestroyProcess(pProcess);
}

Playtest::Playtest(fs::path gameFile) : gameFile_(std::move(gameFile)) {}

Playtest::~Playtest() {
    // There is no need to ask the game to stop: all its files are temporary
    if (isRunning() && SDL_KillProcess(pProcess_.get(), true)) {
        SDL_WaitProcess(pProcess_.get(), true, nullptr);
    }
    removeFiles();
}

fs::path Playtest::findGame() {
    const char *pFolder = SDL_GetBasePath();
    if (!pFolder) return {};

    const fs::path folder = pFolder;
    // Next to the editor in an archive, in the folder of the game in a build
    for (const fs::path &file : { folder / kGameName, folder / ".." / "game" / kGameName }) {
        std::error_code ec;
        if (fs::is_regular_file(file, ec)) return file.lexically_normal();
    }
    return {};
}

std::vector<std::string> Playtest::prepare(const MissionSession &session) {
    folder_ = createTemporaryFolder();
    session.exportCopy(folder_);
    const fs::path settings = folder_ / "resynd.conf";
    writeSettings(settings, folder_ / "save");

    return {
        gameFile_.string(),
        "--mission", std::to_string(session.missionId()),
        "--mission-dir", folder_.string(),
        "--data", fs::absolute(rs_utl::File::getOriginalDataFolder()).string(),
        "--conf", folder_.string(),
        "--loadout", settings.string(),
    };
}

bool Playtest::start(const MissionSession &session, std::string &error) {
    if (isRunning()) {
        error = "The game is already running. Close it before you start another test.";
        return false;
    }
    if (gameFile_.empty()) {
        error = std::format("The program {} was not found. Build the game together with the editor.", kGameName);
        return false;
    }
    if (!session.mission()) {
        error = "No mission is open.";
        return false;
    }

    try {
        const std::vector<std::string> arguments = prepare(session);
        std::vector<const char *> list;
        for (const std::string &argument : arguments) list.push_back(argument.c_str());
        list.push_back(nullptr);
        pProcess_.reset(SDL_CreateProcess(list.data(), false));
        if (!pProcess_) throw std::runtime_error(SDL_GetError());
    } catch (const std::exception &e) {
        removeFiles();
        error = std::format("The game could not be started. {}", e.what());
        return false;
    }
    return true;
}

bool Playtest::update(std::string &error) {
    int exitCode = 0;
    if (!isRunning() || !SDL_WaitProcess(pProcess_.get(), false, &exitCode)) return false;

    pProcess_.reset();
    removeFiles();
    if (exitCode != 0) error = std::format("The game stopped because of a problem (code {}).", exitCode);
    return true;
}

void Playtest::removeFiles() {
    if (folder_.empty()) return;
    std::error_code ec;
    fs::remove_all(folder_, ec);
    folder_.clear();
}

} // namespace rs_imgui_editor
