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

#include "mission_session.h"

#include <exception>
#include <filesystem>
#include <format>

#include "sprite_rasterizer.h"
#include "tile_rasterizer.h"
#include "rs-engine/gfx/animationloader.h"
#include "rs-engine/ui/settings_dialog.h"
#include "rs-kernel/mgr/mission_triad.h"
#include "rs-kernel/model/leveldata.h"
#include "rs-utils/io/file.h"

namespace rs_imgui_editor {

using rs_win_editor::SpriteRasterizer;
using rs_win_editor::TileRasterizer;

namespace {

std::string describeProblems(const rs_eng::DataValidationResult &result) {
    if (!result.bundledDataValid) {
        return "The bundled ReSyndicated data folder is missing or incomplete.";
    }
    std::string text = "This folder does not hold the original game data:";
    for (const auto &check : result.originalChecks) {
        if (!check.isPresent) {
            text += "\n" + check.filename + ": " + check.detail;
        }
    }
    return text;
}

} // namespace

MissionSession::MissionSession()
    : pSystem_(rs_eng::System::createSystem()),
      pAppContext_(std::make_unique<rs_eng::AppContext>()) {}

MissionSession::~MissionSession() {
    closeMission();
}

bool MissionSession::loadData(const std::string &dataDir, std::string &error) {
    try {
        // Most loaders do not check the files themselves
        const rs_eng::DataValidationResult result = rs_eng::verifyDataDirectories(dataDir);
        if (!result.isValid) {
            error = describeProblems(result);
            return false;
        }
    } catch (const std::exception &e) {
        error = std::format("The folder could not be checked: {}", e.what());
        return false;
    }

    closeMission();
    rs_utl::File::setOriginalDataFolder(dataDir);
    try {
        createManagers();
    } catch (const std::exception &e) {
        pMissionManager_.reset();
        error = std::format("The game data could not be loaded: {}", e.what());
        return false;
    }
    return true;
}

void MissionSession::createManagers() {
    // They are singletons: the previous ones must be destroyed before
    pMissionManager_.reset();
    pTileManager_.reset();
    pAgentManager_.reset();
    pWeaponManager_.reset();
    pModManager_.reset();
    pAnimationManager_.reset();

    if (!TileRasterizer::instance().load() || !SpriteRasterizer::instance().load(true)) {
        throw rs_eng::InitializationFailedException("missing tiles or sprites");
    }

    // The names of the weapons are messages. The interface is in English.
    constexpr int kEnglish = 4;
    pAppContext_->readLanguage(kEnglish);

    pAnimationManager_ = std::make_unique<rs_eng::AnimationManager>();
    rs_eng::OriginalFilesAnimationLoader().loadAnimations(*pAnimationManager_);

    pModManager_ = std::make_unique<rs_knl::ModManager>();
    pModManager_->reset();
    pWeaponManager_ = std::make_unique<rs_knl::WeaponManager>();
    pWeaponManager_->reset();
    pAgentManager_ = std::make_unique<rs_knl::AgentManager>();
    pAgentManager_->setModManager(pModManager_.get());
    pAgentManager_->setWeaponManager(pWeaponManager_.get());
    pAgentManager_->reset();

    pTileManager_ = std::make_unique<rs_eng::TileManager>();
    pTileManager_->loadTiles();
    pMissionManager_ = std::make_unique<rs_knl::MissionManager>(pTileManager_.get());
    // Show the maps as they are in the files, like the Win32 editor
    pMissionManager_->mapManager().setApplyPatches(false);
}

std::vector<int> MissionSession::availableMissions() const {
    std::vector<int> ids;
    if (!isDataLoaded()) return ids;

    auto exists = [](const std::string &name) {
        std::error_code ec;
        return std::filesystem::is_regular_file(
            rs_utl::File::resolveIgnoreCase(rs_utl::File::getOriginalDataFolder(), name), ec);
    };
    for (int id = 1; id <= kMaxMissionId; ++id) {
        // The original data holds some level files without a briefing, which are not missions
        if (exists(std::format("game{:02}.dat", id)) && exists(std::format("miss{:02}.dat", id))) {
            ids.push_back(id);
        }
    }
    return ids;
}

bool MissionSession::openMission(int missionId, std::string &error) {
    if (!isDataLoaded()) {
        error = "The game data is not loaded.";
        return false;
    }
    try {
        // With an explicit folder, so that the files are not searched elsewhere
        const auto paths = rs_knl::MissionTriad::resolveFromId(missionId, rs_utl::File::getOriginalDataFolder());
        if (!rs_knl::MissionTriad::validate(paths).isValid) {
            error = std::format("The files of mission {} are missing or not valid.", missionId);
            return false;
        }

        auto pLevelData = std::make_unique<LevelData::LevelDataAll>();
        if (!pMissionManager_->load_level_data(missionId, *pLevelData, paths.gameFile.string(), false)) {
            error = std::format("The level data of mission {} can not be read.", missionId);
            return false;
        }
        closeMission();
        pMission_ = pMissionManager_->create_mission(*pLevelData, paths.mapFile.string());
        // The manager only destroys the mission it knows
        pMissionManager_->setMission(pMission_);
    } catch (const std::exception &e) {
        error = std::format("Mission {} could not be loaded: {}", missionId, e.what());
        return false;
    }
    if (!pMission_) {
        error = std::format("Mission {} could not be loaded.", missionId);
        return false;
    }
    missionId_ = missionId;
    return true;
}

void MissionSession::closeMission() {
    pMission_ = nullptr;
    missionId_ = 0;
    if (pMissionManager_) {
        pMissionManager_->destroyMission();
        pMissionManager_->mapManager().clearCache();
    }
}

} // namespace rs_imgui_editor
