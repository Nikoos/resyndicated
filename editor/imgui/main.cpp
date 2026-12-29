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

#include <cstdio>
#include <exception>
#include <string>

#include <CLI/CLI.hpp>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_messagebox.h>

#include "editor_config.h"
#include "editor_window.h"
#include "mission_session.h"
#include "rs-engine/ui/settings_dialog.h"
#include "rs-utils/io/file.h"
#include "rs-utils/version.h"

namespace {

using rs_imgui_editor::MissionSession;

//! Loads the folder of the command line or of the configuration, or lets the user choose one.
//! Returns false if there is no valid folder.
bool loadGameData(MissionSession &session, const std::string &customDir) {
    rs_utl::File::setResyndDataFolder("");

    std::string error;
    if (!customDir.empty()) {
        // Like a temporary choice: the configuration does not change
        if (session.loadData(customDir, error)) return true;
        std::fprintf(stderr, "%s\n", error.c_str());
        return false;
    }

    rs_win_editor::EditorPathsConfig paths;
    if (rs_win_editor::EditorConfig::loadPathsConfig(paths) && !paths.dataDir.empty() &&
        session.loadData(paths.dataDir, error)) {
        return true;
    }

    std::string folder;
    if (!rs_eng::showGameDataSetup(paths.dataDir, folder)) return false;
    if (!session.loadData(folder, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return false;
    }
    rs_eng::saveOriginalDataDirToResyndConf(folder);
    return true;
}

} // namespace

int main(int argc, char *argv[]) {
    int missionId = 0;
    std::string dataDir;
    CLI::App cli("ReSyndicated Mission Editor (Dear ImGui)");
    cli.add_option("-m,--mission", missionId, "Open the given mission")->check(CLI::Range(1, MissionSession::kMaxMissionId));
    cli.add_option("--data", dataDir, "Use this original game data folder, without saving it")->check(CLI::ExistingDirectory);
    CLI11_PARSE(cli, argc, argv);

    // Before the first window. The desktop entry has the same identifier.
    SDL_SetAppMetadata("ReSyndicated Editor", RS_VERSION_STRING, "io.github.mork009.resyndicated.editor");
    try {
        // The session must outlive the window: destroying it stops SDL
        MissionSession session;
        if (!loadGameData(session, dataDir)) return 1;

        rs_imgui_editor::EditorWindow window(session);
        if (missionId != 0) window.openMission(missionId);
        window.run();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Error: %s\n", e.what());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ReSyndicated Editor", e.what(), nullptr);
        return 1;
    }
    return 0;
}
