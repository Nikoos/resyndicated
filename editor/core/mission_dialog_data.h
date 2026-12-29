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

#ifndef EDITOR_MISSION_DIALOG_DATA_H_
#define EDITOR_MISSION_DIALOG_DATA_H_

#include <filesystem>
#include <string>

#include "rs-kernel/mgr/mission_triad.h"

namespace rs_win_editor {

struct NewMissionDialogData {
    int missionId = 99;
    bool isBlankMap = true;
    int baseMapId = 1;
    int spawnTx = 64;
    int spawnTy = 48;
    int spawnTz = 2;
    std::string briefingTitle = "OPERATION NEW DAWN";
};

struct SaveMissionAsDialogData {
    int targetMissionId = 1;
    int targetMapId = 1;
    int targetLanguage = 0;
    std::filesystem::path targetDir;
    bool saveCustomMapCopy = true;
    rs_knl::MissionTriadPaths resolvedPaths;
    bool availableLanguages[4] = { true, false, false, false };
    bool modifiedLanguages[4] = { false, false, false, false };
};

} // namespace rs_win_editor

#endif // EDITOR_MISSION_DIALOG_DATA_H_
