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

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "editor_commands.h"
#include "mission_validator.h"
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

//! Where a mission is saved
struct SaveTarget {
    std::filesystem::path folder;
    int missionId = 0;
    int mapId = 0;
};

//! What would happen to the files if a mission was saved
struct SavePlan {
    struct File {
        std::filesystem::path path;
        bool exists = false;
    };
    //! The reason why the mission can not be saved, or empty
    std::string problem;
    std::vector<File> files;
    //! The other missions of the folder which use the map that would be replaced
    std::vector<int> missionsWithSameMap;
};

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

    //! The history of the changes of the open mission
    rs_win_editor::EditorCommandStack &commands() { return commands_; }
    //! Returns true if there are changes that are not saved
    bool isModified() const { return pMission_ && commands_.isModified(); }

    //! Looks for mistakes in the open mission
    rs_win_editor::ValidationReport validate();

    //! The place of the files of the open mission
    SaveTarget currentTarget() const;
    //! Does not write anything
    SavePlan planSave(const SaveTarget &target) const;
    //! Writes the files of the plan. The old files are only replaced once all the new ones are complete.
    //! The briefings are copied as they are when the mission is saved in another place.
    bool save(const SaveTarget &target, std::string &error);
    //! Writes a copy of the mission with its map and briefings. The mission stays modified.
    //! Throws an exception which describes the problem.
    void exportCopy(const std::filesystem::path &folder) const;

private:
    //! A file to write. The content comes from the mission or from another file.
    struct Output {
        enum class Content { Level, Map, Copy } content;
        std::filesystem::path target;
        std::filesystem::path source;
    };

    void createManagers();
    //! Returns an error message, or an empty string
    std::string checkTarget(const SaveTarget &target) const;
    std::vector<Output> listOutputs(const SaveTarget &target) const;
    //! The mission must already have the map id of the target. Throws an exception which describes the problem.
    void writeOutputs(const SaveTarget &target, const std::vector<Output> &outputs) const;
    void setMapId(int mapId);
    std::vector<uint8_t> mapTiles() const;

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
    //! Folder of the files of the open mission
    std::filesystem::path folder_;
    //! The tiles of the map as they are on the disk
    std::vector<uint8_t> savedTiles_;
    //! Holds objects of the mission, so it must be cleared before the mission is destroyed
    rs_win_editor::EditorCommandStack commands_;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_MISSION_SESSION_H_
