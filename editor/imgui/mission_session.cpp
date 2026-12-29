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

#include <algorithm>
#include <exception>
#include <filesystem>
#include <format>
#include <stdexcept>

#include "briefing_io.h"
#include "file_transaction.h"
#include "sprite_rasterizer.h"
#include "tile_rasterizer.h"
#include "rs-engine/gfx/animationloader.h"
#include "rs-engine/ui/settings_dialog.h"
#include "rs-kernel/mgr/mission_triad.h"
#include "rs-kernel/model/leveldata.h"
#include "rs-utils/common.h"
#include "rs-utils/io/file.h"

namespace rs_imgui_editor {

namespace fs = std::filesystem;
using rs_win_editor::BriefingIO;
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

constexpr int kNumLanguages = 4;

//! Returns the path of a file in a folder, whatever the letter case of the existing files
template <class... Args>
fs::path pathOf(const fs::path &folder, std::format_string<Args...> name, Args &&...args) {
    return rs_utl::File::resolveIgnoreCase(folder, std::format(name, std::forward<Args>(args)...));
}

bool isSameFile(const fs::path &a, const fs::path &b) {
    std::error_code ec;
    return a == b || fs::equivalent(a, b, ec);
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
    // This moves the characters that are above the map. Do it now: validate() must not change what is already drawn.
    pMission_->buildNavigationGraph();
    missionId_ = missionId;
    folder_ = rs_utl::File::getOriginalDataFolder();
    savedTiles_ = mapTiles();
    return true;
}

void MissionSession::closeMission() {
    commands_.clear();
    pMission_ = nullptr;
    missionId_ = 0;
    folder_.clear();
    savedTiles_.clear();
    if (pMissionManager_) {
        pMissionManager_->destroyMission();
        pMissionManager_->mapManager().clearCache();
    }
}

rs_win_editor::ValidationReport MissionSession::validate() {
    if (!pMission_) return {};
    // The validator checks if the tiles are walkable
    pMission_->buildNavigationGraph();
    return rs_win_editor::MissionValidator::validate(pMission_);
}

// --- Saving ---

SaveTarget MissionSession::currentTarget() const {
    if (!pMission_) return {};
    return { folder_, missionId_, pMission_->map()->id() };
}

std::vector<uint8_t> MissionSession::mapTiles() const {
    rs_knl::Map *pMap = pMission_->map();
    std::vector<uint8_t> tiles;
    tiles.reserve(static_cast<size_t>(pMap->maxTx()) * pMap->maxTy() * pMap->maxTz());
    for (int ty = 0; ty < pMap->maxTy(); ++ty) {
        for (int tx = 0; tx < pMap->maxTx(); ++tx) {
            for (int tz = 0; tz < pMap->maxTz(); ++tz) {
                tiles.push_back(static_cast<uint8_t>(pMap->getTileIdAt(tx, ty, tz)));
            }
        }
    }
    return tiles;
}

void MissionSession::setMapId(int mapId) {
    pMission_->map()->setId(static_cast<uint16_t>(mapId));
    rs_utl::WRITE_LE_UINT16(pMission_->getRawLevelData().mapinfos.map, static_cast<uint16_t>(mapId));
}

std::string MissionSession::checkTarget(const SaveTarget &target) const {
    if (!pMission_) return "No mission is open.";
    if (target.missionId < 1 || target.missionId > kMaxMissionId || target.mapId < 1 || target.mapId > kMaxMissionId) {
        return std::format("The mission and the map must have a number from 1 to {}.", kMaxMissionId);
    }
    std::error_code ec;
    if (!fs::is_directory(target.folder, ec)) return "The folder does not exist.";
    return {};
}

std::vector<MissionSession::Output> MissionSession::listOutputs(const SaveTarget &target) const {
    const SaveTarget current = currentTarget();
    std::vector<Output> outputs;
    outputs.push_back({ Output::Content::Level, pathOf(target.folder, "game{:02}.dat", target.missionId), {} });

    // Several missions can share a map, so do not touch it without a reason
    const fs::path mapFile = pathOf(target.folder, "map{:02}.dat", target.mapId);
    if (!isSameFile(mapFile, pathOf(current.folder, "map{:02}.dat", current.mapId)) || mapTiles() != savedTiles_) {
        outputs.push_back({ Output::Content::Map, mapFile, {} });
    }
    for (int language = 0; language < kNumLanguages; ++language) {
        const fs::path source = rs_utl::File::resolveIgnoreCase(current.folder, BriefingIO::getBriefingFilename(current.missionId, language));
        const fs::path copy = rs_utl::File::resolveIgnoreCase(target.folder, BriefingIO::getBriefingFilename(target.missionId, language));
        std::error_code ec;
        if (fs::is_regular_file(source, ec) && !isSameFile(source, copy)) {
            outputs.push_back({ Output::Content::Copy, copy, source });
        }
    }
    return outputs;
}

SavePlan MissionSession::planSave(const SaveTarget &target) const {
    SavePlan plan;
    try {
        plan.problem = checkTarget(target);
        if (!plan.problem.empty()) return plan;

        for (const Output &output : listOutputs(target)) {
            plan.files.push_back({ output.target, fs::exists(output.target) });
            if (rs_win_editor::FileTransaction::isReadOnly(output.target)) {
                plan.problem = std::format("{} is read-only.", output.target.filename().string());
            }
            if (output.content != Output::Content::Map || !plan.files.back().exists) continue;

            for (int id = 1; id <= kMaxMissionId; ++id) {
                const fs::path gameFile = pathOf(target.folder, "game{:02}.dat", id);
                std::error_code ec;
                // A smaller file does not even hold the header of a compressed file
                constexpr std::uintmax_t kMinSize = 18;
                if (id != target.missionId && fs::is_regular_file(gameFile, ec) && fs::file_size(gameFile) >= kMinSize &&
                    rs_knl::MissionTriad::readMapIdFromGameFile(gameFile) == target.mapId) {
                    plan.missionsWithSameMap.push_back(id);
                }
            }
        }
    } catch (const std::exception &e) {
        plan.problem = std::format("The folder can not be read: {}", e.what());
    }
    return plan;
}

void MissionSession::writeOutputs(const SaveTarget &target, const std::vector<Output> &outputs) const {
    rs_win_editor::FileTransaction files;
    for (const Output &output : outputs) {
        const fs::path file = files.add(output.target);
        bool isWritten = true;
        switch (output.content) {
        case Output::Content::Level:
            isWritten = rs_knl::MissionManager::exportMissionToBinary(pMission_, target.missionId, file.string());
            break;
        case Output::Content::Map:
            isWritten = pMission_->map()->exportBinary(file.string());
            break;
        case Output::Content::Copy:
            fs::copy_file(output.source, file);
            break;
        }
        if (!isWritten) {
            throw std::runtime_error(std::format("{} could not be written.", output.target.filename().string()));
        }
    }
    files.commit();
}

bool MissionSession::save(const SaveTarget &target, std::string &error) {
    error = checkTarget(target);
    if (!error.empty()) return false;

    const int previousMapId = pMission_->map()->id();
    try {
        const std::vector<Output> outputs = listOutputs(target);
        setMapId(target.mapId);
        writeOutputs(target, outputs);
    } catch (const std::exception &e) {
        setMapId(previousMapId);
        error = std::format("Mission {} was not saved. {}", target.missionId, e.what());
        return false;
    }

    folder_ = target.folder;
    missionId_ = target.missionId;
    savedTiles_ = mapTiles();
    commands_.markSaved();
    return true;
}

void MissionSession::exportCopy(const fs::path &folder) const {
    SaveTarget target = currentTarget();
    target.folder = folder;
    const std::string problem = checkTarget(target);
    if (!problem.empty()) throw std::runtime_error(problem);
    writeOutputs(target, listOutputs(target));
}

} // namespace rs_imgui_editor
