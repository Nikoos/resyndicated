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

#ifndef EDITOR_IMGUI_MISSION_SESSION_H_
#define EDITOR_IMGUI_MISSION_SESSION_H_

#include <memory>
#include <string>
#include <vector>

#include "rs-engine/appcontext.h"
#include "rs-engine/gfx/animationmanager.h"
#include "rs-engine/gfx/tilemanager.h"
#include "rs-engine/system/system.h"
#include "rs-kernel/mgr/agentmanager.h"
#include "rs-kernel/mgr/missionmanager.h"
#include "rs-kernel/mgr/modmanager.h"
#include "rs-kernel/mgr/weaponmanager.h"
#include "rs-kernel/model/mission.h"

namespace rs_imgui_editor {

/*!
 * Holds the original game data and the open mission. It has no user interface.
 * The engine only allows one instance at a time.
 */
class MissionSession {
public:
    static constexpr int kMaxMissionId = 99;

    MissionSession();
    ~MissionSession();
    MissionSession(const MissionSession &) = delete;
    MissionSession &operator=(const MissionSession &) = delete;

    //! Checks and loads the original game data, and closes the open mission.
    //! Returns false and describes the problem if it fails. The previous data is kept if the folder is not valid.
    bool loadData(const std::string &dataDir, std::string &error);
    bool isDataLoaded() const { return pMissionManager_ != nullptr; }

    //! Returns the ids of the missions found in the data folder
    std::vector<int> availableMissions() const;

    //! Opens a mission instead of the current one, which stays open if the files of the new one are not valid.
    //! In the rare case where the new one can not be built from valid files, no mission is open any more.
    bool openMission(int missionId, std::string &error);
    void closeMission();

    //! Returns null when no mission is open
    rs_knl::Mission *mission() const { return pMission_; }
    int missionId() const { return missionId_; }

private:
    void createManagers();

    // The managers use the ones declared before them, and must be destroyed in the reverse order
    std::unique_ptr<rs_eng::System> pSystem_;
    std::unique_ptr<rs_eng::AppContext> pAppContext_;
    std::unique_ptr<rs_eng::AnimationManager> pAnimationManager_;
    std::unique_ptr<rs_knl::ModManager> pModManager_;
    std::unique_ptr<rs_knl::WeaponManager> pWeaponManager_;
    std::unique_ptr<rs_knl::AgentManager> pAgentManager_;
    std::unique_ptr<rs_eng::TileManager> pTileManager_;
    std::unique_ptr<rs_knl::MissionManager> pMissionManager_;

    rs_knl::Mission *pMission_ = nullptr;
    int missionId_ = 0;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_MISSION_SESSION_H_
